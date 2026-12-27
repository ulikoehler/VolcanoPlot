// volcano/render/MplCanvasExecPath.cpp — PathOp replay
// (fill/hatch/edge) for MplCanvas. See MplCanvas.cpp for the model.
#include "MplCanvasInternal.hpp"
#include "volcano/render/MplCanvas.hpp"
#include "VulkanGpuServices.hpp"

#include <volcano/backend/HeadlessBackend.hpp>
#ifdef VOLCANO_HAVE_SCREEN
#include <volcano/backend/ScreenBackend.hpp>
#endif
#include <volcano/plot/Collections.hpp>  // hatchTriangles
#include <volcano/plot/Stroke.hpp>
#include <volcano/text/MathText.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <variant>


namespace volcano::render {

namespace {
// Signed polygon area (+CCW in the canvas' Y-down space is visually CW —
// sign convention only matters relative to itself here).
float ringArea(std::span<const plot::Point2D> r) {
    if (r.size() < 3) return 0.0f;
    float a = 0;
    for (size_t i = 0, n = r.size(); i < n; ++i) {
        auto p = r[i], q = r[(i + 1) % n];
        a += p.x * q.y - q.x * p.y;
    }
    return a * 0.5f;
}

// Even-odd point-in-ring (ray cast +x).
bool insideRing(plot::Point2D p, std::span<const plot::Point2D> r) {
    bool odd = false;
    for (size_t i = 0, n = r.size(); n >= 3 && i < n; ++i) {
        auto a = r[i], b = r[(i + 1) % n];
        if ((a.y > p.y) == (b.y > p.y)) continue;
        float x = a.x + (p.y - a.y) / (b.y - a.y) * (b.x - a.x);
        if (x > p.x) odd = !odd;
    }
    return odd;
}

/// Merge a hole ring into an outer ring by bridging (Eberly): ray +x
/// from the hole's rightmost vertex, splice at the nearest parent-edge
/// intersection (or the best reflex vertex inside the probe triangle).
/// Returns the merged ring, or empty on failure.
std::vector<plot::Point2D> bridgeHole(std::span<const plot::Point2D> outer,
                                      std::span<const plot::Point2D> hole) {
    if (outer.size() < 3 || hole.size() < 3) return {};
    // Hole vertex with maximum x.
    size_t hi = 0;
    for (size_t i = 1; i < hole.size(); ++i)
        if (hole[i].x > hole[hi].x) hi = i;
    auto h = hole[hi];
    // Ray +x from h: nearest edge intersection on the outer ring.
    float bestT = std::numeric_limits<float>::max();
    size_t bestEdge = SIZE_MAX;
    plot::Point2D hit{0, 0};
    for (size_t i = 0, n = outer.size(); i < n; ++i) {
        auto a = outer[i], b = outer[(i + 1) % n];
        if ((a.y > h.y) == (b.y > h.y)) continue;
        if (b.y == a.y) continue;
        float t = (h.y - a.y) / (b.y - a.y);
        float x = a.x + t * (b.x - a.x);
        if (x <= h.x || x - h.x >= bestT) continue;
        bestT = x - h.x; bestEdge = i; hit = {x, h.y};
    }
    if (bestEdge == SIZE_MAX) return {};
    auto a = outer[bestEdge], b = outer[(bestEdge + 1) % outer.size()];
    // Candidate parent vertex: nearest endpoint of the hit edge, then
    // prefer any reflex vertex inside triangle (h, hit, endpoint).
    auto cand = [&](plot::Point2D p) {
        float dx = p.x - h.x, dy = p.y - h.y;
        return dx * dx + dy * dy;
    };
    size_t oi = cand(a) <= cand(b) ? bestEdge : (bestEdge + 1) % outer.size();
    // Check for outer vertices strictly inside triangle (h, hit, o).
    auto inTri = [&](plot::Point2D p) {
        auto sign = [](plot::Point2D p1, plot::Point2D p2, plot::Point2D p3) {
            return (p1.x - p3.x) * (p2.y - p3.y) -
                   (p2.x - p3.x) * (p1.y - p3.y);
        };
        auto o = outer[oi];
        float d1 = sign(p, h, hit), d2 = sign(p, hit, o), d3 = sign(p, o, h);
        bool neg = (d1 < 0) || (d2 < 0) || (d3 < 0);
        bool pos = (d1 > 0) || (d2 > 0) || (d3 > 0);
        return !(neg && pos);
    };
    for (size_t i = 0, n = outer.size(); i < n; ++i) {
        if (i == bestEdge || i == (bestEdge + 1) % n) continue;
        auto p = outer[i];
        if (p.x < h.x) continue;
        if (inTri(p) && cand(p) < cand(outer[oi])) oi = i;
    }
    // Splice: outer rotated at oi, then hole rotated at hi (reversed to
    // keep the merged ring's winding consistent with the outer ring).
    std::vector<plot::Point2D> out;
    out.reserve(outer.size() + hole.size() + 2);
    size_t n = outer.size();
    for (size_t k = 0; k <= n; ++k) out.push_back(outer[(oi + k) % n]);
    for (size_t k = 0; k <= hole.size(); ++k)
        out.push_back(hole[(hi + hole.size() - k) % hole.size()]);
    out.push_back(outer[oi]);
    return out;
}
} // namespace

void MplCanvas::execPath(render::Cmd& cmd, const PathOp& op) {
    auto res = backend_->extent();
    auto clip = clipOr(op.clip, res);
    std::vector<plot::Path::Subpath> localSubs;
    if (op.subsCache.empty())
        localSubs = pathFromOp(op).toPolylines();
    const auto& subs = !op.subsCache.empty() ? op.subsCache : localSubs;

    // mpl closes some paths by repeating the first vertex as LINETO
    // (e.g. QuadMesh quads) without a CLOSEPOLY code — treat a subpath
    // ending at its start as a closed ring and drop the duplicate.
    auto ringPoints = [](const plot::Path::Subpath& sp)
            -> std::optional<std::vector<plot::Point2D>> {
        auto pts = sp.points;
        if (pts.size() >= 4 && pts.front().x == pts.back().x &&
            pts.front().y == pts.back().y)
            pts.pop_back();
        else if (!sp.closed)
            return std::nullopt;
        if (pts.size() < 3) return std::nullopt;
        return pts;
    };

    // ── fill ──
    if (op.face.a > 0.0f && !subs.empty()) {
        // Partition closed subpaths into outer rings + holes (odd
        // containment depth), then bridge-merge holes into their
        // parent ring before ear-clipping.
        std::vector<std::vector<plot::Point2D>> closed;
        size_t closedVerts = 0;
        for (auto& sp : subs) {
            if (auto r = ringPoints(sp)) {
                closedVerts += r->size();
                closed.push_back(std::move(*r));
            }
        }
        std::vector<plot::Point2D> tris;
        if (closedVerts > 512) {
            // earClip rescans the ring per ear (O(n²)-worse on
            // reflex-heavy boundaries like stackplot's jagged polys);
            // scanline-fill per pixel column instead (even-odd parity
            // across all rings = mpl's fill rule).
            int cx0 = op.clip ? op.clip->x : 0;
            int cx1 = (op.clip ? op.clip->x + int(op.clip->width)
                               : int(res.width)) - 1;
            tris = plot::columnFill(closed, cx0, cx1);
            if (!op.clipRing.empty())
                tris = plot::clipTrianglesToPolygon(tris, op.clipRing);
            if (!tris.empty())
                spine_->drawTriangles(cmd, clip, res, tris, op.face);
        } else {
        // Largest first so outers precede their holes.
        std::ranges::sort(closed, {}, [](const auto& s) {
            return -std::abs(ringArea(s));
        });
        std::vector<std::pair<std::vector<plot::Point2D>, int>> rings; // ring, depth
        for (auto& sp : closed) {
            int depth = 0;
            const std::vector<plot::Point2D>* parent = nullptr;
            for (auto& [ring, d] : rings) {
                if (insideRing(sp[0], ring)) { depth++; parent = &ring; }
            }
            if (depth % 2 == 1 && parent) {
                auto merged = bridgeHole(*parent, sp);
                if (!merged.empty()) {
                    auto t = earClip(merged);
                    tris.insert(tris.end(), t.begin(), t.end());
                    rings.emplace_back(std::move(merged), depth);
                    continue;
                }
            }
            auto t = earClip(sp);
            tris.insert(tris.end(), t.begin(), t.end());
            rings.emplace_back(sp, depth);
        }
        if (!op.clipRing.empty())
            tris = plot::clipTrianglesToPolygon(tris, op.clipRing);
        if (!tris.empty())
            spine_->drawTriangles(cmd, clip, res, tris, op.face);
        }
    }

    // ── hatch (mpl: pattern drawn in edge/hatch color, clipped to fill) ──
    if (!op.hatch.empty()) {
        std::vector<plot::Point2D> ht;
        for (auto& sp : subs) {
            auto r = ringPoints(sp);
            if (!r) continue;
            auto h = plot::hatchTriangles(*r, op.hatch, 6.0f);
            ht.insert(ht.end(), h.begin(), h.end());
        }
        if (!op.clipRing.empty())
            ht = plot::clipTrianglesToPolygon(ht, op.clipRing);
        if (!ht.empty())
            spine_->drawTriangles(cmd, clip, res, ht,
                                 op.hatchColor.a > 0 ? op.hatchColor
                                                     : op.edge);
    }

    // ── edge ──
    if (op.gpuStroke) {
        for (auto& m : op.edgeMeshes)
            spine_->drawTrianglesGpu(cmd, clip, res, m.buffer,
                                    m.firstVertex * 6 * sizeof(float),
                                    m.vertexCount);
    } else if (op.edge.a > 0.0f && op.lwPx > 0.0f) {
        plot::StrokeParams sp;
        sp.width = op.lwPx;
        sp.dashes = op.dashSeq;
        sp.dashOffset = op.dashOffset;
        sp.join = op.join;
        sp.cap = op.cap;
        std::vector<plot::Point2D> ev;
        if (op.decimateEdge) {
            int cx0 = op.clip ? op.clip->x : 0;
            int cx1 = (op.clip ? op.clip->x + int(op.clip->width)
                               : int(res.width)) - 1;
            for (auto& sub : subs) {
                if (sub.points.size() < 2) continue;
                for (auto& run :
                     plot::columnDecimate(sub.points, cx0, cx1)) {
                    auto mesh = plot::strokePolyline(run, sp);
                    ev.insert(ev.end(), mesh.verts.begin(),
                              mesh.verts.end());
                }
            }
        } else {
            for (auto& sub : subs) {
                if (sub.points.size() < 2) continue;
                auto pts = sub.points;
                if (sub.closed &&
                    (pts.front().x != pts.back().x ||
                     pts.front().y != pts.back().y))
                    pts.push_back(pts.front());
                auto mesh = plot::strokePolyline(pts, sp);
                ev.insert(ev.end(), mesh.verts.begin(),
                          mesh.verts.end());
            }
        }
        if (!op.clipRing.empty())
            ev = plot::clipTrianglesToPolygon(ev, op.clipRing);
        if (!ev.empty()) spine_->drawTriangles(cmd, clip, res, ev, op.edge);
    }
}

} // namespace volcano::render

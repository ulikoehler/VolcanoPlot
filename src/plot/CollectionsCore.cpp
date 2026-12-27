// volcano/plot/CollectionsCore.cpp — Collection pixel helpers, fill/hatch/stroke subpaths
#include "volcano/plot/Collections.hpp"
#include "volcano/plot/Axes.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "volcano/render/primitives/SpineRenderer.hpp"
#include "volcano/render/primitives/InstancedPathRenderer.hpp"
#include "volcano/backend/Backend.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace volcano::plot {


// ═══ Collection helpers ═══════════════════════════════════════════════════

Point2D Collection::toPx(const Axes& axes, Rect2D rect, Point2D p) {
    Point2D f = axes.dataToFraction(p);
    return {rect.x + f.x * float(rect.width),
            rect.y + (1.0f - f.y) * float(rect.height)};
}

Point2D Collection::offsetPx(const Axes& axes, Rect2D rect,
                             const Transform* offT, Point2D off,
                             Point2D itemOriginPx) {
    if (offT) return offT->apply(off);
    return toPx(axes, rect, off);
}

namespace {

/// Stroke one pixel-space polyline (closed or open) into triangles.
void appendStroke(std::vector<Point2D>& out, std::span<const Point2D> pts,
                  bool closed, float lw, std::span<const float> dashes,
                  float dashOffset) {
    std::vector<Point2D> pp(pts.begin(), pts.end());
    if (closed && pp.size() > 2 &&
        (std::abs(pp.front().x - pp.back().x) > 1e-6f ||
         std::abs(pp.front().y - pp.back().y) > 1e-6f))
        pp.push_back(pp.front());
    if (pp.size() < 2) return;
    StrokeParams sp;
    sp.width = lw;
    sp.dashes.assign(dashes.begin(), dashes.end());
    sp.dashOffset = dashOffset;
    auto mesh = strokePolyline(pp, sp);
    out.insert(out.end(), mesh.verts.begin(), mesh.verts.end());
}

} // namespace

std::vector<Point2D> Collection::clipRingPx(const Axes& axes,
                                            Rect2D rect) const {
    if (!clipPath) return {};
    auto subs = clipPath->toPolylines();
    const Path::Subpath* best = nullptr;
    for (auto& sp : subs)
        if (!best || sp.points.size() > best->points.size()) best = &sp;
    if (!best || best->points.size() < 3) return {};
    std::vector<Point2D> ring;
    ring.reserve(best->points.size());
    for (auto p : best->points) ring.push_back(toPx(axes, rect, p));
    return ring;
}

void Collection::drawSubpaths(render::Cmd& cmd, render::Renderer& r,
                              Rect2D clip, Extent2D res,
                              const std::vector<Path::Subpath>& subs,
                              Color face, Color edge, float lw,
                              std::span<const float> dash,
                              const std::string& hatchStr,
                              float hatchSpacing, float sketchScale,
                              float sketchLength,
                              std::span<const Point2D> clipRing) {
    auto& spine = r.gpu().spine();
    // Fill (ear-clipped per closed subpath).
    if (face.a > 0.0f) {
        // Single large ring: hand it to the backend's fill (the GPU
        // scanline path when `polyfill` is enabled — no O(n²) ear-clip).
        // Multi-ring collections keep the per-ring ear-clip, whose
        // overdraw differs from a parity fill.
        size_t closedRings = 0;
        for (const auto& sp : subs)
            if (sp.closed && sp.points.size() >= 3) ++closedRings;
        if (closedRings == 1 && clipRing.empty()) {
            std::vector<std::vector<Point2D>> rings;
            for (const auto& sp : subs)
                if (sp.closed && sp.points.size() >= 3)
                    rings.push_back(sp.points);
            spine.fillRings(cmd, clip, res, rings, face);
        } else {
            std::vector<Point2D> tris;
            for (const auto& sp : subs) {
                if (!sp.closed || sp.points.size() < 3) continue;
                auto t = earClip(sp.points);
                tris.insert(tris.end(), t.begin(), t.end());
            }
            if (!clipRing.empty())
                tris = clipTrianglesToPolygon(tris, clipRing);
            if (!tris.empty())
                spine.drawTriangles(cmd, clip, res, tris, face);
        }
    }
    // Hatch lines clipped to the region (mpl draws hatch regardless of
    // face alpha — the pattern color comes from hatch.color/edge).
    if (!hatchStr.empty()) {
        std::vector<Point2D> ht;
        for (const auto& sp : subs) {
            if (!sp.closed || sp.points.size() < 3) continue;
            auto h = hatchTriangles(sp.points, hatchStr, hatchSpacing);
            ht.insert(ht.end(), h.begin(), h.end());
        }
        if (!clipRing.empty())
            ht = clipTrianglesToPolygon(ht, clipRing);
        if (!ht.empty())
            spine.drawTriangles(cmd, clip, res, ht, edge.a > 0 ? edge
                                                             : Color::black());
    }
    // Edge stroke.
    if (edge.a > 0.0f && lw > 0.0f) {
        std::vector<Point2D> ev;
        for (const auto& sp : subs) {
            auto pts = sp.points;
            if (sketchScale > 0.0f)
                pts = sketchPolyline(pts, sketchScale * 2.0f,
                                     sketchLength);
            appendStroke(ev, pts, sp.closed, lw, dash, 0.0f);
        }
        if (!clipRing.empty())
            ev = clipTrianglesToPolygon(ev, clipRing);
        if (!ev.empty()) spine.drawTriangles(cmd, clip, res, ev, edge);
    }
}

// ═══ hatch patterns ═══════════════════════════════════════════════════════

std::vector<Point2D>
hatchTriangles(std::span<const Point2D> poly, std::string_view pattern,
               float spacing,
               std::optional<Point2D> anchor,
               std::optional<Point2D> extent) {
    if (poly.size() < 3 || pattern.empty()) return {};
    // Density: each repeated char halves spacing (mpl semantics).
    std::map<char, int> counts;
    for (char c : pattern) counts[c]++;
    Point2D lo{1e30f, 1e30f}, hi{-1e30f, -1e30f};
    for (auto p : poly) {
        lo.x = std::min(lo.x, p.x); lo.y = std::min(lo.y, p.y);
        hi.x = std::max(hi.x, p.x); hi.y = std::max(hi.y, p.y);
    }
    // anchor+extent: the sweep region is anchored (shared phase across
    // fragments). anchor alone still pins the phase origin to the
    // anchor while keeping the polygon's own bounds as the extent.
    Point2D phaseC{(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f};
    if (anchor && extent) {
        lo = {anchor->x - extent->x, anchor->y - extent->y};
        hi = {anchor->x + extent->x, anchor->y + extent->y};
        phaseC = *anchor;
    } else if (anchor) {
        phaseC = *anchor;
    }
    float diag = std::hypot(hi.x - lo.x, hi.y - lo.y);
    if (diag < 1e-6f) return {};

    std::vector<Point2D> out;
    auto hatchLines = [&](float dirX, float dirY, float step, float lw) {
        // Perpendicular family: line dir d, sweep along normal n.
        Point2D n{-dirY, dirX};
        Point2D c = phaseC;
        int half = int(diag / step) + 2;
        for (int i = -half; i <= half; ++i) {
            Point2D base{c.x + n.x * step * i, c.y + n.y * step * i};
            Point2D a{base.x - dirX * diag, base.y - dirY * diag};
            Point2D b{base.x + dirX * diag, base.y + dirY * diag};
            for (auto [s, e] : clipSegmentToPolygon(a, b, poly)) {
                auto mesh = strokePolyline(std::span<const Point2D>{
                                               std::array<Point2D, 2>{s, e}},
                                           StrokeParams{.width = lw});
                out.insert(out.end(), mesh.verts.begin(), mesh.verts.end());
            }
        }
    };

    constexpr float inv2 = 0.70710678f;
    auto emit = [&](char ch, int repeat) {
        float step = spacing / float(repeat);
        float lw = std::max(0.6f, spacing * 0.1f);
        switch (ch) {
        case '/': hatchLines(inv2, -inv2, step, lw); break;
        case '\\': hatchLines(inv2, inv2, step, lw); break;
        case '|': hatchLines(0, 1, step, lw); break;
        case '-': hatchLines(1, 0, step, lw); break;
        case '+': hatchLines(1, 0, step, lw); hatchLines(0, 1, step, lw); break;
        case 'x': hatchLines(inv2, -inv2, step, lw);
                  hatchLines(inv2, inv2, step, lw); break;
        default: break; // 'o', '.', '*' unsupported — silently skip
        }
    };
    for (auto [ch, rep] : counts) emit(ch, rep);
    return out;
}

} // namespace volcano::plot

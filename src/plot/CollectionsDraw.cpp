// volcano/plot/CollectionsDraw.cpp — collection draw() + autoscale + picking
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
#include "CollectionsInternal.hpp"

namespace volcano::plot {


// ═══ per-collection draw ══════════════════════════════════════════════════

namespace {

Rect2D clipOf(Rect2D r) {
    return {r.x, r.y, r.width, r.height};
}

} // namespace

void PatchCollection::draw(render::Cmd& cmd, render::Renderer& r,
                           const Axes& axes, Rect2D rect) {
    Extent2D res = r.gpu().extent();
    auto clip = clipOf(rect);
    auto ring = clipRingPx(axes, rect);

    for (const auto& p : patches) {
        Path path = p.style.transform ? p.path.transformed(*p.style.transform)
                                      : p.path;
        auto subs = path.toPolylines();
        for (auto& sp : subs)
            for (auto& pt : sp.points) pt = toPx(axes, rect, pt);
        std::vector<float> dash = p.style.dashes;
        for (auto& v : dash) v *= axes.dpi() / 72.0f;
        if (dash.empty())
            dash = dashPattern(p.style.lineStyle, p.style.lineWidth * axes.dpi() / 72.0f);
        drawSubpathsFx(cmd, r, clip, res, subs, p.style.face, p.style.edge,
                       p.style.lineWidth * axes.dpi() / 72.0f, dash, p.style.hatch,
                       p.style.hatchSpacing, axes.style().sketchScale,
                       axes.style().sketchLength, ring,
                       pathEffects, axes.dpi());
    }
}

void PatchCollection::contributeToAutoscale(Viewport& v) const {
    for (const auto& p : patches)
        for (auto pt : p.path.vertices) {
            v.x.min = std::min(v.x.min, pt.x); v.x.max = std::max(v.x.max, pt.x);
            v.y.min = std::min(v.y.min, pt.y); v.y.max = std::max(v.y.max, pt.y);
        }
}

void PathCollection::draw(render::Cmd& cmd, render::Renderer& r,
                          const Axes& axes, Rect2D rect) {
    if (offsets.empty()) return;
    Extent2D res = r.gpu().extent();
    auto clip = clipOf(rect);
    auto ring = clipRingPx(axes, rect);
    auto proto = path.toPolylines();
    Color defFace = faceColors.empty() ? Color{0.121f, 0.466f, 0.705f, 1}
                                       : Color{};
    Color defEdge = edgeColors.empty() ? Color{0, 0, 0, 0} : Color{};
    // Pixels per data unit (sizes are given in data units; correct for
    // linear scales, approximate otherwise).
    float ppu = float(rect.width) /
                std::max(1e-9f, axes.viewport().x.span());
    float ppv = float(rect.height) /
                std::max(1e-9f, axes.viewport().y.span());

    // GPU fast path: instance the template triangles. Eligible when the
    // per-item work is a pure scale+translate fill — no per-item
    // transforms, hatch, dashes, sketch, clip path, or edge stroke.
    auto& inst = r.gpu().instancedPath();
    bool edgesVisible = std::ranges::any_of(edgeColors,
                                            [](Color c) { return c.a > 0; });
    if (inst.inited() && transforms.empty() && hatch.empty() && ring.empty()
        && !strokeOnly && !edgesVisible
        && axes.style().sketchScale == 0.0f
        && std::ranges::all_of(proto, [](const Path::Subpath& sp) {
               return sp.closed && sp.points.size() >= 3; })) {
        if (templateDirty_) {
            std::vector<Point2D> tris;
            for (const auto& sp : proto) {
                auto t = earClip(sp.points);
                tris.insert(tris.end(), t.begin(), t.end());
            }
            inst.setTemplate(tris);
            templateDirty_ = false;
        }
        std::vector<render::primitives::PathInstance> insts;
        insts.reserve(offsets.size());
        for (size_t i = 0; i < offsets.size(); ++i) {
            Point2D size = at(sizes, i, Point2D{1, 1});
            Point2D center = offsetPx(axes, rect, offsetTransform.get(),
                                      offsets[i], {});
            Color face = at(faceColors, i, defFace);
            insts.push_back({center.x, center.y,
                             size.x * ppu, -size.y * ppv,
                             face.r, face.g, face.b, face.a});
        }
        inst.drawInstanced(cmd, clip, res, insts);
        return;
    }

    for (size_t i = 0; i < offsets.size(); ++i) {
        Point2D size = at(sizes, i, Point2D{1, 1});
        Point2D center = offsetPx(axes, rect, offsetTransform.get(),
                                  offsets[i], {});
        auto subs = proto;
        for (auto& sp : subs)
            for (auto& pt : sp.points) {
                Point2D scaled{pt.x * size.x, pt.y * size.y};
                if (i < transforms.size() && transforms[i])
                    scaled = transforms[i]->apply(scaled);
                pt = {center.x + scaled.x * ppu, center.y - scaled.y * ppv};
            }
        float lw = at(lineWidths, i, 1.0f) * axes.dpi() / 72.0f;
        std::vector<float> dash = dashes;
        for (auto& v : dash) v *= axes.dpi() / 72.0f;
        if (dash.empty()) dash = dashPattern(lineStyle, lw);
        Color face = at(faceColors, i, defFace);
        if (strokeOnly) face.a = 0.0f;
        drawSubpathsFx(cmd, r, clip, res, subs, face,
                       at(edgeColors, i, defEdge), lw, dash, hatch,
                       hatchSpacing, axes.style().sketchScale,
                       axes.style().sketchLength, ring,
                       pathEffects, axes.dpi());
    }
}

void PathCollection::contributeToAutoscale(Viewport& v) const {
    for (auto o : offsets) {
        v.x.min = std::min(v.x.min, o.x); v.x.max = std::max(v.x.max, o.x);
        v.y.min = std::min(v.y.min, o.y); v.y.max = std::max(v.y.max, o.y);
    }
}

void LineCollection::draw(render::Cmd& cmd, render::Renderer& r,
                          const Axes& axes, Rect2D rect) {
    Extent2D res = r.gpu().extent();
    auto clip = clipOf(rect);
    auto& spine = r.gpu().spine();
    auto ring = clipRingPx(axes, rect);
    Color def{0.121f, 0.466f, 0.705f, 1};
    const float dpi = axes.dpi();
    for (size_t i = 0; i < segments.size(); ++i) {
        std::vector<Point2D> px;
        px.reserve(segments[i].size());
        for (auto p : segments[i]) px.push_back(toPx(axes, rect, p));
        float lw = at(lineWidths, i, 1.5f) * axes.dpi() / 72.0f;
        std::vector<float> dash = dashes;
        for (auto& v : dash) v *= axes.dpi() / 72.0f;
        if (dash.empty()) dash = dashPattern(lineStyle, lw);
        Color c = at(edgeColors, i, def);
        // mpl patheffects: one pass per effect (offset/color/width
        // overrides), plus the normal pass after `withX` effects.
        auto pass = [&](Point2D off, Color pc, float plw) {
            std::vector<Point2D> pxs = px;
            for (auto& q : pxs) { q.x += off.x; q.y += off.y; }
            std::vector<std::vector<Point2D>> pieces{std::move(pxs)};
            if (!ring.empty())
                pieces = clipPolylineToPolygon(pieces[0], ring);
            for (auto& piece : pieces) {
                std::vector<Point2D> ev;
                appendStroke(ev, piece, false, plw, dash, 0.0f);
                if (!ev.empty() && pc.a > 0)
                    spine.drawTriangles(cmd, clip, res, ev, pc);
            }
        };
        if (pathEffects.empty()) {
            pass({0.0f, 0.0f}, c, lw);
            continue;
        }
        for (const auto& e : pathEffects) {
            Color pc = c; float plw = lw;
            switch (e.kind) {
            case PathEffect::Kind::Stroke:
                pc = e.foreground.value_or(c);
                plw = e.strokeWidthPx(lw, dpi);
                break;
            case PathEffect::Kind::LineShadow:
            case PathEffect::Kind::PatchShadow:
                pc = e.shadowColor.value_or(
                    Color{c.r * e.rho, c.g * e.rho, c.b * e.rho, 1.0f});
                pc.a = e.shadowAlpha;
                plw = e.strokeWidthPx(lw, dpi);
                break;
            case PathEffect::Kind::Normal: break;
            }
            pass(e.offsetPx(dpi), pc, plw);
            if (e.thenNormal) pass({0.0f, 0.0f}, c, lw);
        }
    }
}

void LineCollection::contributeToAutoscale(Viewport& v) const {
    for (const auto& seg : segments)
        for (auto p : seg) {
            v.x.min = std::min(v.x.min, p.x); v.x.max = std::max(v.x.max, p.x);
            v.y.min = std::min(v.y.min, p.y); v.y.max = std::max(v.y.max, p.y);
        }
}

void PolyCollection::draw(render::Cmd& cmd, render::Renderer& r,
                          const Axes& axes, Rect2D rect) {
    Extent2D res = r.gpu().extent();
    auto clip = clipOf(rect);
    Color defFace{0.121f, 0.466f, 0.705f, 1};
    Color defEdge{0, 0, 0, 0};
    auto ring = clipRingPx(axes, rect);
    for (size_t i = 0; i < polys.size(); ++i) {
        Path::Subpath sp;
        sp.closed = true;
        sp.points.reserve(polys[i].size());
        for (auto p : polys[i]) sp.points.push_back(toPx(axes, rect, p));
        float lw = at(lineWidths, i, 1.0f) * axes.dpi() / 72.0f;
        std::vector<float> dash = dashes;
        for (auto& v : dash) v *= axes.dpi() / 72.0f;
        if (dash.empty()) dash = dashPattern(lineStyle, lw);
        drawSubpathsFx(cmd, r, clip, res, {sp},
                       at(faceColors, i, defFace), at(edgeColors, i, defEdge),
                       lw, dash, hatch, hatchSpacing,
                       axes.style().sketchScale, axes.style().sketchLength,
                       ring, pathEffects, axes.dpi());
    }
}

void PolyCollection::contributeToAutoscale(Viewport& v) const {
    for (const auto& poly : polys)
        for (auto p : poly) {
            v.x.min = std::min(v.x.min, p.x); v.x.max = std::max(v.x.max, p.x);
            v.y.min = std::min(v.y.min, p.y); v.y.max = std::max(v.y.max, p.y);
        }
}

void QuadMesh::draw(render::Cmd& cmd, render::Renderer& r,
                    const Axes& axes, Rect2D rect) {
    if (rows == 0 || cols == 0 ||
        corners.size() < size_t(rows + 1) * (cols + 1))
        return;
    Extent2D res = r.gpu().extent();
    auto clip = clipOf(rect);
    auto& spine = r.gpu().spine();
    auto ring = clipRingPx(axes, rect);
    Color def{0.121f, 0.466f, 0.705f, 1};
    for (uint32_t row = 0; row < rows; ++row)
        for (uint32_t col = 0; col < cols; ++col) {
            size_t i = size_t(row) * cols + col;
            Point2D c00 = corners[size_t(row) * (cols + 1) + col];
            Point2D c01 = corners[size_t(row) * (cols + 1) + col + 1];
            Point2D c11 = corners[size_t(row + 1) * (cols + 1) + col + 1];
            Point2D c10 = corners[size_t(row + 1) * (cols + 1) + col];
            std::array<Point2D, 4> q{toPx(axes, rect, c00),
                                     toPx(axes, rect, c01),
                                     toPx(axes, rect, c11),
                                     toPx(axes, rect, c10)};
            std::vector<Point2D> tris{q[0], q[1], q[2], q[0], q[2], q[3]};
            if (!ring.empty())
                tris = clipTrianglesToPolygon(tris, ring);
            if (!tris.empty())
                spine.drawTriangles(cmd, clip, res, tris,
                                    at(cellColors, i, def));
        }
}

void QuadMesh::contributeToAutoscale(Viewport& v) const {
    for (auto p : corners) {
        v.x.min = std::min(v.x.min, p.x); v.x.max = std::max(v.x.max, p.x);
        v.y.min = std::min(v.y.min, p.y); v.y.max = std::max(v.y.max, p.y);
    }
}

void TriMeshCollection::draw(render::Cmd& cmd, render::Renderer& r,
                             const Axes& axes, Rect2D rect) {
    Extent2D res = r.gpu().extent();
    auto clip = clipOf(rect);
    auto& spine = r.gpu().spine();
    auto ring = clipRingPx(axes, rect);
    Color def{0.121f, 0.466f, 0.705f, 1};
    for (size_t i = 0; i < triangles.size(); ++i) {
        auto t = triangles[i];
        std::vector<Point2D> tris{toPx(axes, rect, vertices[t[0]]),
                                  toPx(axes, rect, vertices[t[1]]),
                                  toPx(axes, rect, vertices[t[2]])};
        if (!ring.empty())
            tris = clipTrianglesToPolygon(tris, ring);
        if (!tris.empty())
            spine.drawTriangles(cmd, clip, res, tris, at(faceColors, i, def));
    }
}

void TriMeshCollection::contributeToAutoscale(Viewport& v) const {
    for (auto p : vertices) {
        v.x.min = std::min(v.x.min, p.x); v.x.max = std::max(v.x.max, p.x);
        v.y.min = std::min(v.y.min, p.y); v.y.max = std::max(v.y.max, p.y);
    }
}

// ═══ Picking (§16) ════════════════════════════════════════════════════════

bool PatchCollection::contains(const Axes&, Point2D pt) const {
    for (const auto& p : patches)
        if (p.path.containsPoint(pt)) return true;
    return false;
}

bool PolyCollection::contains(const Axes&, Point2D pt) const {
    // Ray casting per polygon.
    for (const auto& poly : polys) {
        if (poly.size() < 3) continue;
        bool inside = false;
        for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
            const auto& a = poly[i];
            const auto& b = poly[j];
            if ((a.y > pt.y) != (b.y > pt.y) &&
                pt.x < (b.x - a.x) * (pt.y - a.y) / (b.y - a.y) + a.x)
                inside = !inside;
        }
        if (inside) return true;
    }
    return false;
}
} // namespace volcano::plot

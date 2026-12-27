// volcano/plot/CollectionsVector.cpp — path-collection subclasses + vector (PDF/SVG) emit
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


// ═══ path-collection subclasses ═══════════════════════════════════════════

namespace {

std::vector<Point2D> radiiToSizes(const std::vector<float>& radii) {
    std::vector<Point2D> s;
    s.reserve(radii.size());
    for (float r : radii) s.push_back({r, r});
    return s;
}

} // namespace

CircleCollection::CircleCollection(std::vector<float> radii,
                                   std::vector<Point2D> offs)
    : PathCollection(Path::unitCircle(), std::move(offs)) {
    sizes = radiiToSizes(radii);
}

RegularPolyCollection::RegularPolyCollection(int n, std::vector<float> radii,
                                             std::vector<Point2D> offs)
    : PathCollection(Path::unitRegularPolygon(n), std::move(offs)) {
    sizes = radiiToSizes(radii);
}

AsteriskPolygonCollection::AsteriskPolygonCollection(
    int n, std::vector<float> radii, std::vector<Point2D> offs)
    : PathCollection(Path::unitAsterisk(n), std::move(offs)) {
    sizes = radiiToSizes(radii);
    strokeOnly = true;
}

// ═══ Vector emit (§17: PDF/SVG/EPS/PGF export) ═════════════════════════════

void Collection::emitSubpaths(render::VectorCanvas& c,
                              const std::vector<Path::Subpath>& subs,
                              Color face, Color edge, float lw,
                              std::span<const float> dash,
                              const std::string& hatchStr,
                              float hatchSpacing,
                              std::span<const Point2D> clipRing) {
    if (face.a > 0.0f) {
        for (const auto& sp : subs) {
            if (!sp.closed || sp.points.size() < 3) continue;
            if (clipRing.empty()) {
                c.polygon(sp.points, face);
            } else {
                auto tris = clipTrianglesToPolygon(
                    earClip(sp.points), clipRing);
                for (size_t i = 0; i + 2 < tris.size(); i += 3) {
                    Point2D t[3] = {tris[i], tris[i+1], tris[i+2]};
                    c.polygon(t, face);
                }
            }
        }
    }
    // mpl draws hatch regardless of face alpha (hatch.color/edge).
    if (!hatchStr.empty()) {
        render::VectorCanvas::Pen pen;
        pen.color = edge.a > 0 ? edge : Color::black();
        pen.width = std::max(0.6f, hatchSpacing * 0.1f);
        for (const auto& sp : subs) {
            if (!sp.closed || sp.points.size() < 3) continue;
            auto tris = hatchTriangles(sp.points, hatchStr, hatchSpacing);
            if (!clipRing.empty())
                tris = clipTrianglesToPolygon(tris, clipRing);
            // hatchTriangles returns a triangle soup; emit as quads→
            // polygons per triangle.
            for (size_t i = 0; i + 2 < tris.size(); i += 3) {
                Point2D t[3] = {tris[i], tris[i+1], tris[i+2]};
                c.polygon(t, pen.color);
            }
        }
    }
    if (edge.a > 0.0f && lw > 0.0f) {
        render::VectorCanvas::Pen pen;
        pen.color = edge; pen.width = lw;
        pen.dashes.assign(dash.begin(), dash.end());
        for (const auto& sp : subs) {
            if (sp.points.size() < 2) continue;
            std::vector<Point2D> pts = sp.points;
            if (sp.closed) pts.push_back(pts.front());
            if (clipRing.empty()) {
                c.polyline(pts, pen);
            } else {
                for (auto& piece : clipPolylineToPolygon(pts, clipRing))
                    c.polyline(piece, pen);
            }
        }
    }
}

namespace {

/// Shift every point of every subpath (pixel space).
void shiftSubs(std::vector<Path::Subpath>& subs, Point2D off) {
    for (auto& sp : subs)
        for (auto& pt : sp.points) { pt.x += off.x; pt.y += off.y; }
}

/// Per-pass color/width resolution for a path-effect draw. mpl:
///   Stroke       → gc overrides (foreground/linewidth), face kept
///   PatchShadow  → fill-only copy, face = shadow_rgbFace or rgbFace*rho
///   LineShadow   → stroke-only copy, edge = shadow_color or fg*rho
struct FxPass { Color face, edge; float lw; };

FxPass fxPass(const PathEffect& e, Color face, Color edge, float lw,
              float dpi) {
    switch (e.kind) {
    case PathEffect::Kind::Stroke: {
        // mpl _update_gc: foreground/linewidth/alpha overrides.
        Color f = face, ed = e.foreground.value_or(edge);
        if (e.alpha) { f.a = *e.alpha; ed.a = *e.alpha; }
        return {f, ed, e.strokeWidthPx(lw, dpi)};
    }
    case PathEffect::Kind::PatchShadow: {
        // mpl: (rgbFace or (1,1,1)) * rho; stroke suppressed.
        Color base = face.a > 0 ? face : Color::white();
        Color shadow = e.shadowColor.value_or(
            Color{base.r * e.rho, base.g * e.rho, base.b * e.rho, 1.0f});
        shadow.a = e.shadowAlpha;
        return {shadow, Color::transparent(), 0.0f};
    }
    case PathEffect::Kind::LineShadow: {
        // mpl: shadow_color ('k' default) or gc foreground × rho.
        Color shadow = e.shadowColor.value_or(
            Color{edge.r * e.rho, edge.g * e.rho, edge.b * e.rho, 1.0f});
        shadow.a = e.shadowAlpha;
        return {Color::transparent(), shadow,
                e.strokeWidthPx(lw, dpi)};
    }
    case PathEffect::Kind::Normal: break;
    }
    return {face, edge, lw};
}

} // namespace

void Collection::drawSubpathsFx(render::Cmd& cmd,
                                render::Renderer& r,
                                Rect2D clip, Extent2D res,
                                std::vector<Path::Subpath> subs,
                                Color face, Color edge, float lw,
                                std::span<const float> dash,
                                const std::string& hatch, float hatchSpacing,
                                float sketchScale, float sketchLength,
                                std::span<const Point2D> clipRing,
                                std::span<const PathEffect> fx, float dpi) {
    if (fx.empty()) {
        drawSubpaths(cmd, r, clip, res, subs, face, edge, lw, dash, hatch,
                     hatchSpacing, sketchScale, sketchLength, clipRing);
        return;
    }
    for (const auto& e : fx) {
        auto pass = subs;
        shiftSubs(pass, e.offsetPx(dpi));
        auto [f2, e2, lw2] = fxPass(e, face, edge, lw, dpi);
        bool shadow = e.kind == PathEffect::Kind::PatchShadow ||
                      e.kind == PathEffect::Kind::LineShadow;
        drawSubpaths(cmd, r, clip, res, pass, f2, e2, lw2, dash,
                     shadow ? "" : hatch, hatchSpacing,
                     sketchScale, sketchLength, clipRing);
        if (e.thenNormal)
            drawSubpaths(cmd, r, clip, res, subs, face, edge, lw, dash,
                         hatch, hatchSpacing, sketchScale, sketchLength,
                         clipRing);
    }
}

void Collection::emitSubpathsFx(render::VectorCanvas& c,
                                std::vector<Path::Subpath> subs,
                                Color face, Color edge, float lw,
                                std::span<const float> dash,
                                const std::string& hatch, float hatchSpacing,
                                std::span<const Point2D> clipRing,
                                std::span<const PathEffect> fx, float dpi) {
    if (fx.empty()) {
        emitSubpaths(c, subs, face, edge, lw, dash, hatch, hatchSpacing,
                     clipRing);
        return;
    }
    for (const auto& e : fx) {
        auto pass = subs;
        shiftSubs(pass, e.offsetPx(dpi));
        auto [f2, e2, lw2] = fxPass(e, face, edge, lw, dpi);
        bool noHatch = e.kind == PathEffect::Kind::PatchShadow ||
                       e.kind == PathEffect::Kind::LineShadow;
        emitSubpaths(c, pass, f2, e2, lw2,
                     e.kind == PathEffect::Kind::Stroke ? dash
                                                        : std::span<const float>{},
                     noHatch ? "" : hatch, hatchSpacing, clipRing);
        if (e.thenNormal)
            emitSubpaths(c, subs, face, edge, lw, dash, hatch, hatchSpacing,
                         clipRing);
    }
}

void PatchCollection::emitVector(render::VectorCanvas& c, const Axes& axes,
                                 Rect2D rect) {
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
        emitSubpathsFx(c, subs, p.style.face, p.style.edge,
                       p.style.lineWidth * axes.dpi() / 72.0f, dash, p.style.hatch,
                       p.style.hatchSpacing, ring, pathEffects,
                       axes.dpi());
    }
}

void PathCollection::emitVector(render::VectorCanvas& c, const Axes& axes,
                                Rect2D rect) {
    if (offsets.empty()) return;
    auto ring = clipRingPx(axes, rect);
    auto proto = path.toPolylines();
    Color defFace = faceColors.empty() ? Color{0.121f, 0.466f, 0.705f, 1}
                                       : Color{};
    Color defEdge = edgeColors.empty() ? Color{0, 0, 0, 0} : Color{};
    float ppu = float(rect.width) /
                std::max(1e-9f, axes.viewport().x.span());
    float ppv = float(rect.height) /
                std::max(1e-9f, axes.viewport().y.span());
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
        emitSubpathsFx(c, subs, face, at(edgeColors, i, defEdge), lw, dash,
                       hatch, hatchSpacing, ring, pathEffects,
                       axes.dpi());
    }
}

void LineCollection::emitVector(render::VectorCanvas& c, const Axes& axes,
                                Rect2D rect) {
    Color def{0.121f, 0.466f, 0.705f, 1};
    auto ring = clipRingPx(axes, rect);
    const float dpi = axes.dpi();
    for (size_t i = 0; i < segments.size(); ++i) {
        std::vector<Point2D> px;
        px.reserve(segments[i].size());
        for (auto p : segments[i]) px.push_back(toPx(axes, rect, p));
        float lw = at(lineWidths, i, 1.5f) * axes.dpi() / 72.0f;
        Color col = at(edgeColors, i, def);
        std::vector<float> dash = dashes;
        for (auto& v : dash) v *= axes.dpi() / 72.0f;
        if (dash.empty()) dash = dashPattern(lineStyle, lw);
        auto pass = [&](Point2D off, Color pc, float plw) {
            std::vector<Point2D> pxs = px;
            for (auto& q : pxs) { q.x += off.x; q.y += off.y; }
            std::vector<std::vector<Point2D>> pieces{std::move(pxs)};
            if (!ring.empty())
                pieces = clipPolylineToPolygon(pieces[0], ring);
            if (pieces.empty() || pc.a <= 0) return;
            render::VectorCanvas::Pen pen;
            pen.color = pc; pen.width = plw;
            pen.dashes = dash;
            for (auto& piece : pieces) c.polyline(piece, pen);
        };
        if (pathEffects.empty()) {
            pass({0.0f, 0.0f}, col, lw);
            continue;
        }
        for (const auto& e : pathEffects) {
            Color pc = col; float plw = lw;
            switch (e.kind) {
            case PathEffect::Kind::Stroke:
                pc = e.foreground.value_or(col);
                plw = e.strokeWidthPx(lw, dpi);
                break;
            case PathEffect::Kind::LineShadow:
            case PathEffect::Kind::PatchShadow:
                pc = e.shadowColor.value_or(
                    Color{col.r * e.rho, col.g * e.rho, col.b * e.rho,
                          1.0f});
                pc.a = e.shadowAlpha;
                plw = e.strokeWidthPx(lw, dpi);
                break;
            case PathEffect::Kind::Normal: break;
            }
            pass(e.offsetPx(dpi), pc, plw);
            if (e.thenNormal) pass({0.0f, 0.0f}, col, lw);
        }
    }
}

void PolyCollection::emitVector(render::VectorCanvas& c, const Axes& axes,
                                Rect2D rect) {
    auto ring = clipRingPx(axes, rect);
    Color defFace{0.121f, 0.466f, 0.705f, 1};
    Color defEdge{0, 0, 0, 0};
    for (size_t i = 0; i < polys.size(); ++i) {
        Path::Subpath sp;
        sp.closed = true;
        sp.points.reserve(polys[i].size());
        for (auto p : polys[i]) sp.points.push_back(toPx(axes, rect, p));
        float lw = at(lineWidths, i, 1.0f) * axes.dpi() / 72.0f;
        std::vector<float> dash = dashes;
        for (auto& v : dash) v *= axes.dpi() / 72.0f;
        if (dash.empty()) dash = dashPattern(lineStyle, lw);
        emitSubpathsFx(c, {sp}, at(faceColors, i, defFace),
                       at(edgeColors, i, defEdge), lw, dash, hatch,
                       hatchSpacing, ring, pathEffects, axes.dpi());
    }
}

void QuadMesh::emitVector(render::VectorCanvas& c, const Axes& axes,
                          Rect2D rect) {
    if (rows == 0 || cols == 0 ||
        corners.size() < size_t(rows + 1) * (cols + 1))
        return;
    auto ring = clipRingPx(axes, rect);
    Color def{0.121f, 0.466f, 0.705f, 1};
    for (uint32_t row = 0; row < rows; ++row)
        for (uint32_t col = 0; col < cols; ++col) {
            size_t i = size_t(row) * cols + col;
            Point2D q[4] = {
                toPx(axes, rect, corners[size_t(row) * (cols + 1) + col]),
                toPx(axes, rect, corners[size_t(row) * (cols + 1) + col + 1]),
                toPx(axes, rect,
                     corners[size_t(row + 1) * (cols + 1) + col + 1]),
                toPx(axes, rect, corners[size_t(row + 1) * (cols + 1) + col])};
            if (ring.empty()) {
                c.polygon(q, at(cellColors, i, def));
            } else {
                std::vector<Point2D> tris{q[0], q[1], q[2],
                                          q[0], q[2], q[3]};
                tris = clipTrianglesToPolygon(tris, ring);
                for (size_t i = 0; i + 2 < tris.size(); i += 3) {
                    Point2D t[3] = {tris[i], tris[i+1], tris[i+2]};
                    c.polygon(t, at(cellColors, i, def));
                }
            }
        }
}

void TriMeshCollection::emitVector(render::VectorCanvas& c, const Axes& axes,
                                   Rect2D rect) {
    auto ring = clipRingPx(axes, rect);
    Color def{0.121f, 0.466f, 0.705f, 1};
    for (size_t i = 0; i < triangles.size(); ++i) {
        auto t = triangles[i];
        Point2D tri[3] = {toPx(axes, rect, vertices[t[0]]),
                          toPx(axes, rect, vertices[t[1]]),
                          toPx(axes, rect, vertices[t[2]])};
        if (ring.empty()) {
            c.polygon(tri, at(faceColors, i, def));
        } else {
            std::vector<Point2D> tris{tri[0], tri[1], tri[2]};
            tris = clipTrianglesToPolygon(tris, ring);
            for (size_t i = 0; i + 2 < tris.size(); i += 3) {
                Point2D t3[3] = {tris[i], tris[i+1], tris[i+2]};
                c.polygon(t3, at(faceColors, i, def));
            }
        }
    }
}

} // namespace volcano::plot

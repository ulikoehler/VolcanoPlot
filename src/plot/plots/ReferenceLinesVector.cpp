// volcano/plot/plots/ReferenceLinesVector.cpp — emitVector paths for
// the reference lines/spans. See ReferenceLines.cpp for the model.
#include "volcano/plot/plots/ReferenceLines.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "../VectorEmitHelpers.hpp"
#include "volcano/backend/Backend.hpp"
#include <algorithm>
#include <map>
#include <tuple>

namespace volcano::plot {

// ═══════════════════════════════════════════════════════════════════════════
// Vector emit for the reference lines/spans
// ═══════════════════════════════════════════════════════════════════════════

void AxhLine::emitVector(render::VectorCanvas& c, const Axes& axes,
                         Rect2D rect) {
    float py = rect.y +
        (1.0f - axes.dataToFraction({0.0f, y_}).y) * float(rect.height);
    render::VectorCanvas::Pen pen;
    pen.color = color_; pen.width = width_ * axes.dpi() / 72.0f;
    Point2D seg[2] = {{float(rect.x), py}, {float(rect.x + rect.width), py}};
    c.polyline(seg, pen);
}

void AxvLine::emitVector(render::VectorCanvas& c, const Axes& axes,
                         Rect2D rect) {
    float px = rect.x +
        axes.dataToFraction({x_, 0.0f}).x * float(rect.width);
    render::VectorCanvas::Pen pen;
    pen.color = color_; pen.width = width_ * axes.dpi() / 72.0f;
    Point2D seg[2] = {{px, float(rect.y)}, {px, float(rect.y + rect.height)}};
    c.polyline(seg, pen);
}

void AxLine::emitVector(render::VectorCanvas& c, const Axes& axes,
                        Rect2D rect) {
    auto toPx = [&](Point2D d) {
        auto f = axes.dataToFraction(d);
        return Point2D{rect.x + f.x * rect.width,
                       rect.y + (1.0f - f.y) * rect.height};
    };
    Point2D p1 = toPx(xy1_), p2 = toPx(xy2_);
    float dx = p2.x - p1.x, dy = p2.y - p1.y;
    // Liang–Barsky clip of the segment p1->p2 against the axes rect,
    // widened so the infinite line is bounded by the rect edges.
    float x0 = float(rect.x), y0 = float(rect.y);
    float x1 = float(rect.x + rect.width), y1 = float(rect.y + rect.height);
    float t0 = -1e9f, t1 = 1e9f;
    auto clip1 = [&](float p, float q) -> int {
        if (p == 0.0f) return q < 0.0f ? 0 : 1;
        float tt = q / p;
        if (p < 0.0f) { if (tt > t1) return 0; if (tt > t0) t0 = tt; }
        else          { if (tt < t0) return 0; if (tt < t1) t1 = tt; }
        return 1;
    };
    if (!clip1(-dx, p1.x - x0) || !clip1(dx, x1 - p1.x) ||
        !clip1(-dy, p1.y - y0) || !clip1(dy, y1 - p1.y))
        return;
    Point2D seg[2] = {{p1.x + t0 * dx, p1.y + t0 * dy},
                      {p1.x + t1 * dx, p1.y + t1 * dy}};
    render::VectorCanvas::Pen pen;
    pen.color = color_; pen.width = width_ * axes.dpi() / 72.0f;
    c.polyline(seg, pen);
}

void AxhSpan::emitVector(render::VectorCanvas& c, const Axes& axes,
                         Rect2D rect) {
    float pa = rect.y +
        (1.0f - axes.dataToFraction({0.0f, std::min(y1_, y2_)}).y) *
            float(rect.height);
    float pb = rect.y +
        (1.0f - axes.dataToFraction({0.0f, std::max(y1_, y2_)}).y) *
            float(rect.height);
    Point2D q[4] = {{float(rect.x), pb}, {float(rect.x + rect.width), pb},
                    {float(rect.x + rect.width), pa}, {float(rect.x), pa}};
    c.polygon(q, color_);
}

void AxvSpan::emitVector(render::VectorCanvas& c, const Axes& axes,
                         Rect2D rect) {
    float pa = rect.x +
        axes.dataToFraction({std::min(x1_, x2_), 0.0f}).x *
            float(rect.width);
    float pb = rect.x +
        axes.dataToFraction({std::max(x1_, x2_), 0.0f}).x *
            float(rect.width);
    Point2D q[4] = {{pa, float(rect.y)}, {pb, float(rect.y)},
                    {pb, float(rect.y + rect.height)},
                    {pa, float(rect.y + rect.height)}};
    c.polygon(q, color_);
}

void Vlines::emitVector(render::VectorCanvas& c, const Axes& axes,
                        Rect2D rect) {
    auto toPx = pxMapper(axes, rect);
    render::VectorCanvas::Pen pen;
    pen.color = color_; pen.width = width_ * axes.dpi() / 72.0f;
    for (float x : xPositions_) {
        Point2D seg[2] = {toPx({x, yMin_}), toPx({x, yMax_})};
        c.polyline(seg, pen);
    }
}

void Hlines::emitVector(render::VectorCanvas& c, const Axes& axes,
                        Rect2D rect) {
    auto toPx = pxMapper(axes, rect);
    render::VectorCanvas::Pen pen;
    pen.color = color_; pen.width = width_ * axes.dpi() / 72.0f;
    for (float y : yPositions_) {
        Point2D seg[2] = {toPx({xMin_, y}), toPx({xMax_, y})};
        c.polyline(seg, pen);
    }
}

} // namespace volcano::plot

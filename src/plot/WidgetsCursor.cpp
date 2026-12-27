// volcano/plot/WidgetsCursor.cpp — cursor widgets
#include "volcano/plot/Widgets.hpp"
#include "volcano/plot/Axes.hpp"
#include "volcano/plot/Plot.hpp"
#include "WidgetsInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>

namespace volcano::plot {

// ---------------------------------------------------------------- Cursor
bool Cursor::handleEvent(const Event& e) {
    if (!active || !ax_) return false;
    if (isMotion(e) && e.inaxes == ax_) {
        pos_ = {e.x, e.y};
        hasPos_ = true;
        return false; // passive: don't consume
    }
    if (isMotion(e)) hasPos_ = false;
    return false;
}

void Cursor::draw(WidgetPainter& p) {
    if (!visible || !ax_ || !hasPos_) return;
    auto& r = ax_->rect;
    Point2D v[2] = {{pos_.x, float(r.y)}, {pos_.x, float(r.y + r.height)}};
    Point2D h[2] = {{float(r.x), pos_.y}, {float(r.x + r.width), pos_.y}};
    p.line(v, color, lineWidth);
    p.line(h, color, lineWidth);
}

// ---------------------------------------------------------------- MultiCursor
bool MultiCursor::handleEvent(const Event& e) {
    if (!active) return false;
    if (isMotion(e)) {
        bool inside = e.inaxes && std::ranges::find(axes_, e.inaxes) != axes_.end();
        hasPos_ = inside;
        pos_ = {e.x, e.y};
    }
    return false;
}

void MultiCursor::draw(WidgetPainter& p) {
    if (!visible || !hasPos_) return;
    for (auto* ax : axes_) {
        auto& r = ax->rect;
        Point2D h[2] = {{float(r.x), pos_.y}, {float(r.x + r.width), pos_.y}};
        Point2D v[2] = {{pos_.x, float(r.y)}, {pos_.x, float(r.y + r.height)}};
        // Vertical line only inside the axes the cursor is over is mpl
        // behavior for the y line; mpl MultiCursor draws the horizontal
        // line in all axes at the same canvas y.
        p.line(h, color, 1.0f);
        p.line(v, color, 1.0f);
    }
}


} // namespace volcano::plot

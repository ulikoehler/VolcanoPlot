// volcano/plot/WidgetsSelect.cpp — data-selection widgets (span/rectangle/polygon/lasso)
#include "volcano/plot/Widgets.hpp"
#include "volcano/plot/Axes.hpp"
#include "volcano/plot/Plot.hpp"
#include "WidgetsInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>

namespace volcano::plot {

// ---------------------------------------------------------------- SpanSelector
SpanSelector::SpanSelector(Axes* ax, std::string dir)
    : direction(std::move(dir)), ax_(ax) {}

bool SpanSelector::handleEvent(const Event& e) {
    if (!active || !ax_ || e.inaxes != ax_) {
        if (isRelease(e)) dragging_ = false;
        return false;
    }
    bool horiz = direction != "y";
    float v = horiz ? e.dataPos.x : e.dataPos.y;
    if (isPress(e)) {
        dragging_ = true;
        anchor_ = v;
        selection = std::pair{anchor_, v};
        return true;
    }
    if (dragging_ && isMotion(e)) {
        selection = std::pair{std::min(anchor_, v), std::max(anchor_, v)};
        return true;
    }
    if (dragging_ && isRelease(e)) {
        dragging_ = false;
        selection = std::pair{std::min(anchor_, v), std::max(anchor_, v)};
        if (onSelect) onSelect(selection->first, selection->second);
        return true;
    }
    return false;
}

void SpanSelector::draw(WidgetPainter& p) {
    if (!visible || !ax_ || !selection) return;
    auto& r = ax_->rect;
    bool horiz = direction != "y";
    if (horiz) {
        auto f0 = ax_->dataToFraction({selection->first, 0}).x;
        auto f1 = ax_->dataToFraction({selection->second, 0}).x;
        p.fillRect({r.x + int32_t(f0 * r.width), r.y,
                    uint32_t((f1 - f0) * r.width), r.height}, kSelect);
    } else {
        auto f0 = ax_->dataToFraction({0, selection->first}).y;
        auto f1 = ax_->dataToFraction({0, selection->second}).y;
        float y0 = r.y + (1 - f1) * r.height;
        p.fillRect({r.x, int32_t(y0), r.width,
                    uint32_t((f1 - f0) * r.height)}, kSelect);
    }
}

// ---------------------------------------------------------------- RectangleSelector
bool RectangleSelector::handleEvent(const Event& e) {
    if (!active || !ax_ || e.inaxes != ax_) {
        if (isRelease(e)) dragging_ = false;
        return false;
    }
    if (isPress(e)) {
        dragging_ = true;
        anchor_ = e.dataPos;
        selection = std::pair{anchor_, e.dataPos};
        return true;
    }
    if (dragging_ && isMotion(e)) {
        selection = std::pair{anchor_, e.dataPos};
        return true;
    }
    if (dragging_ && isRelease(e)) {
        dragging_ = false;
        selection = std::pair{anchor_, e.dataPos};
        if (onSelect)
            onSelect(std::min(anchor_.x, e.dataPos.x),
                     std::min(anchor_.y, e.dataPos.y),
                     std::max(anchor_.x, e.dataPos.x),
                     std::max(anchor_.y, e.dataPos.y));
        return true;
    }
    return false;
}

void RectangleSelector::draw(WidgetPainter& p) {
    if (!visible || !ax_ || !selection) return;
    auto& r = ax_->rect;
    auto toPx = [&](Point2D d) {
        auto f = ax_->dataToFraction(d);
        return Point2D{float(r.x) + f.x * float(r.width),
                        float(r.y) + (1 - f.y) * float(r.height)};
    };
    auto a = toPx(selection->first), b = toPx(selection->second);
    Rect2D box{int32_t(std::min(a.x, b.x)), int32_t(std::min(a.y, b.y)),
               uint32_t(std::abs(b.x - a.x)), uint32_t(std::abs(b.y - a.y))};
    p.fillRect(box, kSelect);
    p.outlineRect(box, kAccent);
}

// ---------------------------------------------------------------- PolygonSelector
bool PolygonSelector::handleEvent(const Event& e) {
    if (!active || !ax_) return false;
    if (e.type == Event::Type::KeyPress &&
        (e.key == "\r" || e.key == "Enter" || e.key == "enter") &&
        !verts_.empty()) {
        if (onSelect) onSelect(verts_);
        verts_.clear();
        return true;
    }
    if (e.inaxes != ax_) {
        if (isMotion(e)) hasHover_ = false;
        return false;
    }
    if (isMotion(e)) { hover_ = {e.x, e.y}; hasHover_ = true; return false; }
    if (isPress(e) && e.dblclick) {
        if (!verts_.empty()) {
            if (onSelect) onSelect(verts_);
            verts_.clear();
        }
        return true;
    }
    if (isPress(e)) {
        verts_.push_back(e.dataPos);
        return true;
    }
    return false;
}

void PolygonSelector::draw(WidgetPainter& p) {
    if (!visible || !ax_ || verts_.empty()) return;
    auto& r = ax_->rect;
    auto toPx = [&](Point2D d) {
        auto f = ax_->dataToFraction(d);
        return Point2D{float(r.x) + f.x * float(r.width),
                        float(r.y) + (1 - f.y) * float(r.height)};
    };
    std::vector<Point2D> pts;
    for (auto& v : verts_) pts.push_back(toPx(v));
    if (hasHover_) pts.push_back(hover_);
    if (pts.size() >= 2) p.line(pts, kAccent, 1.5f);
}

// ---------------------------------------------------------------- LassoSelector
bool LassoSelector::handleEvent(const Event& e) {
    if (!active || !ax_) return false;
    if (isPress(e) && e.inaxes == ax_) {
        dragging_ = true;
        path_.clear();
        path_.push_back(e.dataPos);
        return true;
    }
    if (dragging_ && isMotion(e)) {
        if (e.inaxes == ax_) path_.push_back(e.dataPos);
        return true;
    }
    if (dragging_ && isRelease(e)) {
        dragging_ = false;
        if (e.inaxes == ax_) path_.push_back(e.dataPos);
        if (onSelect && path_.size() > 1) onSelect(path_);
        return true;
    }
    return false;
}

void LassoSelector::draw(WidgetPainter& p) {
    if (!visible || !ax_ || path_.size() < 2) return;
    auto& r = ax_->rect;
    std::vector<Point2D> pts;
    pts.reserve(path_.size());
    for (auto& d : path_) {
        auto f = ax_->dataToFraction(d);
        pts.push_back({float(r.x) + f.x * float(r.width),
                            float(r.y) + (1 - f.y) * float(r.height)});
    }
    p.line(pts, kAccent, 1.5f);
}


} // namespace volcano::plot

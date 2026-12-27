// volcano/plot/Axes.cpp
#include "volcano/plot/Axes.hpp"
#include "volcano/plot/Collections.hpp"
#include "volcano/plot/Dates.hpp"
#include "volcano/plot/Specialized.hpp"
#include "volcano/plot/plots/ReferenceLines.hpp"
#include "volcano/plot/plots/HeatmapPlot.hpp"
#include "volcano/plot/plots/QuiverKeyPlot.hpp"
#include "volcano/plot/plots/LinePlot.hpp"
#include "volcano/plot/plots/ScatterPlot.hpp"
#include "volcano/plot/plots/SpyPlot.hpp"
#include "volcano/plot/plots/MatshowPlot.hpp"
#include "volcano/plot/plots/PiePlot.hpp"
#include "volcano/plot/plots/BoxPlot.hpp"
#include "volcano/plot/Plot.hpp"
#include "volcano/plot/Rc.hpp"
#include "volcano/plot/Ticks.hpp"
#include "volcano/render/primitives/ReduceRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace volcano::plot {

bool Axes::containsPoint(Point2D displayPx) const noexcept {
    // mpl Bbox.contains: axes rect in display px (canvas Y-down).
    return displayPx.x >= float(rect.x) &&
           displayPx.x <= float(rect.x) + float(rect.width) &&
           displayPx.y >= float(rect.y) &&
           displayPx.y <= float(rect.y) + float(rect.height);
}

bool Axes::contains(Point2D displayPx) const noexcept {
    // mpl Artist.contains uses pickradius tolerance around the edge.
    if (!pickable()) return false;
    float r = pickRadius_;
    return displayPx.x >= float(rect.x) - r &&
           displayPx.x <= float(rect.x) + float(rect.width) + r &&
           displayPx.y >= float(rect.y) - r &&
           displayPx.y <= float(rect.y) + float(rect.height) + r;
}

float Axes::dataRatio() const noexcept {
    // mpl get_data_ratio: yspan/xspan of the view interval, floored at
    // 1e-300 against degenerate ranges.
    const auto& vp = viewport_;
    double xs = std::max(std::abs(double(vp.x.span())), 1e-300);
    double ys = std::max(std::abs(double(vp.y.span())), 1e-300);
    return static_cast<float>(ys / xs);
}

float Axes::dataRatioLog() const noexcept {
    // mpl get_data_ratio_log: same over log10 of the view interval.
    const auto& vp = viewport_;
    double xs = std::max(std::abs(std::log10(std::abs(double(vp.x.max))) -
                                std::log10(std::abs(double(vp.x.min)))),
                         1e-300);
    double ys = std::max(std::abs(std::log10(std::abs(double(vp.y.max))) -
                                std::log10(std::abs(double(vp.y.min)))),
                         1e-300);
    return static_cast<float>(ys / xs);
}

void Axes::applyAspect() {
    // mpl apply_aspect: adjustable='box' shrinks the axes rect (anchor
    // positions it inside the allocated cell); 'datalim' expands the
    // view limits instead. box_aspect overrides the target w/h ratio.
    float w = static_cast<float>(rect.width),
          h = static_cast<float>(rect.height);
    if (w <= 0.0f || h <= 0.0f) return;
    float xs, ys;
    if (projection_.kind == ProjectionKind::Rectilinear) {
        xs = std::fabs(viewport_.x.span());
        ys = std::fabs(viewport_.y.span());
    } else {
        auto b = transform().view;
        xs = std::fabs(b.x.span());
        ys = std::fabs(b.y.span());
    }
    float target;   // required w/h
    if (boxAspect_) {
        target = *boxAspect_;
    } else {
        if (aspect_ != AspectMode::Equal || xs <= 0.0f || ys <= 0.0f)
            return;
        target = xs / ys;
    }
    if (adjustable_ == Adjustable::Box) {
        Rect2D r = rect;
        if (w / h > target) {
            uint32_t nw = static_cast<uint32_t>(h * target);
            r.x += static_cast<int32_t>((w - nw) * anchorX_);
            r.width = nw;
        } else {
            uint32_t nh = static_cast<uint32_t>(w / target);
            r.y += static_cast<int32_t>((h - nh) * anchorY_);
            r.height = nh;
        }
        rect = r;
    } else if (xs > 0.0f && ys > 0.0f) {
        // adjustable='datalim': expand the smaller data range until
        // xs/ys == target (px/unit equal when aspect='equal', or the
        // box ratio when box_aspect is set).
        float pxPerX = w / xs, pxPerY = h / ys;
        if (pxPerX > pxPerY) {
            float need = w / pxPerY;
            float mid = (viewport_.x.min + viewport_.x.max) / 2.0f;
            viewport_.x = {mid - need / 2.0f, mid + need / 2.0f};
        } else {
            float need = h / pxPerX;
            float mid = (viewport_.y.min + viewport_.y.max) / 2.0f;
            viewport_.y = {mid - need / 2.0f, mid + need / 2.0f};
        }
    }
    touch();
}

Transform2D Axes::transform() const {
    Transform2D t;
    t.scaleX = xScale_;
    t.scaleY = yScale_;
    t.projection = projection_;
    t.logX = logX();
    t.logY = logY();
    if (projection_.kind == ProjectionKind::Rectilinear) {
        // View in display space: apply each axis scale to its limits.
        t.view.x = {xScale_.forward(viewport_.x.min),
                    xScale_.forward(viewport_.x.max)};
        t.view.y = {yScale_.forward(viewport_.y.min),
                    yScale_.forward(viewport_.y.max)};
        t.view.z = viewport_.z;
    } else if (projection_.kind == ProjectionKind::Polar) {
        // Data is (theta, r); the view is the projected plane bounds.
        float rmax = std::max(std::fabs(viewport_.y.min),
                              std::fabs(viewport_.y.max));
        if (rmax <= 0.0f) rmax = 1.0f;
        t.view = projection_.bounds(rmax);
    } else {
        // Geo projections: fixed natural bounds of the projected plane.
        t.view = projection_.bounds();
    }
    return t;
}

Point2D Axes::dataToFraction(Point2D p) const {
    if (projection_.kind != ProjectionKind::Rectilinear) {
        auto pp = projection_.forward({xScale_.forward(p.x),
                                     yScale_.forward(p.y)});
        auto b = transform().view;
        float fx = b.x.span() != 0 ? (pp.x - b.x.min) / b.x.span() : 0.5f;
        float fy = b.y.span() != 0 ? (pp.y - b.y.min) / b.y.span() : 0.5f;
        return {fx, fy};
    }
    float fx = viewport_.x.span() != 0
        ? (xScale_.forward(p.x) - xScale_.forward(viewport_.x.min)) /
          (xScale_.forward(viewport_.x.max) - xScale_.forward(viewport_.x.min))
        : 0.5f;
    float fy = viewport_.y.span() != 0
        ? (yScale_.forward(p.y) - yScale_.forward(viewport_.y.min)) /
          (yScale_.forward(viewport_.y.max) - yScale_.forward(viewport_.y.min))
        : 0.5f;
    return {fx, fy};
}

Point2D Axes::fractionToData(Point2D f) const {
    // Invert scale + viewport; projection inverse is not available.
    float dx = xScale_.forward(viewport_.x.min);
    float dxs = xScale_.forward(viewport_.x.max) - dx;
    float dy = yScale_.forward(viewport_.y.min);
    float dys = yScale_.forward(viewport_.y.max) - dy;
    return {xScale_.inverse(dx + f.x * dxs),
            yScale_.inverse(dy + f.y * dys)};
}

Point2D Axes::canvasToFraction(Point2D px) const {
    float w = std::max(float(rect.width), 1.0f);
    float h = std::max(float(rect.height), 1.0f);
    return {(px.x - rect.x) / w,
            1.0f - (px.y - rect.y) / h};
}

// ── Units / categorical & date axes ─────────────────────────────────────────

void Axes::applyAxisInfo(const UnitConverter& conv, char axis) {
    auto info = conv.axisInfo(axis == 'y' ? "y" : "x", this);
    auto& st = axis == 'y' ? style_.yAxis : style_.xAxis;
    if (info.locator) st.ticks.locator = info.locator;
    if (info.formatter) st.ticks.formatter = info.formatter;
    if (info.minorLocator) st.ticks.minorLocator = info.minorLocator;
    if (info.minorFormatter)
        st.ticks.minorFormatter = info.minorFormatter;
    if (!info.label.empty()) st.label = info.label;
}

void Axes::xaxis_date() {
    registerBuiltinConverters();
    dates::DateConverter conv;
    applyAxisInfo(conv, 'x');
    touch();
}

void Axes::yaxis_date() {
    registerBuiltinConverters();
    dates::DateConverter conv;
    applyAxisInfo(conv, 'y');
    touch();
}

void Axes::installCategoryTicks(char axis) {
    const auto& cats = axis == 'y' ? yCategories_ : xCategories_;
    std::vector<float> locs(cats.size());
    std::iota(locs.begin(), locs.end(), 0.0f);
    auto loc = std::make_shared<FixedLocator>(std::move(locs));
    auto fmt = std::make_shared<FixedFormatter>(cats);
    if (axis == 'y') {
        style_.yAxis.ticks.locator = std::move(loc);
        style_.yAxis.ticks.formatter = std::move(fmt);
    } else {
        style_.xAxis.ticks.locator = std::move(loc);
        style_.xAxis.ticks.formatter = std::move(fmt);
    }
}

void Axes::setXCategories(std::vector<std::string> labels) {
    xCategories_ = std::move(labels);
    installCategoryTicks('x');
    touch();
}

void Axes::setYCategories(std::vector<std::string> labels) {
    yCategories_ = std::move(labels);
    installCategoryTicks('y');
    touch();
}

int Axes::xCategoryIndex(std::string_view label) {
    for (size_t i = 0; i < xCategories_.size(); ++i)
        if (xCategories_[i] == label) return int(i);
    xCategories_.emplace_back(label);
    installCategoryTicks('x');
    return int(xCategories_.size()) - 1;
}

int Axes::yCategoryIndex(std::string_view label) {
    for (size_t i = 0; i < yCategories_.size(); ++i)
        if (yCategories_[i] == label) return int(i);
    yCategories_.emplace_back(label);
    installCategoryTicks('y');
    return int(yCategories_.size()) - 1;
}


} // namespace volcano::plot

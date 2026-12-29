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

void Axes::setXbound(float lower, float upper) {
    setXbound(std::optional<float>(lower), std::optional<float>(upper));
}

void Axes::setYbound(float lower, float upper) {
    setYbound(std::optional<float>(lower), std::optional<float>(upper));
}

void Axes::setXbound(std::optional<float> lower, std::optional<float> upper) {
    // mpl set_xbound: get the displayed (sorted) bounds, fill the None
    // sides from them, then assign sorted((lower, upper), reverse=
    // inverted) — so an inverted axis keeps its inversion and a bound
    // can never be written into the wrong slot mid-update.
    auto& r = viewport_.x;
    float lo = lower.value_or(std::min(r.min, r.max));
    float hi = upper.value_or(std::max(r.min, r.max));
    if (hi < lo) std::swap(lo, hi);
    if (xAxisInverted()) { r.min = hi; r.max = lo; }
    else                 { r.min = lo; r.max = hi; }
    manualX_ = true;
    touch();
}

void Axes::setYbound(std::optional<float> lower, std::optional<float> upper) {
    auto& r = viewport_.y;
    float lo = lower.value_or(std::min(r.min, r.max));
    float hi = upper.value_or(std::max(r.min, r.max));
    if (hi < lo) std::swap(lo, hi);
    if (yAxisInverted()) { r.min = hi; r.max = lo; }
    else                 { r.min = lo; r.max = hi; }
    manualY_ = true;
    touch();
}

void Axes::locatorParams(std::string_view axis, const LocatorParams& p) {
    auto apply = [&](TickConfig& tc, const AxisScale& scale,
                     float& margin) {
        auto* mnl = dynamic_cast<MaxNLocator*>(tc.locator.get());
        if (!mnl && scale.kind != ScaleKind::Linear && tc.locator == nullptr) {
            // mpl: on a non-linear axis the major locator is a
            // LogLocator/SymmetricalLogLocator/etc. — locator_params
            // forwards to set_params, which ignores the kwargs.
            if (p.tight) margin = 0.0f;
            return;
        }
        if (!mnl) {
            // mpl: locator_params forwards to the current locator's
            // set_params; locators other than MaxNLocator/AutoLocator
            // ignore (with a warning) params they don't understand.
            // 'tight' is an autoscale option and still applies.
            if (tc.locator) {
                if (p.tight) margin = 0.0f;
                return;
            }
            auto loc = std::make_shared<MaxNLocator>();
            // mpl AutoLocator: nbins='auto' — derived from the axis'
            // tick space by axisTicks (capped by tc.nbins).
            loc->setNbinsAuto();
            mnl = loc.get();
            tc.locator = std::move(loc);
        }
        if (p.nbins) mnl->setNbins(*p.nbins);
        if (p.steps) mnl->setSteps(*p.steps);
        if (p.integer) mnl->setInteger(*p.integer);
        if (p.symmetric) mnl->setSymmetric(*p.symmetric);
        if (p.prune) mnl->setPrune(*p.prune);
        if (p.minNTicks) mnl->setMinNTicks(*p.minNTicks);
        if (p.tight) margin = 0.0f;
    };
    if (axis == "x" || axis == "both")
        apply(style_.xAxis.ticks, xScale_, marginX_);
    if (axis == "y" || axis == "both")
        apply(style_.yAxis.ticks, yScale_, marginY_);
    touch();
}

bool Axes::axis(std::string_view option) {
    if (option == "off") {
        setAxisOff();
    } else if (option == "on") {
        setAxisOn(true);
    } else if (option == "equal" || option == "square") {
        setAspect(AspectMode::Equal);
    } else if (option == "auto") {
        setAspect(AspectMode::Auto);
    } else if (option == "scaled" || option == "image") {
        // mpl: equal aspect with adjustable="datalim".
        setAspect(AspectMode::Equal);
        setAdjustable(Adjustable::DataLim);
    } else if (option == "tight") {
        margins(0.0f);
    } else {
        return false;
    }
    touch();
    return true;
}

bool Axes::isLastRow() const {
    if (subplotSpec_ && subplotSpec_->grid)
        return subplotSpec_->row + subplotSpec_->rowSpan ==
               subplotSpec_->grid->rows();
    if (!figure_) return true;
    // Non-grid placement (inset/twin/fraction): last row means no
    // sibling axes horizontally overlapping us extends below our rect.
    const float bottom = float(rect.y) + float(rect.height);
    for (const auto& p : figure_->placements()) {
        const Axes* sib = p.axes.get();
        if (sib == this) continue;
        const auto& r = sib->rect;
        bool overlapX = r.x < rect.x + rect.width &&
                        rect.x < r.x + r.width;
        if (overlapX && r.y + r.height > bottom + 1.0f)
            return false;
    }
    return true;
}

bool Axes::isFirstCol() const {
    if (subplotSpec_ && subplotSpec_->grid)
        return subplotSpec_->col == 0;
    if (!figure_) return true;
    for (const auto& p : figure_->placements()) {
        const Axes* sib = p.axes.get();
        if (sib == this) continue;
        const auto& r = sib->rect;
        bool overlapY = r.y < rect.y + rect.height &&
                        rect.y < r.y + r.height;
        if (overlapY && r.x < float(rect.x) - 1.0f)
            return false;
    }
    return true;
}

std::vector<const IPlot*> Axes::drawOrder() const {
    std::vector<const IPlot*> order;
    order.reserve(plots_.size());
    for (const auto& p : plots_) order.push_back(p.get());
    std::stable_sort(order.begin(), order.end(),
                     [](const IPlot* a, const IPlot* b) {
                         return a->zorder < b->zorder;
                     });
    return order;
}

std::vector<const IPlot*> Axes::pick(Point2D dataPt) const {
    auto order = drawOrder();
    std::vector<const IPlot*> hits;
    for (auto it = order.rbegin(); it != order.rend(); ++it)
        if ((*it)->contains(*this, dataPt)) hits.push_back(*it);
    return hits;
}

TablePlot& Axes::table(std::vector<std::vector<std::string>> cellText,
                       std::string loc) {
    auto t = std::make_unique<TablePlot>();
    t->cellText = std::move(cellText);
    t->loc = std::move(loc);
    auto* raw = t.get();
    addPlot(std::move(t));
    return *raw;
}

void Axes::setXscale(std::string_view name) {
    if (name == "linear")      xScale_ = AxisScale::linear();
    else if (name == "log")    xScale_ = AxisScale::log();
    else if (name == "symlog") xScale_ = AxisScale::symlog();
    else if (name == "logit")  xScale_ = AxisScale::logit();
    else if (name == "asinh")  xScale_ = AxisScale::asinh();
    else if (name == "mercator") xScale_ = AxisScale::mercator();
    touch();
}

void Axes::setYscale(std::string_view name) {
    if (name == "linear")      yScale_ = AxisScale::linear();
    else if (name == "log")    yScale_ = AxisScale::log();
    else if (name == "symlog") yScale_ = AxisScale::symlog();
    else if (name == "logit")  yScale_ = AxisScale::logit();
    else if (name == "asinh")  yScale_ = AxisScale::asinh();
    else if (name == "mercator") yScale_ = AxisScale::mercator();
    touch();
}

void Axes::setZscale(std::string_view name) {
    if (name == "linear")      zScale_ = AxisScale::linear();
    else if (name == "log")    zScale_ = AxisScale::log();
    else if (name == "symlog") zScale_ = AxisScale::symlog();
    else if (name == "logit")  zScale_ = AxisScale::logit();
    else if (name == "asinh")  zScale_ = AxisScale::asinh();
    else if (name == "mercator") zScale_ = AxisScale::mercator();
    touch();
}

void Axes::setThetaZeroLocation(std::string_view loc) {
    constexpr float kHalfPi = 1.5707963267948966f;
    constexpr float kPi = 3.14159265358979323846f;
    if (loc == "N")      projection_.thetaOffset = kHalfPi;
    else if (loc == "S") projection_.thetaOffset = -kHalfPi;
    else if (loc == "W") projection_.thetaOffset = kPi;
    else if (loc == "E") projection_.thetaOffset = 0.0f;
    else if (loc == "NE") projection_.thetaOffset = kHalfPi / 2.0f;
    else if (loc == "NW") projection_.thetaOffset = 3.0f * kHalfPi / 2.0f;
    else if (loc == "SE") projection_.thetaOffset = -kHalfPi / 2.0f;
    else if (loc == "SW") projection_.thetaOffset = -3.0f * kHalfPi / 2.0f;
    touch();
}

void Axes::shareX(Axes& other) {
    shareXWith_.push_back(&other);
    other.shareXWith_.push_back(this);
    other.viewport_.x = viewport_.x;
    other.manualX_ = manualX_;
    touch();
    other.touch();
}

void Axes::shareY(Axes& other) {
    shareYWith_.push_back(&other);
    other.shareYWith_.push_back(this);
    other.viewport_.y = viewport_.y;
    other.manualY_ = manualY_;
    touch();
    other.touch();
}

void Axes::shareZ(Axes& other) {
    shareZWith_.push_back(&other);
    other.shareZWith_.push_back(this);
    other.viewport_.z = viewport_.z;
    other.manualZ_ = manualZ_;
    touch();
    other.touch();
}

Axes* Axes::twinx() {
    return figure_ ? figure_->twinx(*this) : nullptr;
}

Axes* Axes::twiny() {
    return figure_ ? figure_->twiny(*this) : nullptr;
}

Axes* Axes::insetAxes(float x, float y, float w, float h) {
    return figure_ ? figure_->insetAxes(*this, x, y, w, h) : nullptr;
}

void Axes::secondaryXaxis(std::function<float(float)> forward,
                          std::function<float(float)> inverse,
                          std::string label) {
    secondaryX_ = SecondaryAxis{std::move(forward), std::move(inverse),
                                std::move(label), true};
    touch();
}

void Axes::secondaryYaxis(std::function<float(float)> forward,
                          std::function<float(float)> inverse,
                          std::string label) {
    secondaryY_ = SecondaryAxis{std::move(forward), std::move(inverse),
                                std::move(label), true};
    touch();
}

void Axes::tickParams(std::string_view axis, std::string_view direction,
                      float majorSize, float minorSize,
                      float majorWidth, float minorWidth) {
    auto apply = [&](TickConfig& t) {
        if (!direction.empty()) t.direction = std::string(direction);
        if (majorSize >= 0.0f) t.majorSize = majorSize;
        if (minorSize >= 0.0f) t.minorSize = minorSize;
        if (majorWidth >= 0.0f) t.majorWidth = majorWidth;
        if (minorWidth >= 0.0f) t.minorWidth = minorWidth;
    };
    if (axis == "x" || axis == "both") apply(style_.xAxis.ticks);
    if (axis == "y" || axis == "both") apply(style_.yAxis.ticks);
    touch();
}

void Axes::ticklabelFormat(std::string_view axis, std::string_view style,
                           std::pair<int, int> scilimits,
                           bool useOffset, bool useMathText) {
    auto f = std::make_shared<ScalarFormatter>();
    f->scilimits = scilimits;
    f->useOffset = useOffset;
    f->useMathText = useMathText;
    if (style == "sci" || style == "scientific") {
        f->forceSci = true;
    } else if (style == "plain") {
        f->useOffset = false;
        f->scilimits = {INT32_MIN / 2, INT32_MAX / 2};
    }
    if (axis == "x" || axis == "both") style_.xAxis.ticks.formatter = f;
    if (axis == "y" || axis == "both") style_.yAxis.ticks.formatter = f;
    touch();
}

void Axes::grid(bool on, std::string_view which, std::string_view axis) {
    auto apply = [&](AxisStyle& a) {
        a.grid = on;
        a.gridWhich = std::string(which);
        if (which != "major") a.ticks.minor = true; // need minor ticks
    };
    if (axis == "x" || axis == "both") apply(style_.xAxis);
    if (axis == "y" || axis == "both") apply(style_.yAxis);
    touch();
}

} // namespace volcano::plot

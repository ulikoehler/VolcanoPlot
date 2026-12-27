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

Axes::Axes() : style_(rc::params()) {
    reseedCycler();
    applyStyleAutoscale();
}

void Axes::touch() noexcept {
    stale_ = true;
    if (figure_) figure_->markStale();
}

void IPlot::touch() noexcept {
    if (owner_) owner_->touch();
}

void Axes::setStyle(FigureStyle s) {
    style_ = std::move(s);
    // mpl figure.dpi is a single global rcParam, not a per-axes knob —
    // a style's dpi applies to the whole figure.
    if (figure_) figure_->style().dpi = style_.dpi;
    reseedCycler();
    applyStyleAutoscale();
    touch();
}

void Axes::applyStyleAutoscale() {
    // mpl Axes.__init__ reads axes.xmargin/ymargin into the axes.
    marginX_ = style_.xMargin;
    marginY_ = style_.yMargin;
    // mpl _internal.classic_mode: the default AutoLocator becomes
    // MaxNLocator(nbins=9, steps=[1,2,5,10]). Only installed when the
    // axis still uses the implicit default (no user locator/positions).
    if (!style_.classicMode) return;
    auto install = [](TickConfig& tc, const AxisScale& s) {
        if (tc.locator || tc.positions ||
            s.kind != ScaleKind::Linear) return;
        auto loc = std::make_shared<MaxNLocator>(9);
        loc->setSteps({1.0f, 2.0f, 5.0f, 10.0f});
        tc.locator = std::move(loc);
    };
    install(style_.xAxis.ticks, xScale_);
    install(style_.yAxis.ticks, yScale_);
}

float Axes::dpi() const noexcept {
    return figure_ ? figure_->dpi() : style_.dpi;
}

void Axes::reseedCycler() {
    // Seed the prop cycle from the style; default to tab10 like matplotlib.
    if (!style_.propCycle.empty())
        cycler_ = Cycler::ofEntries(style_.propCycle);
    else if (style_.colorCycle.size() > 0)
        cycler_ = Cycler::ofColors(style_.colorCycle.colors);
    else {
        std::vector<Color> tab10;
        for (int i = 0; i < 10; ++i) tab10.push_back(ColorCycle::at(i));
        cycler_ = Cycler::ofColors(std::move(tab10));
    }
}

IPlot* Axes::addPlot(std::shared_ptr<IPlot> plot) {
    IPlot* raw = plot.get();
    raw->setOwner(this);
    if (!cycler_.empty()) {
        const auto& props = cycler_.peek();
        if (raw->applyCycleProps(props)) cycler_.advance();
    }
    // Style-level defaults (e.g. lines.linewidth) fill anything the
    // caller and the prop cycle left at auto.
    raw->applyStyleDefaults(style_);
    // mpl Axes.scatter (classic mode only): margins are raised to
    // >=0.05 to make room for the finite marker size.
    if (style_.classicMode)
        if (auto* sc = dynamic_cast<ScatterPlot*>(raw);
            sc && !sc->series().points.empty()) {
            if (marginX_ < 0.05f) marginX_ = 0.05f;
            if (marginY_ < 0.05f) marginY_ = 0.05f;
        }
    // mpl patch.force_edgecolor (classic): a collection with no
    // explicit edgecolors draws edges in patch.edgecolor.
    if (style_.patch.forceEdgeColor)
        if (auto* sc = dynamic_cast<ScatterPlot*>(raw);
            sc && !sc->series().markerEdgeColor)
            sc->series().markerEdgeColor = style_.patch.edgeColor;
    plots_.push_back(std::move(plot));
    // mpl: artist add merges into dataLim eagerly (update_datalim).
    auto [fx, fy] = raw->feedsData(*this);
    if (fx || fy) {
        Viewport tmp{std::numeric_limits<float>::infinity(),
                     -std::numeric_limits<float>::infinity(),
                     std::numeric_limits<float>::infinity(),
                     -std::numeric_limits<float>::infinity()};
        raw->contributeToAutoscaleScaled(tmp, xScale_, yScale_);
        if (fx) {
            dataLim_.x.min = std::min(dataLim_.x.min, tmp.x.min);
            dataLim_.x.max = std::max(dataLim_.x.max, tmp.x.max);
        }
        if (fy) {
            dataLim_.y.min = std::min(dataLim_.y.min, tmp.y.min);
            dataLim_.y.max = std::max(dataLim_.y.max, tmp.y.max);
        }
    }
    touch();
    return raw;
}

std::shared_ptr<IPlot> Axes::removePlot(const IPlot* p) {
    auto it = std::ranges::find_if(plots_, [&](const auto& up) {
        return up.get() == p;
    });
    if (it == plots_.end()) return nullptr;
    auto owned = std::move(*it);
    plots_.erase(it);
    owned->setOwner(nullptr);
    touch();
    return owned;
}

Patch& Axes::addPatch(Patch p) {
    auto coll = std::make_unique<PatchCollection>(std::vector<Patch>{std::move(p)});
    auto* raw = coll.get();
    addPlot(std::move(coll));
    return raw->patches.back();
}

Axes::SpineSpec& Axes::SpineSet::side(std::string_view s) {
    if (s == "left")   return left;
    if (s == "right")  return right;
    if (s == "bottom") return bottom;
    if (s == "top")    return top;
    throw std::invalid_argument(
        std::format("unknown spine side '{}'", s));
}
const Axes::SpineSpec& Axes::SpineSet::side(std::string_view s) const {
    return const_cast<SpineSet*>(this)->side(s);
}

void Axes::setSpineVisible(std::string_view side, bool visible) {
    if (side == "all") {
        spines_.left.visible = spines_.right.visible = visible;
        spines_.bottom.visible = spines_.top.visible = visible;
    } else {
        spines_.side(side).visible = visible;
    }
    touch();
}

// ─── mpl Axis.set_ticks_position / set_label_position ─────────────────
// Per-side furniture: 'top'/'bottom' move marks+labels to one side,
// 'both' adds marks to both sides (labels unchanged), 'none' clears
// marks (labels unchanged), 'default' resets (mpl: marks both, labels
// near — note mpl's default for set_ticks_position puts marks on both
// sides; rcParams xtick.top defaults False for a fresh axes, which our
// AxisFurniture{} matches).

void Axes::setXTicksPosition(std::string_view pos) {
    auto& f = xFurn_;
    if (pos == "top") {
        f.marksNear = false; f.marksFar = true;
        f.labelsNear = false; f.labelsFar = true;
    } else if (pos == "bottom") {
        f.marksNear = true; f.marksFar = false;
        f.labelsNear = true; f.labelsFar = false;
    } else if (pos == "both") {
        f.marksNear = f.marksFar = true;
    } else if (pos == "none") {
        f.marksNear = f.marksFar = false;
    } else if (pos == "default") {
        f.marksNear = true; f.marksFar = true;
        f.labelsNear = true; f.labelsFar = false;
    } else {
        throw std::invalid_argument(std::format(
            "set_ticks_position: unknown position '{}' "
            "(expected top/bottom/both/default/none)", pos));
    }
    touch();
}
void Axes::setYTicksPosition(std::string_view pos) {
    auto& f = yFurn_;
    if (pos == "right") {
        f.marksNear = false; f.marksFar = true;
        f.labelsNear = false; f.labelsFar = true;
    } else if (pos == "left") {
        f.marksNear = true; f.marksFar = false;
        f.labelsNear = true; f.labelsFar = false;
    } else if (pos == "both") {
        f.marksNear = f.marksFar = true;
    } else if (pos == "none") {
        f.marksNear = f.marksFar = false;
    } else if (pos == "default") {
        f.marksNear = true; f.marksFar = true;
        f.labelsNear = true; f.labelsFar = false;
    } else {
        throw std::invalid_argument(std::format(
            "set_ticks_position: unknown position '{}' "
            "(expected left/right/both/default/none)", pos));
    }
    touch();
}
void Axes::setXLabelPosition(std::string_view pos) {
    if (pos == "top") xFurn_.labelFar = true;
    else if (pos == "bottom") xFurn_.labelFar = false;
    else throw std::invalid_argument(std::format(
        "set_label_position: unknown position '{}' "
        "(expected top/bottom)", pos));
    touch();
}
void Axes::setYLabelPosition(std::string_view pos) {
    if (pos == "right") yFurn_.labelFar = true;
    else if (pos == "left") yFurn_.labelFar = false;
    else throw std::invalid_argument(std::format(
        "set_label_position: unknown position '{}' "
        "(expected left/right)", pos));
    touch();
}
// mpl Axis.tick_top()/tick_bottom()/tick_left()/tick_right(): move marks
// and labels to that side, but if labels were disabled on both sides
// (label1On and label2On both off) they stay off.

void Axes::xaxisTickTop() {
    const bool label = xFurn_.labelsNear || xFurn_.labelsFar;
    setXTicksPosition("top");
    xFurn_.labelsFar = label;
}
void Axes::xaxisTickBottom() {
    const bool label = xFurn_.labelsNear || xFurn_.labelsFar;
    setXTicksPosition("bottom");
    xFurn_.labelsNear = label;
}
void Axes::yaxisTickLeft() {
    const bool label = yFurn_.labelsNear || yFurn_.labelsFar;
    setYTicksPosition("left");
    yFurn_.labelsNear = label;
}
void Axes::yaxisTickRight() {
    const bool label = yFurn_.labelsNear || yFurn_.labelsFar;
    setYTicksPosition("right");
    yFurn_.labelsFar = label;
}

// mpl Axis._get_ticks_position(): near-marks+near-labels only → 1 (the
// near side name); far-marks+far-labels only → 2 (the far side name);
// both-marks+near-labels → "default"; anything else → "unknown".

std::string_view Axes::xTicksPosition() const {
    const auto& f = xFurn_;
    if (f.marksNear && !f.marksFar && f.labelsNear && !f.labelsFar)
        return "bottom";
    if (f.marksFar && !f.marksNear && f.labelsFar && !f.labelsNear)
        return "top";
    if (f.marksNear && f.marksFar && f.labelsNear && !f.labelsFar)
        return "default";
    return "unknown";
}
std::string_view Axes::yTicksPosition() const {
    const auto& f = yFurn_;
    if (f.marksNear && !f.marksFar && f.labelsNear && !f.labelsFar)
        return "left";
    if (f.marksFar && !f.marksNear && f.labelsFar && !f.labelsNear)
        return "right";
    if (f.marksNear && f.marksFar && f.labelsNear && !f.labelsFar)
        return "default";
    return "unknown";
}

Axes::SpineLineGeom Axes::spineLine(std::string_view side,
                                    Rect2D rect) const {
    // mpl Spine.set_position: resolve the spine's cross-axis pixel
    // coordinate, then its along-axis span (set_bounds in data coords).
    const auto& s = spines_.side(side);
    const bool horiz = side == "bottom" || side == "top";
    const bool farSide = side == "top" || side == "right";
    const float x0 = float(rect.x), y0 = float(rect.y);
    const float x1 = x0 + float(rect.width), y1 = y0 + float(rect.height);
    // Default edge: bottom→y1, top→y0, left→x0, right→x1.
    float pos = horiz ? (farSide ? y0 : y1) : (farSide ? x1 : x0);
    if (s.positionSet) {
        switch (s.posMode) {
        case SpineSpec::PosMode::Axes:
            // Fraction of the axes box (0 = bottom/left edge).
            pos = horiz ? y1 - s.posAmount * float(rect.height)
                        : x0 + s.posAmount * float(rect.width);
            break;
        case SpineSpec::PosMode::Data: {
            float f = horiz ? dataToFraction({0.0f, s.posAmount}).y
                            : dataToFraction({s.posAmount, 0.0f}).x;
            pos = horiz ? y1 - f * float(rect.height)
                        : x0 + f * float(rect.width);
            break;
        }
        case SpineSpec::PosMode::Outward: {
            // mpl ('outward', pts): move away from the axes center.
            float d = horiz ? (farSide ? -1.0f : 1.0f)
                            : (farSide ? 1.0f : -1.0f);
            pos += d * s.posAmount;
            break;
        }
        }
    }
    // Along-axis span: default the full edge; set_bounds narrows it
    // (data coords → pixels, clipped to the axes box).
    float from = horiz ? x0 : y0, to = horiz ? x1 : y1;
    if (s.bounds) {
        float a = horiz ? dataToFraction({s.bounds->first, 0.0f}).x
                        : dataToFraction({0.0f, s.bounds->first}).y;
        float b = horiz ? dataToFraction({s.bounds->second, 0.0f}).x
                        : dataToFraction({0.0f, s.bounds->second}).y;
        if (a > b) std::swap(a, b);
        if (horiz) { from = x0 + a * float(rect.width);
                     to   = x0 + b * float(rect.width); }
        else       { to   = y1 - a * float(rect.height);
                     from = y1 - b * float(rect.height); }
    }
    return {pos, from, to};
}

void Axes::clear() {
    // mpl Axes.cla(): remove every artist and reset the labeling,
    // limits, scales, legend and margins. Position (rect, subplot spec),
    // projection, sharing links and the style itself are kept.
    plots_.clear();
    texts_.clear();
    annotations_.clear();
    sizeBars_.clear();
    insetIndicators_.clear();
    anchoredTexts_.clear();
    xCategories_.clear();
    yCategories_.clear();
    viewport_ = {0.0f, 1.0f, 0.0f, 1.0f};
    dataLim_ = {std::numeric_limits<float>::infinity(),
                -std::numeric_limits<float>::infinity(),
                std::numeric_limits<float>::infinity(),
                -std::numeric_limits<float>::infinity()};
    manualLim_.reset();
    manualX_ = manualY_ = false;
    // mpl cla() re-reads axes.xmargin/ymargin from rcParams.
    marginX_ = style_.xMargin;
    marginY_ = style_.yMargin;
    xScale_ = yScale_ = AxisScale{};
    rgrids_.clear();
    thetagrids_.clear();
    rlabelPosition_ = 22.5f;
    aspect_ = AspectMode::Auto;
    adjustable_ = Adjustable::Box;
    boxAspect_.reset();
    secondaryX_.reset();
    secondaryY_.reset();
    style_.xAxis.label.clear();
    style_.yAxis.label.clear();
    style_.title.text.clear();
    style_.legend.visible = false;
    style_.colorbar.visible = false;
    touch();
}

} // namespace volcano::plot

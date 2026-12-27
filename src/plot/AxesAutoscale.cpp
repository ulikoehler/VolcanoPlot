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

void Axes::finalizeAutoscale(Viewport& v, bool tight,
                             const std::vector<float>& stickyX,
                             const std::vector<float>& stickyY) const {
    // Check each axis independently — a plot may only contribute to one
    // axis (e.g., AxhLine only contributes y, AxvLine only contributes x).
    if (v.x.min > v.x.max) v.x = {0,1};
    if (v.y.min > v.y.max) v.y = {0,1};
    if (v.z.min > v.z.max) v.z = {0,1};
    // Handle zero-span axes (e.g., single horizontal line at one y value).
    if (v.x.span() == 0) { v.x.min -= 0.5f; v.x.max += 0.5f; }
    if (v.y.span() == 0) { v.y.min -= 0.5f; v.y.max += 0.5f; }
    // Margins (mpl axes.xmargin/ymargin, default 5%). For non-linear
    // scales, pad in display (transformed) space and map back — padding
    // raw data space can push the lower bound outside the scale domain
    // (e.g., negative values on log).
    // mpl autoscale_view: sticky edges bound the margin expansion — the
    // padded limit is clamped back to the nearest sticky data value
    // (e.g. a bar's baseline at 0 keeps ylim from padding below 0).
    auto padAxis = [](Range& r, const AxisScale& s, float margin,
                      const std::vector<float>& sticky) {
        float lo = r.min - r.span() * margin;
        float hi = r.max + r.span() * margin;
        if (s.kind != ScaleKind::Linear) {
            float a = s.forward(r.min), b = s.forward(r.max);
            if (a > b) std::swap(a, b);
            float tpad = (b - a) * margin;
            lo = s.inverse(a - tpad);
            hi = s.inverse(b + tpad);
        }
        if (!sticky.empty()) {
            // mpl handle_single_axis: largest sticky <= lo-side data
            // limit (+tol) bounds the padded minimum; smallest sticky
            // >= hi-side data limit (-tol) bounds the padded maximum.
            float tol = 1e-5f * std::fabs(r.span());
            auto i0 = std::upper_bound(sticky.begin(), sticky.end(),
                                       r.min + tol);
            if (i0 != sticky.begin()) lo = std::max(lo, *std::prev(i0));
            auto i1 = std::lower_bound(sticky.begin(), sticky.end(),
                                       r.max - tol);
            if (i1 != sticky.end()) hi = std::min(hi, *i1);
        }
        r.min = lo; r.max = hi;
    };
    if (!tight) {
        padAxis(v.x, xScale_, marginX_, stickyX);
        padAxis(v.y, yScale_, marginY_, stickyY);
        // mpl autoscale_view: when not tight, the major locator's
        // view_limits may expand the padded range (round_numbers).
        applyViewLimits(v.x, style_.xAxis.ticks, xScale_);
        applyViewLimits(v.y, style_.yAxis.ticks, yScale_);
    }
}

void Axes::applyViewLimits(Range& r, const TickConfig& tc,
                           const AxisScale& s) const {
    const bool roundNumbers = style_.autolimitMode == "round_numbers";
    const Locator* loc = tc.locator.get();
    std::shared_ptr<Locator> resolved;
    if (loc) {
        // mpl nbins='auto' resolves via tick space (capped at 9); use
        // the standalone default — the axes rect isn't final here.
        if (const auto* mnl = dynamic_cast<const MaxNLocator*>(loc);
            mnl && mnl->autoNbins()) {
            auto copy = std::make_shared<MaxNLocator>(*mnl);
            copy->setNbins(9);
            resolved = std::move(copy);
            loc = resolved.get();
        }
    } else if (!tc.positions) {
        // mpl's default major locator by scale: AutoLocator on linear
        // (classic_mode: nbins=9, steps=[1,2,5,10]), LogLocator on log,
        // SymmetricalLogLocator on symlog, LogitLocator on logit.
        switch (s.kind) {
        case ScaleKind::Log:
        case ScaleKind::FunctionLog:
            resolved = std::make_shared<LogLocator>(
                s.param1 > 0.0f ? s.param1 : 10.0f);
            break;
        case ScaleKind::Symlog:
            resolved = std::make_shared<SymmetricalLogLocator>(
                s.param1, s.param3 > 1.0f ? s.param3 : 10.0f);
            break;
        case ScaleKind::Logit:
            resolved = std::make_shared<LogitLocator>();
            break;
        default: {
            auto mnl = std::make_shared<MaxNLocator>(9);
            if (style_.classicMode)
                mnl->setSteps({1.0f, 2.0f, 5.0f, 10.0f});
            else
                mnl->setSteps({1.0f, 2.0f, 2.5f, 5.0f, 10.0f});
            resolved = std::move(mnl);
        }}
        loc = resolved.get();
    }
    // Explicit positions → mpl FixedLocator (identity view_limits).
    if (!loc) return;
    auto [lo, hi] = loc->viewLimits(r.min, r.max, roundNumbers);
    r.min = lo; r.max = hi;
}

StickyEdges Axes::collectStickyEdges() const {
    StickyEdges out;
    if (!useStickyEdges) return out;
    for (const auto& p : plots_) {
        auto e = p->stickyEdges();
        out.x.insert(out.x.end(), e.x.begin(), e.x.end());
        out.y.insert(out.y.end(), e.y.begin(), e.y.end());
    }
    // mpl: the axes' own sticky_edges merge with the artists'.
    out.x.insert(out.x.end(), stickyEdges.x.begin(), stickyEdges.x.end());
    out.y.insert(out.y.end(), stickyEdges.y.begin(), stickyEdges.y.end());
    // mpl: sticky edges don't apply on log scales for nonpositive values.
    std::erase_if(out.x, [](float v) { return !std::isfinite(v); });
    std::erase_if(out.y, [](float v) { return !std::isfinite(v); });
    if (xScale_.kind == ScaleKind::Log)
        std::erase_if(out.x, [](float v) { return v <= 0.0f; });
    if (yScale_.kind == ScaleKind::Log)
        std::erase_if(out.y, [](float v) { return v <= 0.0f; });
    std::ranges::sort(out.x);
    std::ranges::sort(out.y);
    return out;
}

void Axes::updateDataLim(std::span<const Point2D> pts, bool updatex,
                         bool updatey) {
    // mpl: ignore_existing_data_limits makes the next update start from
    // an empty bbox; the flag is consumed (reset) by each update.
    if (ignoreExistingDataLimits) {
        manualLim_.reset();
        dataLim_ = { std::numeric_limits<float>::infinity(),
                     -std::numeric_limits<float>::infinity(),
                     std::numeric_limits<float>::infinity(),
                     -std::numeric_limits<float>::infinity() };
        ignoreExistingDataLimits = false;
    }
    Viewport& m = manualLim_.emplace(
        Viewport{ std::numeric_limits<float>::infinity(),
                  -std::numeric_limits<float>::infinity(),
                  std::numeric_limits<float>::infinity(),
                  -std::numeric_limits<float>::infinity() });
    for (auto p : pts) {
        if (updatex) {
            m.x.min = std::min(m.x.min, p.x);
            m.x.max = std::max(m.x.max, p.x);
            dataLim_.x.min = std::min(dataLim_.x.min, p.x);
            dataLim_.x.max = std::max(dataLim_.x.max, p.x);
        }
        if (updatey) {
            m.y.min = std::min(m.y.min, p.y);
            m.y.max = std::max(m.y.max, p.y);
            dataLim_.y.min = std::min(dataLim_.y.min, p.y);
            dataLim_.y.max = std::max(dataLim_.y.max, p.y);
        }
    }
    touch();
}

void Axes::relim(bool visibleOnly) {
    Viewport v{ std::numeric_limits<float>::infinity(),
                -std::numeric_limits<float>::infinity(),
                std::numeric_limits<float>::infinity(),
                -std::numeric_limits<float>::infinity(),
                std::numeric_limits<float>::infinity(),
                -std::numeric_limits<float>::infinity() };
    for (const auto& p : plots_) {
        if (visibleOnly && !p->visible) continue;
        // mpl: artists whose transform has no transData branch don't
        // feed the data limits; blended transforms feed each axis
        // independently (x=data/y=axes feeds only xlim).
        auto [fx, fy] = p->feedsData(*this);
        if (!fx && !fy) continue;
        if (fx && fy) {
            p->contributeToAutoscaleScaled(v, xScale_, yScale_);
            continue;
        }
        Viewport tmp{ std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest(),
                      std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest(),
                      std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest() };
        p->contributeToAutoscaleScaled(tmp, xScale_, yScale_);
        auto& r = fx ? v.x : v.y;
        const auto& s = fx ? tmp.x : tmp.y;
        r.min = std::min(r.min, s.min);
        r.max = std::max(r.max, s.max);
    }
    dataLim_ = v;
    // mpl: update_datalim contributions live in dataLim; keep them
    // merged across implicit relims (autoscale).
    if (manualLim_) {
        dataLim_.x.min = std::min(dataLim_.x.min, manualLim_->x.min);
        dataLim_.x.max = std::max(dataLim_.x.max, manualLim_->x.max);
        dataLim_.y.min = std::min(dataLim_.y.min, manualLim_->y.min);
        dataLim_.y.max = std::max(dataLim_.y.max, manualLim_->y.max);
    }
}

void Axes::autoscaleView(std::optional<bool> tight, bool scalex,
                       bool scaley) {
    // mpl autoscale_view: apply dataLim + margins to autoscale-enabled
    // axes, preserving inversion (set_bound keeps the direction). mpl's
    // 'tight' only skips the margin expansion; it does not zero the
    // margins (unlike autoscale(tight=...)). The manual flags are the
    // mpl autoscale-on flags — set*bound would flip them, so restore.
    Viewport v = dataLim_;
    bool t = tight.value_or(false);
    for (const auto& p : plots_)
        t |= p->tightAutoscale();
    auto sticky = collectStickyEdges();
    finalizeAutoscale(v, t, sticky.x, sticky.y);
    bool mx = manualX_, my = manualY_;
    if (scalex && !mx && v.x.min <= v.x.max) setXbound(v.x.min, v.x.max);
    if (scaley && !my && v.y.min <= v.y.max) setYbound(v.y.min, v.y.max);
    manualX_ = mx; manualY_ = my;
    touch();
}

void Axes::autoscale(std::optional<bool> enable, std::string_view axis,
                     std::optional<bool> tight) {
    bool sx = axis == "x" || axis == "both";
    bool sy = axis == "y" || axis == "both";
    if (enable) {
        if (sx) manualX_ = !*enable;
        if (sy) manualY_ = !*enable;
        sx = sx && !manualX_;
        sy = sy && !manualY_;
    }
    if (tight && *tight) {
        if (sx) marginX_ = 0.0f;
        if (sy) marginY_ = 0.0f;
    }
    if (sx || sy) {
        relim();
        // Apply without flipping the manual flags back on.
        Viewport v = dataLim_;
        bool t = tight.value_or(false);
        for (const auto& p : plots_)
            t |= p->tightAutoscale();
        auto sticky = collectStickyEdges();
        finalizeAutoscale(v, t, sticky.x, sticky.y);
        // mpl autoscale_view gates on get_autoscale*_on() — a manually
        // fixed axis is left alone when enable=None.
        bool mx = manualX_, my = manualY_;
        if (sx && !mx && v.x.min <= v.x.max) setXbound(v.x.min, v.x.max);
        if (sy && !my && v.y.min <= v.y.max) setYbound(v.y.min, v.y.max);
        manualX_ = mx; manualY_ = my;
        touch();
    }
}

void Axes::autoscale() {
    // Always iterate — the z (value) range feeds the colorbar even when
    // both spatial axes are manually fixed (mpl contourf sets the norm
    // independently of xlim/ylim).
    relim();
    Viewport v = dataLim_;
    bool tight = false;
    for (const auto& p : plots_)
        tight |= p->tightAutoscale();
    auto sticky = collectStickyEdges();
    finalizeAutoscale(v, tight, sticky.x, sticky.y);
    // mpl autoscale_view preserves the axis direction — an inverted
    // viewport (e.g. imshow origin='upper') stays inverted.
    if (!manualX_)
        viewport_.x = xAxisInverted() ? Range{v.x.max, v.x.min} : v.x;
    if (!manualY_)
        viewport_.y = yAxisInverted() ? Range{v.y.max, v.y.min} : v.y;
    if (v.z.min <= v.z.max) viewport_.z = v.z;
}

void Axes::autoscaleGpu(render::primitives::ReduceRenderer& reducer) {
    if (manualX_ && manualY_) {
        // Still collect the z range for the colorbar.
        for (const auto& p : plots_) {
            Viewport zv{ std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest(),
                         std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest(),
                         std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest() };
            p->contributeToAutoscaleScaled(zv, xScale_, yScale_);
            if (zv.z.min <= zv.z.max) viewport_.z = zv.z;
        }
        return;
    }
    Viewport v{ std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest(),
                std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest(),
                std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest() };
    // Each layer contributes via GPU reduce where possible, falling back to
    // CPU per-layer (the default IPlot::contributeToAutoscaleGpu behavior).
    bool tight = false;
    // Domain-limited scales (log/logit) must drop out-of-domain points,
    // which the raw GPU min/max reduce can't express — use the CPU path.
    bool clip = xScale_.clipsDomain() || yScale_.clipsDomain();
    for (const auto& p : plots_) {
        if (clip) p->contributeToAutoscaleScaled(v, xScale_, yScale_);
        else      p->contributeToAutoscaleGpu(reducer, v);
        tight |= p->tightAutoscale();
    }
    auto sticky = collectStickyEdges();
    // dataLim tracks the *raw* data limits (mpl dataLim); finalizeAutoscale
    // pads v in place, so capture the raw limits first.
    dataLim_ = v;
    finalizeAutoscale(v, tight, sticky.x, sticky.y);
    if (!manualX_)
        viewport_.x = xAxisInverted() ? Range{v.x.max, v.x.min} : v.x;
    if (!manualY_)
        viewport_.y = yAxisInverted() ? Range{v.y.max, v.y.min} : v.y;
    viewport_.z = v.z;
}

} // namespace volcano::plot

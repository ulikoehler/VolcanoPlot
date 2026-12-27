// volcano/plot/plots/ScatterPlot.cpp
#include "volcano/plot/plots/ScatterPlot.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "volcano/render/primitives/ReduceRenderer.hpp"
#include "volcano/backend/Backend.hpp"
#include "volcano/text/MathText.hpp"
#include "../MarkerDraw.hpp"
#include "../VectorEmitHelpers.hpp"

#include <algorithm>
#include <limits>

namespace volcano::plot {

void ScatterPlot::setData(std::vector<float> x, std::vector<float> y) {
    const size_t n = std::min(x.size(), y.size());
    series_.points.resize(n);
    for (size_t i = 0; i < n; ++i)
        series_.points[i] = {x[i], y[i]};
    dataDirty_ = true;
    touch();
}
void ScatterPlot::setOffsets(std::vector<Point2D> points) {
    series_.points = std::move(points);
    dataDirty_ = true;
    touch();
}

/// mpl scatter `c=<array>` colormapping — per-point colors through
/// `cmap_`+`norm_`, or the explicit `colors_` list. Empty return means
/// "uniform series color" (no colormapping configured).
std::vector<Color> ScatterPlot::pointColors() const {
    const size_t n = series_.points.size();
    std::vector<Color> colors;
    if (!colors_.empty()) {
        colors.assign(n, series_.resolvedColor());
        for (size_t i = 0; i < n && i < colors_.size(); ++i)
            colors[i] = colors_[i];
        for (auto& c : colors) c.a *= series_.alpha;
        return colors;
    }
    if (array_.empty()) return colors;
    ensureNorm();
    norm_->autoscale(array_);
    colors.resize(n);
    for (size_t i = 0; i < n; ++i) {
        float v = i < array_.size() ? array_[i] : 0.0f;
        Color c = cmap_->sample((*norm_)(v));
        c.a *= series_.alpha;
        colors[i] = c;
    }
    return colors;
}

/// Per-point marker diameters in pixels: sizes_ where provided,
/// series_.size elsewhere (mpl scatter s=<array> broadcast behavior).
/// Both are stored in points (mpl markersize units) and converted at
/// the effective render dpi, so savefig(dpi=...) scales markers.
std::vector<float> ScatterPlot::pointSizes() const {
    const size_t n = series_.points.size();
    const float kPtPx = (owner() ? owner()->dpi() : 100.0f) / 72.0f;
    std::vector<float> sizes(n, series_.size * kPtPx);
    for (size_t i = 0; i < n && i < sizes_.size(); ++i)
        sizes[i] = sizes_[i] * kPtPx;
    return sizes;
}

void ScatterPlot::setClim(std::optional<float> vmin,
                          std::optional<float> vmax) {
    ensureNorm();
    norm_->setVmin(vmin.value_or(std::nanf("")));
    norm_->setVmax(vmax.value_or(std::nanf("")));
    touch();
}

std::optional<Range> ScatterPlot::valueRange() const {
    if (array_.empty()) return {};
    ensureNorm();
    norm_->autoscale(array_);
    return Range{norm_->vmin(), norm_->vmax()};
}

void ScatterPlot::prepare(render::Renderer& r) {
    // Density splatting ('splatting' offload): the marker path stays the
    // default because splatting turns overdraw into density.
    splat_ = r.gpu().supportsScatterSplat() &&
             render::OffloadConfig::allowGpu(
                 render::OffloadConfig::global().splatting);
    if (prepared_) {
        // In-place update via memcpy (reallocs only on growth) — direct
        // series() writes stay correct, no dirty flag to bypass.
        auto colors = pointColors();
        if (colors.empty())
            colors.assign(series_.points.size(), series_.resolvedColor());
        auto sizes = pointSizes();
        renderer_->updatePoints(std::span{series_.points},
                               std::span{colors}, std::span{sizes});
        dataDirty_ = false;
        return;
    }
    if (!renderer_) renderer_ = r.gpu().createPointRenderer();

    auto colors = pointColors();
    if (colors.empty())
        colors.assign(series_.points.size(), series_.resolvedColor());
    auto sizes = pointSizes();
    renderer_->upload(std::span{series_.points}, std::span{colors}, std::span{sizes});
    prepared_ = true;
    dataDirty_ = false;
}

void ScatterPlot::contributeToAutoscale(Viewport& v) const {
    for (const auto& p : series_.points) {
        v.x.min = std::min(v.x.min, p.x);
        v.x.max = std::max(v.x.max, p.x);
        v.y.min = std::min(v.y.min, p.y);
        v.y.max = std::max(v.y.max, p.y);
    }
}

void ScatterPlot::contributeToAutoscaleScaled(Viewport& v,
                                              const AxisScale& xscale,
                                              const AxisScale& yscale) const {
    for (const auto& p : series_.points) {
        if (!pointInDomain(p, xscale, yscale) ||
            !std::isfinite(p.x) || !std::isfinite(p.y))
            continue;
        v.x.min = std::min(v.x.min, p.x); v.x.max = std::max(v.x.max, p.x);
        v.y.min = std::min(v.y.min, p.y); v.y.max = std::max(v.y.max, p.y);
    }
}

void ScatterPlot::contributeToAutoscaleGpu(
    render::primitives::ReduceRenderer& reducer, Viewport& v) const {
    auto r = reducer.reduceMinMax2D(renderer_->pointBuffer(), renderer_->pointCount());
    if (!r) { contributeToAutoscale(v); return; }
    v.x.min = std::min(v.x.min, r->minX);
    v.x.max = std::max(v.x.max, r->maxX);
    v.y.min = std::min(v.y.min, r->minY);
    v.y.max = std::max(v.y.max, r->maxY);
}

} // namespace volcano::plot

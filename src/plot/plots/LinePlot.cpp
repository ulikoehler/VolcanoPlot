// volcano/plot/plots/LinePlot.cpp
#include "volcano/plot/plots/LinePlot.hpp"
#include "volcano/render/Offload.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "volcano/render/primitives/ReduceRenderer.hpp"
#include "volcano/render/primitives/SpineRenderer.hpp"
#include "volcano/backend/Backend.hpp"
#include "volcano/plot/Stroke.hpp"
#include "volcano/text/MathText.hpp"
#include "../MarkerDraw.hpp"
#include "../VectorEmitHelpers.hpp"
#include "LinePlotInternal.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
namespace volcano::plot {
void LinePlot::setData(std::vector<float> x, std::vector<float> y) {
    const size_t n = std::min(x.size(), y.size());
    series_.points.resize(n);
    for (size_t i = 0; i < n; ++i)
        series_.points[i] = {x[i], y[i]};
    dataDirty_ = true;
    touch();
}
void LinePlot::setXdata(std::vector<float> x) {
    const size_t n = std::min(x.size(), series_.points.size());
    series_.points.resize(n);
    for (size_t i = 0; i < n; ++i) series_.points[i].x = x[i];
    dataDirty_ = true;
    touch();
}
void LinePlot::setYdata(std::vector<float> y) {
    const size_t n = std::min(y.size(), series_.points.size());
    series_.points.resize(n);
    for (size_t i = 0; i < n; ++i) series_.points[i].y = y[i];
    dataDirty_ = true;
    touch();
}

void LinePlot::prepare(render::Renderer& r) {
    if (prepared_) {
        // In-place update: memcpy into the host-visible buffer (reallocs
        // only on growth). Direct series() writes stay correct — there is
        // no dirty flag to bypass, the upload is just cheap.
        renderer_->updatePoints(std::span{series_.points});
        dataDirty_ = false;
        return;
    }
    if (!renderer_) renderer_ = r.gpu().createLineRenderer();
    renderer_->upload(std::span{series_.points}, series_.resolvedColor(),
                      series_.lineWidth);
    prepared_ = true;
    dataDirty_ = false;
}

void LinePlot::contributeToAutoscale(Viewport& v) const {
    for (const auto& p : series_.points) {
        v.x.min = std::min(v.x.min, p.x); v.x.max = std::max(v.x.max, p.x);
        v.y.min = std::min(v.y.min, p.y); v.y.max = std::max(v.y.max, p.y);
    }
}
void LinePlot::contributeToAutoscaleScaled(Viewport& v,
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
void LinePlot::contributeToAutoscaleGpu(
    render::primitives::ReduceRenderer& reducer, Viewport& v) const {
    auto r = reducer.reduceMinMax2D(renderer_->pointBuffer(), renderer_->pointCount());
    if (!r) { contributeToAutoscale(v); return; }
    v.x.min = std::min(v.x.min, r->minX); v.x.max = std::max(v.x.max, r->maxX);
    v.y.min = std::min(v.y.min, r->minY); v.y.max = std::max(v.y.max, r->maxY);
}
} // namespace volcano::plot

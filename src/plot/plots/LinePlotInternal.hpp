// volcano/plot/plots/LinePlotInternal.hpp — helpers shared across LinePlot*.cpp
#pragma once

#include "volcano/plot/plots/LinePlot.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <span>
#include <vector>

namespace volcano::plot {

/// Shared pixel-space polyline computation: drawStyle expansion, scale
/// masking (NaN splits) and data→pixel transform. Used by both the GPU
/// pre-pass (preDraw) and the CPU fallback in draw(). A non-null
/// `xf` (mpl transform=) bypasses dataToFraction — it maps to display
/// pixels directly.
inline std::vector<Point2D> pixelPoints(const Series2D& series, const Axes& axes,
                                        Rect2D rect, const Transform* xf = nullptr) {
    std::vector<Point2D> masked;
    std::span<const Point2D> src = series.points;
    if (!xf && (axes.xscale().clipsDomain() || axes.yscale().clipsDomain())) {
        masked = maskPointsForScales(src, axes.xscale(), axes.yscale());
        src = masked;
    }
    auto pts = applyDrawStyle(src, series.drawStyle);
    std::vector<Point2D> px;
    px.reserve(pts.size());
    for (const auto& p : pts) {
        if (xf) {
            px.push_back(xf->apply(p));
            continue;
        }
        auto f = axes.dataToFraction(p);
        px.push_back({rect.x + f.x * float(rect.width),
                      rect.y + (1.0f - f.y) * float(rect.height)});
    }
    return px;
}

/// mpl `Line2D` markevery subsampling (lines._mark_every_path): returns
/// the indices into `px` — the finite display-space marker positions —
/// that get a marker. `diag` is the axes-box diagonal in px, which mpl
/// uses to scale the fractional form (the transAxes bbox diagonal).
inline std::vector<size_t> markerIndices(const Series2D& series,
                                         std::span<const Point2D> px,
                                         float diag) {
    const size_t n = px.size();
    if (n == 0) return {};
    if (!series.markevery) {
        std::vector<size_t> all(n);
        std::iota(all.begin(), all.end(), size_t{0});
        return all;
    }
    std::vector<size_t> out;
    // verts[slice(start, None, step)] — python slice semantics.
    auto countForm = [&](long start, long step) {
        if (start < 0) start += long(n);
        if (step <= 0) {
            if (start >= 0 && start < long(n)) out.push_back(size_t(start));
            return;
        }
        for (long i = start; i < long(n); i += step)
            out.push_back(size_t(i));
    };
    // (start, step) float form: targets along the cumulative arc length
    // at `step` × diag spacing; the nearest actual vertex is used.
    auto fracForm = [&](double start, double step) {
        if (step <= 0 || diag <= 0) return;
        std::vector<double> delta(n);
        for (size_t i = 1; i < n; ++i)
            delta[i] = delta[i - 1] +
                std::hypot(px[i].x - px[i - 1].x, px[i].y - px[i - 1].y);
        const double scale = double(diag);
        for (double d = start * scale; d < delta.back(); d += step * scale) {
            size_t best = 0;
            double bd = std::abs(delta[0] - d);
            for (size_t i = 1; i < n; ++i) {
                double dd = std::abs(delta[i] - d);
                if (dd < bd) { bd = dd; best = i; }
            }
            // argmin is non-decreasing in d → consecutive dedup = unique.
            if (out.empty() || out.back() != best) out.push_back(best);
        }
    };
    const MarkerEvery& me = *series.markevery;
    if (const auto* v = std::get_if<int>(&me)) countForm(0, *v);
    else if (const auto* p = std::get_if<std::pair<int, int>>(&me))
        countForm(p->first, p->second);
    else if (const auto* v = std::get_if<float>(&me)) fracForm(0.0, *v);
    else if (const auto* p = std::get_if<std::pair<float, float>>(&me))
        fracForm(p->first, p->second);
    else if (const auto* idx = std::get_if<std::vector<int>>(&me)) {
        for (int i : *idx) {
            long j = i < 0 ? long(n) + i : i;
            if (j >= 0 && j < long(n)) out.push_back(size_t(j));
        }
    }
    return out;
}

} // namespace volcano::plot

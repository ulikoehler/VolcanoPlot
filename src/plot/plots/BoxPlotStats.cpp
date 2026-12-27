// volcano/plot/plots/BoxPlotStats.cpp
#include "volcano/plot/plots/BoxPlot.hpp"
#include "volcano/plot/Path.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/Offload.hpp"
#include "volcano/render/primitives/ReduceRenderer.hpp"
#include "volcano/backend/Backend.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>

namespace volcano::plot {

float BoxPlot::percentile(const std::vector<float>& sorted, float p) {
    if (sorted.empty()) return 0.0f;
    if (sorted.size() == 1) return sorted[0];
    float rank = p / 100.0f * (sorted.size() - 1);
    size_t lo = static_cast<size_t>(std::floor(rank));
    size_t hi = static_cast<size_t>(std::ceil(rank));
    if (lo == hi) return sorted[lo];
    float frac = rank - lo;
    return sorted[lo] * (1.0f - frac) + sorted[hi] * frac;
}

BoxPlot::Stats BoxPlot::computeStats(const std::vector<float>& data,
                                     render::Renderer* r) const {
    Stats s{};
    if (data.empty()) return s;

    // The `stats` offload sorts on the device (op 60, mailboxed back
    // one frame later); the CPU sort covers the first frame. The
    // bootstrap resample loop below stays on the CPU — it generates a
    // fresh buffer per iteration, so there is nothing to cache.
    std::vector<float> sorted;
    if (r && render::OffloadConfig::allowGpu(
                 render::OffloadConfig::global().stats)) {
        if (auto g = r->gpu().sortFloats(data); g && g->size() == data.size())
            sorted = std::move(*g);
    }
    if (sorted.size() != data.size()) {
        sorted = data;
        std::sort(sorted.begin(), sorted.end());
    }

    s.min = sorted.front();
    s.max = sorted.back();
    s.q1 = percentile(sorted, 25.0f);
    s.median = percentile(sorted, 50.0f);
    s.q3 = percentile(sorted, 75.0f);
    s.mean = std::accumulate(data.begin(), data.end(), 0.0f)
             / float(data.size());
    float iqr = s.q3 - s.q1;

    // Median CI for notched boxes (matplotlib bxp_stats).
    if (cfg_.bootstrap > 0) {
        // Bootstrap resample the median.
        std::mt19937 rng(0xC0FFEEu + uint32_t(data.size()));
        std::uniform_int_distribution<size_t> pick(0, data.size() - 1);
        std::vector<float> meds;
        meds.reserve(cfg_.bootstrap);
        for (uint32_t b = 0; b < cfg_.bootstrap; ++b) {
            std::vector<float> sample(data.size());
            for (auto& v : sample) v = data[pick(rng)];
            std::sort(sample.begin(), sample.end());
            meds.push_back(percentile(sample, 50.0f));
        }
        std::sort(meds.begin(), meds.end());
        s.notchLo = percentile(meds, 2.5f);
        s.notchHi = percentile(meds, 97.5f);
    } else {
        // Gaussian approximation: med ± 1.57·IQR/√n.
        float half = 1.57f * iqr / std::sqrt(float(data.size()));
        s.notchLo = s.median - half;
        s.notchHi = s.median + half;
    }

    // Compute whisker bounds.
    if (cfg_.whisker == BoxWhiskerType::MinMax) {
        s.whiskerLo = s.min;
        s.whiskerHi = s.max;
    } else if (cfg_.whisker == BoxWhiskerType::Percentile) {
        s.whiskerLo = percentile(sorted, cfg_.whiskerLo);
        s.whiskerHi = percentile(sorted, cfg_.whiskerHi);
    } else {
        // IQR 1.5: whiskers extend to the most extreme data point within
        // 1.5×IQR of the box edges.
        float loFence = s.q1 - 1.5f * iqr;
        float hiFence = s.q3 + 1.5f * iqr;
        // Find the actual data points at the whisker ends.
        s.whiskerLo = s.q1;  // fallback
        for (float v : sorted) {
            if (v >= loFence) { s.whiskerLo = v; break; }
        }
        s.whiskerHi = s.q3;  // fallback
        for (auto it = sorted.rbegin(); it != sorted.rend(); ++it) {
            if (*it <= hiFence) { s.whiskerHi = *it; break; }
        }
    }

    // Outliers: points beyond the whiskers.
    if (cfg_.showOutliers) {
        for (float v : data) {
            if (v < s.whiskerLo || v > s.whiskerHi)
                s.outliers.push_back(v);
        }
    }

    return s;
}

} // namespace volcano::plot

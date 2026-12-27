// volcano/plot/plots/HistPlotBins.cpp
#include "volcano/plot/plots/HistPlot.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/Offload.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "../VectorEmitHelpers.hpp"
#include "volcano/render/primitives/ReduceRenderer.hpp"
#include "volcano/backend/Backend.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <numeric>
#include <thread>
#include <unordered_map>
#include "HistPlotInternal.hpp"

namespace volcano::plot {

// GPU uniform-bin counting: workgroup-private bins in shared memory
// (≤1024 bins) merged via global atomics. Returns empty on failure.
void HistPlot::computeBins(render::Renderer* r) {
    // Merge all samples for shared bin-edge computation.
    std::vector<float> all;
    size_t total = 0;
    for (const auto& d : datasets_) total += d.size();
    all.reserve(total);
    for (const auto& d : datasets_)
        all.insert(all.end(), d.begin(), d.end());

    if (all.empty()) {
        binEdges_ = {0.0f, 1.0f};
        heights_.assign(std::max<size_t>(datasets_.size(), 1), {0.0f});
        return;
    }

    // Data range via minmax — sorting all samples is O(n log n) and only
    // needed when an IQR-based bin rule is in play.
    float dataMin, dataMax;
    if (cfg_.range && cfg_.range->valid()) {
        dataMin = cfg_.range->min;
        dataMax = cfg_.range->max;
    } else {
        auto [mn, mx] = std::ranges::minmax_element(all);
        dataMin = *mn;
        dataMax = *mx;
    }
    if (dataMax <= dataMin) dataMax = dataMin + 1.0f;

    // Determine bin edges (shared across datasets — required for
    // barstacked stacking, matching matplotlib).
    if (cfg_.bins == HistBinMethod::Edges && cfg_.binEdges.size() >= 2) {
        binEdges_ = cfg_.binEdges;
    } else {
        // Bin count from the largest dataset (matplotlib uses per-dataset
        // counts for "auto"; shared edges use the max count).
        size_t maxN = 0;
        for (const auto& d : datasets_) maxN = std::max(maxN, d.size());
        const bool needIqr = cfg_.bins == HistBinMethod::FD ||
                             cfg_.bins == HistBinMethod::Auto;
        std::vector<float> sorted;
        if (needIqr) {
            // Order statistics on the device (`stats` offload switch):
            // the bitonic sort (op 60) mailboxes the sorted buffer back
            // one frame later, so the nth_element path covers the first
            // frame and identical data serves the cached device result.
            if (r && render::OffloadConfig::allowGpu(
                         render::OffloadConfig::global().stats)) {
                if (auto g = r->gpu().sortFloats(all);
                    g && g->size() == all.size())
                    sorted = std::move(*g);
            }
            if (sorted.size() != all.size()) {
                sorted = all;  // for IQR use merged samples
                // fdBins reads only the Q1/Q3 order statistics — two
                // nth_element passes (O(n) expected) beat a full sort.
                size_t m = sorted.size();
                if (m >= 2) {
                    auto q1 = sorted.begin() + ptrdiff_t(m / 4);
                    auto q3 = sorted.begin() + ptrdiff_t((3 * m) / 4);
                    std::nth_element(sorted.begin(), q1, sorted.end());
                    std::nth_element(q1 + 1, q3, sorted.end());
                }
            }
        }
        int nBins;
        switch (cfg_.bins) {
            case HistBinMethod::Sturges: nBins = sturgesBins(maxN); break;
            case HistBinMethod::FD:      nBins = fdBins(sorted, dataMin, dataMax); break;
            case HistBinMethod::Rice:    nBins = riceBins(maxN); break;
            case HistBinMethod::Square:  nBins = squareBins(maxN); break;
            case HistBinMethod::Fixed:   nBins = cfg_.binCount; break;
            case HistBinMethod::Auto:
            default:
                nBins = std::max(sturgesBins(maxN),
                                 fdBins(sorted, dataMin, dataMax));
                break;
        }
        nBins = std::max(1, nBins);
        float binWidth = (dataMax - dataMin) / nBins;
        binEdges_.resize(nBins + 1);
        for (int i = 0; i <= nBins; ++i)
            binEdges_[i] = dataMin + i * binWidth;
    }

    // Count samples per dataset in the shared bins. Evenly spaced edges
    // (the common case) allow a direct O(1) index instead of a binary
    // search per sample.
    size_t nBins = binEdges_.size() - 1;
    const float e0 = binEdges_.front(), e1 = binEdges_.back();
    bool uniform = nBins >= 1 && e1 > e0;
    if (uniform && nBins > 1) {
        float w0 = binEdges_[1] - binEdges_[0];
        for (size_t i = 1; i < nBins && uniform; ++i)
            uniform = std::abs(binEdges_[i + 1] - binEdges_[i] - w0) <=
                      w0 * 1e-4f;
    }
    const float invW = uniform ? float(nBins) / (e1 - e0) : 0.0f;
    heights_.assign(datasets_.size(), std::vector<float>(nBins, 0.0f));
    for (size_t d = 0; d < datasets_.size(); ++d) {
        const auto& data = datasets_[d];
        // Uniform bins + huge sample count: count in parallel — each
        // worker accumulates a private bin vector, merged afterwards.
        // Float partials are exact: increments of 1 stay integral well
        // past any realistic chunk size.
        constexpr size_t kPar = 1'000'000;
        unsigned nt = std::min<unsigned>(std::thread::hardware_concurrency(),
                                         8u);
        bool done = false;
        // GPU binning is opt-in: uploading the samples to a host-visible
        // buffer costs more than the 8-thread CPU count on discrete GPUs
        // (measured: 118 ms GPU vs ~50 ms CPU at 10M). Unified-memory
        // setups — and any integrator who wants the CPU free — can turn
        // it on with VOLCANO_GPU_OFFLOAD=binning=gpu (or the legacy
        // VOLCANO_GPU_HIST=1).
        const bool gpuHistOn = render::OffloadConfig::allowGpu(
            render::OffloadConfig::global().binning);
        if (gpuHistOn && uniform && r && data.size() >= kPar) {
            if (auto counts = r->gpu().histBin(data, nBins, e0, invW);
                counts && !counts->empty()) {
                for (size_t i = 0; i < nBins; ++i)
                    heights_[d][i] += float((*counts)[i]);
                done = true;
            }
        }
        if (!done && uniform && data.size() >= kPar && nt > 1) {
            std::vector<std::vector<float>> parts(
                nt, std::vector<float>(nBins, 0.0f));
            std::vector<std::thread> workers;
            workers.reserve(nt);
            for (unsigned t = 0; t < nt; ++t) {
                size_t lo = data.size() * t / nt;
                size_t hi = data.size() * (t + 1) / nt;
                workers.emplace_back([&, lo, hi, t] {
                    auto& hp = parts[t];
                    for (size_t i = lo; i < hi; ++i) {
                        float s = data[i];
                        if (s < e0 || s > e1) continue;
                        size_t idx = static_cast<size_t>((s - e0) * invW);
                        if (idx >= nBins) idx = nBins - 1;
                        hp[idx] += 1.0f;
                    }
                });
            }
            for (auto& w : workers) w.join();
            for (auto& p : parts)
                for (size_t i = 0; i < nBins; ++i)
                    heights_[d][i] += p[i];
        } else {
            for (float s : data) {
                if (s < e0 || s > e1) continue;
                size_t idx;
                if (uniform) {
                    idx = static_cast<size_t>((s - e0) * invW);
                    if (idx >= nBins) idx = nBins - 1;  // right edge
                } else {
                    auto it = std::upper_bound(binEdges_.begin(),
                                               binEdges_.end(), s);
                    idx = static_cast<size_t>(it - binEdges_.begin()) - 1;
                    if (idx >= nBins) idx = nBins - 1;
                }
                heights_[d][idx] += 1.0f;
            }
        }

        // Apply normalization (per dataset, like matplotlib).
        float n = static_cast<float>(datasets_[d].size());
        if (n <= 0) n = 1.0f;
        auto& h = heights_[d];
        switch (cfg_.norm) {
            case HistNorm::Density:
                for (size_t i = 0; i < nBins; ++i) {
                    float w = binEdges_[i + 1] - binEdges_[i];
                    if (w > 0) h[i] /= (n * w);
                }
                break;
            case HistNorm::Probability:
                for (auto& v : h) v /= n;
                break;
            case HistNorm::Cumulative: {
                float cum = 0;
                for (auto& v : h) { cum += v; v = cum; }
                break;
            }
            case HistNorm::Count:
            default:
                break;
        }
    }
    if (heights_.empty()) heights_.push_back(std::vector<float>(nBins, 0.0f));
}

} // namespace volcano::plot

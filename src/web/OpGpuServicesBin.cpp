// src/web/OpGpuServicesBin.cpp — GpuServices GPU binning / reduction readback ops
#include "OpGpuServices.hpp"
#include <cmath>
#include <cstring>
#include <limits>
#include "OpFactory.hpp"
#include <volcano/render/primitives/SpineRenderer.hpp>
#include <volcano/render/primitives/PointRenderer.hpp>
#include <volcano/render/primitives/LineRenderer.hpp>
#include <volcano/render/primitives/LineSegmentRenderer.hpp>
#include <volcano/render/primitives/FillRenderer.hpp>
#include <volcano/render/primitives/BarRenderer.hpp>
#include <volcano/render/primitives/PieRenderer.hpp>
#include <volcano/render/primitives/HeatmapRenderer.hpp>
#include <volcano/render/primitives/SurfaceRenderer.hpp>
#include <volcano/render/primitives/InstancedPathRenderer.hpp>
#include <volcano/render/primitives/GpuLineRenderer.hpp>
#include <volcano/render/primitives/ReduceRenderer.hpp>
#include <volcano/render/primitives/EvalRenderer.hpp>
#include <volcano/render/primitives/KdeEvalRenderer.hpp>

#include "OpCmd.hpp"
#include "OpPayloads.hpp"
#include <volcano/render/Grid3DRenderer.hpp>
#include "OpGpuServicesInternal.hpp"

namespace volcano::web {

// ── GPU binning / reduction readback ────────────────────────────

OpGpuServices::BinState OpGpuServices::binState(uint32_t kind,
                                                uint64_t fp,
                                                uint32_t count) {
    for (auto& q : binReqs_) {
        if (q.kind != kind || q.fp != fp) continue;
        BinState st{};
        st.slot = q.slot;
        if (!q.cached.empty()) {
            st.cached = &q.cached;
        } else if (mailboxReady(q.slot)) {
            auto bytes = mailboxTake(q.slot);
            q.cached.assign(bytes.size() / 4, 0u);
            std::memcpy(q.cached.data(), bytes.data(),
                        q.cached.size() * 4);
            if (q.cached.size() != count) q.cached.clear();
            if (!q.cached.empty()) st.cached = &q.cached;
        }
        return st;
    }
    BinReq req{kind, fp, allocMailbox(), count, {}};
    binReqs_.push_back(std::move(req));
    if (binReqs_.size() > 24) binReqs_.erase(binReqs_.begin());
    return BinState{nullptr, binReqs_.back().slot, true};
}

std::optional<std::vector<uint32_t>>
OpGpuServices::histBin(std::span<const float> data, uint32_t nBins,
                       float e0, float invW) {
    if (data.empty() || !nBins) return std::nullopt;
    const uint64_t fp = fpFloats(data);
    auto st = binState(0, fp, nBins);
    if (st.cached) return *st.cached;
    if (!st.isNew) return std::nullopt;   // readback still in flight
    uint32_t in = createBufferRaw(data.size_bytes() + 16, 1 | 2);
    writeBufferRaw(in, 0, data.data(), data.size_bytes());
    uint32_t bins = createBufferRaw(size_t(nBins) * 4 + 16, 2 | 16);
    stream_.emit(Op::HistBins,
                 PHistBins{in, uint32_t(data.size()), bins, e0, invW,
                           nBins, st.slot});
    return std::nullopt;
}

std::optional<std::vector<uint32_t>>
OpGpuServices::histBin2D(std::span<const float> x, std::span<const float> y,
                         uint32_t nBinsX, uint32_t nBinsY,
                         float x0, float invWX, float y0, float invWY) {
    const size_t n = std::min(x.size(), y.size());
    if (!n || !nBinsX || !nBinsY) return std::nullopt;
    const uint32_t count = nBinsX * nBinsY;
    const uint64_t fp = fpFloats(x.first(n), y.first(n));
    auto st = binState(1, fp, count);
    if (st.cached) return *st.cached;
    if (!st.isNew) return std::nullopt;
    // Interleave the samples: the shader reads vec2f pairs.
    std::vector<float> xy(n * 2);
    for (size_t i = 0; i < n; ++i) {
        xy[i * 2] = x[i];
        xy[i * 2 + 1] = y[i];
    }
    uint32_t in = createBufferRaw(xy.size() * 4 + 16, 1 | 2);
    writeBufferRaw(in, 0, xy.data(), xy.size() * 4);
    uint32_t bins = createBufferRaw(size_t(count) * 4 + 16, 2 | 16);
    stream_.emit(Op::HistBins2D,
                 PHistBins2D{in, uint32_t(n), bins, x0, invWX, y0, invWY,
                             nBinsX, nBinsY, st.slot});
    return std::nullopt;
}

std::optional<std::vector<float>>
OpGpuServices::fftSegments(std::span<const float> signal,
                           std::span<const float> win,
                           uint32_t n, uint32_t step, uint32_t numSegs,
                           plot::mlab::Detrend detrend) {
    // The interpreter picks the workgroup kernel for n <= 1024
    // (2 × n f32 + 2 × 256 f32 detrend = 10 KB, under the
    // spec-guaranteed 16 KB workgroup limit) and the global-memory
    // multi-pass kernel above that; 64K points is the sanity bound.
    if (signal.empty() || win.size() < n || n < 2 || n > 65536 ||
        !numSegs) return std::nullopt;
    const size_t outCount = size_t(numSegs) * n * 2;
    // The detrend mode changes the result for the same samples, so it
    // has to be part of the request fingerprint.
    const uint64_t fp = fpFloats(signal.first(std::min<size_t>(
        signal.size(), size_t(numSegs) * step + n))) ^
        (uint64_t(detrend) * 0x9E3779B97F4A7C15ull);
    auto st = binState(3, fp, uint32_t(outCount));
    if (st.cached) {
        std::vector<float> out(st.cached->size());
        std::memcpy(out.data(), st.cached->data(), out.size() * 4);
        return out;
    }
    if (!st.isNew) return std::nullopt;   // readback in flight

    uint32_t sig = createBufferRaw(signal.size_bytes() + 16, 1 | 2);
    writeBufferRaw(sig, 0, signal.data(), signal.size_bytes());
    uint32_t winBuf = createBufferRaw(win.size() * 4 + 16, 1 | 2);
    writeBufferRaw(winBuf, 0, win.data(), win.size() * 4);
    uint32_t out = createBufferRaw(outCount * 4 + 16, 2 | 16);
    stream_.emit(Op::FftSegments,
                 PFftSegments{sig, winBuf, out, n, step, numSegs,
                              uint32_t(signal.size()), st.slot,
                              uint32_t(detrend)});
    return std::nullopt;
}

std::optional<std::vector<float>>
OpGpuServices::xcorr(std::span<const float> x, std::span<const float> y,
                     uint32_t maxLag, float invNorm, bool normed) {
    const uint32_t n = uint32_t(std::min(x.size(), y.size()));
    if (!n || !maxLag) return std::nullopt;
    const uint32_t count = maxLag * 2 + 1;
    // Params belong in the fingerprint too — a change of maxLag or
    // normed must invalidate a cached result.
    uint32_t normBits;
    std::memcpy(&normBits, &invNorm, 4);
    const uint64_t fp = fpFloats(x, y) ^
        (uint64_t(maxLag) << 32) ^ (normed ? 0x9e3779b9ull : 0) ^
        uint64_t(normBits);
    auto st = binState(4, fp, count);
    if (st.cached) {
        std::vector<float> out(st.cached->size());
        std::memcpy(out.data(), st.cached->data(), out.size() * 4);
        return out;
    }
    if (!st.isNew) return std::nullopt;
    uint32_t xb = createBufferRaw(x.size_bytes() + 16, 1 | 2);
    writeBufferRaw(xb, 0, x.data(), x.size_bytes());
    uint32_t yb = xb;
    if (y.data() != x.data()) {
        yb = createBufferRaw(y.size_bytes() + 16, 1 | 2);
        writeBufferRaw(yb, 0, y.data(), y.size_bytes());
    }
    uint32_t out = createBufferRaw(size_t(count) * 4 + 16, 2 | 16);
    stream_.emit(Op::XCorr,
                 PXCorr{xb, yb, out, n, maxLag, normed ? 1u : 0u,
                        invNorm, st.slot});
    return std::nullopt;
}

std::optional<std::vector<float>>
OpGpuServices::sortFloats(std::span<const float> data) {
    const uint32_t n = uint32_t(data.size());
    if (n < 2) return std::nullopt;
    // Pad to a power of two with +inf so the bitonic network is regular.
    uint32_t nPad = 1;
    while (nPad < n) nPad <<= 1;
    const uint64_t fp = fpFloats(data);
    auto st = binState(5, fp, n);
    if (st.cached) {
        std::vector<float> out(st.cached->size());
        std::memcpy(out.data(), st.cached->data(), out.size() * 4);
        return out;
    }
    if (!st.isNew) return std::nullopt;
    std::vector<float> padded(nPad, std::numeric_limits<float>::infinity());
    std::memcpy(padded.data(), data.data(), n * 4);
    uint32_t buf = createBufferRaw(size_t(nPad) * 4 + 16, 1 | 2 | 16);
    writeBufferRaw(buf, 0, padded.data(), size_t(nPad) * 4);
    stream_.emit(Op::SortFloats, PSortFloats{buf, n, nPad, st.slot});
    return std::nullopt;
}

std::optional<std::vector<uint32_t>>
OpGpuServices::hexBins(std::span<const float> x, std::span<const float> y,
                       uint32_t nx, uint32_t ny, float xMin, float yMin,
                       float sx, float sy) {
    const size_t n = std::min(x.size(), y.size());
    if (!n || !nx || !ny || sx == 0.0f || sy == 0.0f) return std::nullopt;
    const uint32_t count = (nx + 1) * (ny + 1) + nx * ny;
    const uint64_t fp = fpFloats(x.first(n), y.first(n));
    auto st = binState(2, fp, count);
    if (st.cached) return *st.cached;
    if (!st.isNew) return std::nullopt;
    std::vector<float> xy(n * 2);
    for (size_t i = 0; i < n; ++i) {
        xy[i * 2] = x[i];
        xy[i * 2 + 1] = y[i];
    }
    uint32_t in = createBufferRaw(xy.size() * 4 + 16, 1 | 2);
    writeBufferRaw(in, 0, xy.data(), xy.size() * 4);
    uint32_t out = createBufferRaw(size_t(count) * 4 + 16, 2 | 16);
    stream_.emit(Op::HexBins,
                 PHexBins{in, uint32_t(n), out, xMin, yMin, sx, sy,
                          nx, ny, st.slot});
    return std::nullopt;
}

std::optional<std::vector<float>>
OpGpuServices::kde1d(std::span<const float> data, float lo, float step,
                     float bw, uint32_t ne) {
    if (data.empty() || !ne) return std::nullopt;
    const float fp = data.front() + data[data.size() / 2] + data.back();
    for (auto& q : kdeReqs_) {
        if (q.n != data.size() || q.lo != lo || q.step != step ||
            q.bw != bw || q.ne != ne || q.fp != fp) continue;
        if (!q.cached.empty()) return q.cached;
        if (mailboxReady(q.slot)) {
            auto bytes = mailboxTake(q.slot);
            q.cached.resize(bytes.size() / 4);
            std::memcpy(q.cached.data(), bytes.data(),
                        q.cached.size() * 4);
            return q.cached;
        }
        return std::nullopt;  // readback in flight
    }
    Kde1dReq req{data.size(), lo, step, bw, ne, fp, allocMailbox(), {}};
    uint32_t in = createBufferRaw(data.size_bytes() + 16, 1 | 2);
    writeBufferRaw(in, 0, data.data(), data.size_bytes());
    uint32_t out = createBufferRaw(size_t(ne) * 4 + 16, 2 | 16);
    PViolinKde p{in, uint32_t(data.size()), out, ne, lo, step, bw,
                 req.slot};
    stream_.emit(Op::ViolinKde, p);
    kdeReqs_.push_back(std::move(req));
    if (kdeReqs_.size() > 16) kdeReqs_.erase(kdeReqs_.begin());
    return std::nullopt;
}

} // namespace volcano::web

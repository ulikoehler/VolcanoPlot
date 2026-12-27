// src/compute/Ops.cpp — data-parallel column transforms.
//
// Device ops dispatch GLSL kernels over caller-owned buffers. Span ops
// stage through host-visible buffers (bounded VRAM) and fall back to
// the cpu:: references per the context's Backend policy.
#include <volcano/compute/Ops.hpp>

#include "Kernels.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

namespace volcano::compute {

namespace {

constexpr uint32_t kThreads = 256;

inline uint32_t groups1D(uint64_t n) {
    return uint32_t((n + kThreads - 1) / kThreads);
}

/// GPU reduce fan-out: ~8 elements per thread per workgroup, capped so
/// the single-workgroup final pass stays trivial.
inline uint32_t reduceGroups(uint32_t n) {
    uint64_t g = (uint64_t(n) + kThreads * 8 - 1) / (kThreads * 8);
    return uint32_t(std::clamp<uint64_t>(g, 1, 1024));
}

inline bool wantGpu(Context& ctx) {
    return gpuReady(ctx) && ctx.backend() != Backend::Cpu;
}

/// Run `gpu`; on failure fall back to `cpu` unless policy is Gpu.
template <typename G, typename C>
bool withFallback(Context& ctx, G&& gpu, C&& cpu) {
    if (!wantGpu(ctx)) { cpu(); return true; }
    if (gpu()) return true;
    if (ctx.backend() == Backend::Gpu) return false;
    cpu();
    return true;
}

inline std::span<std::byte> bytesOf(std::span<const float> s) {
    return {reinterpret_cast<std::byte*>(const_cast<float*>(s.data())),
            s.size_bytes()};
}
inline std::span<std::byte> bytesOf(std::span<float> s) {
    return {reinterpret_cast<std::byte*>(s.data()), s.size_bytes()};
}
inline std::span<std::byte> bytesOf(std::span<const double> s) {
    return {reinterpret_cast<std::byte*>(const_cast<double*>(s.data())),
            s.size_bytes()};
}
inline std::span<std::byte> bytesOf(std::span<double> s) {
    return {reinterpret_cast<std::byte*>(s.data()), s.size_bytes()};
}
inline std::span<std::byte> bytesOf(std::span<const uint32_t> s) {
    return {reinterpret_cast<std::byte*>(const_cast<uint32_t*>(s.data())),
            s.size_bytes()};
}
inline std::span<std::byte> bytesOf(std::span<uint32_t> s) {
    return {reinterpret_cast<std::byte*>(s.data()), s.size_bytes()};
}
inline std::span<std::byte> bytesOf(std::span<const int32_t> s) {
    return {reinterpret_cast<std::byte*>(const_cast<int32_t*>(s.data())),
            s.size_bytes()};
}
inline std::span<std::byte> bytesOf(std::span<int32_t> s) {
    return {reinterpret_cast<std::byte*>(s.data()), s.size_bytes()};
}

// ── GPU-side helpers (device buffers) ──────────────────────────────

bool devMedian5F32(Context& ctx, core::Buffer& src, core::Buffer& dst,
                   uint32_t n) {
    const Kernel* k = ctx.kernel("median5f32", kernels::median5F32, 2, 4);
    if (!k) return false;
    uint32_t pc = n;
    return ctx.dispatch(*k, {src.handle(), dst.handle()}, &pc, 4,
                        groups1D(n));
}

bool devRangeF32(Context& ctx, core::Buffer& src, core::Buffer& dst,
                 uint32_t n, float lo, float hi, RangeMode mode) {
    const Kernel* k = ctx.kernel("rangef32", kernels::rangeF32, 2, 16);
    if (!k) return false;
    struct { float lo, hi; uint32_t mode, n; } pc{lo, hi,
        static_cast<uint32_t>(mode), n};
    return ctx.dispatch(*k, {src.handle(), dst.handle()}, &pc, 16,
                        groups1D(n));
}

// Part layouts must match the GLSL structs (std430).
struct PartF32 { uint32_t count; float sum, mn, mx; };
struct PartF64 { uint32_t count; uint32_t pad; double sum, mn, mx; };
static_assert(sizeof(PartF32) == 16);
static_assert(sizeof(PartF64) == 32);

template <typename Part>
bool devReduce(Context& ctx, const core::Buffer& src, uint32_t n,
               const char* keyBlocks, const char* keyFinal,
               const char* glslBlocks, const char* glslFinal,
               uint32_t nb, uint32_t pcBytes, ReduceResult& out) {
    const Kernel* kb = ctx.kernel(keyBlocks, glslBlocks, nb, pcBytes);
    const Kernel* kf = ctx.kernel(keyFinal, glslFinal, nb, pcBytes);
    if (!kb || !kf) return false;
    const uint32_t nw = reduceGroups(n);
    core::Buffer parts = makeBuffer(ctx, vk::DeviceSize(nw) * sizeof(Part));
    core::Buffer res = makeBuffer(ctx, sizeof(Part));
    struct { uint32_t n, p0, p1, p2; } pcb{n, 0, 0, 0};
    if (!ctx.dispatch(*kb, {src.handle(), parts.handle()}, &pcb, 16, nw))
        return false;
    struct { uint32_t np, p0, p1, p2; } pcf{nw, 0, 0, 0};
    if (!ctx.dispatch(*kf, {parts.handle(), res.handle()}, &pcf, 16, 1))
        return false;
    std::vector<std::byte> raw(sizeof(Part));
    if (!download(ctx, res, raw)) return false;
    const Part* p = reinterpret_cast<const Part*>(raw.data());
    out.count = p->count;
    out.sum = double(p->sum);
    out.min = p->count ? double(p->mn)
                       : std::numeric_limits<double>::infinity();
    out.max = p->count ? double(p->mx)
                       : -std::numeric_limits<double>::infinity();
    return true;
}

bool devScanU32(Context& ctx, core::Buffer& src, core::Buffer& dst,
                uint32_t n) {
    const uint32_t nb = groups1D(n);
    const Kernel* k1 = ctx.kernel("scanu32b", kernels::scanBlocksU32, 3, 16);
    const Kernel* k2 = ctx.kernel("scanu32o", kernels::scanOffsetsU32, 3, 16);
    const Kernel* k3 = ctx.kernel("scanu32a", kernels::scanApplyU32, 2, 16);
    if (!k1 || !k2 || !k3) return false;
    core::Buffer sums = makeBuffer(ctx, vk::DeviceSize(nb) * 4);
    core::Buffer offs = makeBuffer(ctx, vk::DeviceSize(nb) * 4);
    core::Buffer tot = makeBuffer(ctx, 16);
    struct { uint32_t n, p0, p1, p2; } pc{n, 0, 0, 0};
    if (!ctx.dispatch(*k1, {src.handle(), dst.handle(), sums.handle()},
                      &pc, 16, nb)) return false;
    struct { uint32_t nb2, p0, p1, p2; } pc2{nb, 0, 0, 0};
    if (!ctx.dispatch(*k2, {sums.handle(), offs.handle(), tot.handle()},
                      &pc2, 16, 1)) return false;
    return ctx.dispatch(*k3, {dst.handle(), offs.handle()}, &pc, 16, nb);
}

bool devScanF64(Context& ctx, core::Buffer& src, core::Buffer& dst,
                uint32_t n) {
    const uint32_t nb = groups1D(n);
    const Kernel* k1 = ctx.kernel("scanf64b", kernels::scanBlocksF64, 3, 16);
    const Kernel* k2 = ctx.kernel("scanf64o", kernels::scanOffsetsF64, 3, 16);
    const Kernel* k3 = ctx.kernel("scanf64a", kernels::scanApplyF64, 2, 16);
    if (!k1 || !k2 || !k3) return false;
    core::Buffer sums = makeBuffer(ctx, vk::DeviceSize(nb) * 8);
    core::Buffer offs = makeBuffer(ctx, vk::DeviceSize(nb) * 8);
    core::Buffer tot = makeBuffer(ctx, 16);
    struct { uint32_t n, p0, p1, p2; } pc{n, 0, 0, 0};
    if (!ctx.dispatch(*k1, {src.handle(), dst.handle(), sums.handle()},
                      &pc, 16, nb)) return false;
    struct { uint32_t nb2, p0, p1, p2; } pc2{nb, 0, 0, 0};
    if (!ctx.dispatch(*k2, {sums.handle(), offs.handle(), tot.handle()},
                      &pc2, 16, 1)) return false;
    return ctx.dispatch(*k3, {dst.handle(), offs.handle()}, &pc, 16, nb);
}

bool devCompactOffsets(Context& ctx, core::Buffer& mask, uint32_t n,
                       core::Buffer& offsetsOut,
                       core::Buffer* totalsOut = nullptr) {
    const uint32_t nb = groups1D(n);
    const Kernel* k1 = ctx.kernel("scanmask", kernels::scanBlocksMaskU32, 3, 16);
    const Kernel* k2 = ctx.kernel("scanu32o", kernels::scanOffsetsU32, 3, 16);
    const Kernel* k3 = ctx.kernel("compactoff", kernels::compactOffsets, 5, 16);
    if (!k1 || !k2 || !k3) return false;
    if (offsetsOut.handle() == VK_NULL_HANDLE)
        offsetsOut = makeBuffer(ctx, vk::DeviceSize(n + 1) * 4);
    core::Buffer scanned = makeBuffer(ctx, vk::DeviceSize(n) * 4);
    core::Buffer sums = makeBuffer(ctx, vk::DeviceSize(nb) * 4);
    core::Buffer bexcl = makeBuffer(ctx, vk::DeviceSize(nb) * 4);
    core::Buffer totLocal;
    core::Buffer* tot = totalsOut;
    if (!tot || tot->handle() == VK_NULL_HANDLE) {
        totLocal = makeBuffer(ctx, 16);
        tot = &totLocal;
    }
    struct { uint32_t n, p0, p1, p2; } pc{n, 0, 0, 0};
    if (!ctx.dispatch(*k1, {mask.handle(), scanned.handle(),
                            sums.handle()}, &pc, 16, nb)) return false;
    struct { uint32_t nb2, p0, p1, p2; } pc2{nb, 0, 0, 0};
    if (!ctx.dispatch(*k2, {sums.handle(), bexcl.handle(), tot->handle()},
                      &pc2, 16, 1)) return false;
    return ctx.dispatch(*k3, {mask.handle(), scanned.handle(),
                              bexcl.handle(), tot->handle(),
                              offsetsOut.handle()}, &pc, 16,
                        groups1D(n + 1));
}

template <typename T>
bool devCompactApply(Context& ctx, const core::Buffer& src,
                     core::Buffer& dst, const core::Buffer& mask,
                     const core::Buffer& offsets, uint32_t n,
                     const char* key, const char* glsl) {
    const Kernel* k = ctx.kernel(key, glsl, 4, 16);
    if (!k) return false;
    struct { uint32_t n, p0, p1, p2; } pc{n, 0, 0, 0};
    return ctx.dispatch(*k, {mask.handle(), offsets.handle(),
                             src.handle(), dst.handle()},
                        &pc, 16, groups1D(n));
}

bool devSearchK(Context& ctx, const core::Buffer& xs, uint32_t n,
                const core::Buffer& qs, uint32_t m, uint32_t side,
                core::Buffer& outI32, const char* key,
                const char* glsl) {
    const Kernel* k = ctx.kernel(key, glsl, 3, 16);
    if (!k) return false;
    struct { uint32_t n, m, sd, pad; } pc{n, m, side, 0};
    return ctx.dispatch(*k, {xs.handle(), qs.handle(), outI32.handle()},
                        &pc, 16, groups1D(m));
}

bool devSearchSortedF64(Context& ctx, const core::Buffer& xs, uint32_t n,
                        const core::Buffer& qs, uint32_t m,
                        uint32_t side, core::Buffer& outI32) {
    return devSearchK(ctx, xs, n, qs, m, side, outI32, "searchf64",
                      kernels::searchSortedF64);
}

bool devNearestF64(Context& ctx, const core::Buffer& xs, uint32_t n,
                   const core::Buffer& qs, uint32_t m,
                   core::Buffer& outI32) {
    return devSearchK(ctx, xs, n, qs, m, 0, outI32, "nearestf64",
                      kernels::nearestF64);
}

// ── span-path staging helpers ──────────────────────────────────────

template <typename T>
core::Buffer stageIn(Context& ctx, std::span<const T> in) {
    core::Buffer b = makeBuffer(ctx, in.size_bytes(),
                                /*hostVisible=*/true);
    upload(ctx, b, bytesOf(in));
    return b;
}

template <typename T>
core::Buffer stageOut(Context& ctx, size_t n) {
    return makeBuffer(ctx, vk::DeviceSize(n) * sizeof(T),
                      /*hostVisible=*/true, /*hostCached=*/true);
}

template <typename T>
bool pullOut(Context& ctx, core::Buffer& b, std::span<T> out) {
    return download(ctx, b, bytesOf(out));
}

} // namespace

// ── Device-resident ops ────────────────────────────────────────────

bool median5F32(Context& ctx, core::Buffer& src, core::Buffer& dst,
                uint32_t n) {
    if (n == 0) return true;
    return devMedian5F32(ctx, src, dst, n);
}

bool rangeOpF32(Context& ctx, core::Buffer& src, core::Buffer& dst,
                uint32_t n, float lo, float hi, RangeMode mode) {
    if (n == 0) return true;
    return devRangeF32(ctx, src, dst, n, lo, hi, mode);
}

bool reduceF32(Context& ctx, const core::Buffer& src, uint32_t n,
               ReduceResult& out) {
    if (n == 0) {
        out = {};
        out.min = std::numeric_limits<double>::infinity();
        out.max = -std::numeric_limits<double>::infinity();
        return true;
    }
    return devReduce<PartF32>(ctx, src, n, "redf32b", "redf32f",
        kernels::reduceBlocksF32, kernels::reduceFinalF32, 2, 16, out);
}

bool reduceF64(Context& ctx, const core::Buffer& src, uint32_t n,
               ReduceResult& out) {
    if (n == 0) {
        out = {};
        out.min = std::numeric_limits<double>::infinity();
        out.max = -std::numeric_limits<double>::infinity();
        return true;
    }
    return devReduce<PartF64>(ctx, src, n, "redf64b", "redf64f",
        kernels::reduceBlocksF64, kernels::reduceFinalF64, 2, 16, out);
}

bool scanU32(Context& ctx, core::Buffer& src, core::Buffer& dst,
             uint32_t n) {
    if (n == 0) return true;
    return devScanU32(ctx, src, dst, n);
}

bool scanF64(Context& ctx, core::Buffer& src, core::Buffer& dst,
             uint32_t n) {
    if (n == 0) return true;
    return devScanF64(ctx, src, dst, n);
}

bool compactOffsets(Context& ctx, core::Buffer& mask, uint32_t n,
                    core::Buffer& offsetsOut) {
    if (n == 0) return true;
    if (!ctx.valid()) return false;
    return devCompactOffsets(ctx, mask, n, offsetsOut);
}

bool compactApplyF32(Context& ctx, const core::Buffer& src,
                     core::Buffer& dst, const core::Buffer& mask,
                     const core::Buffer& offsets, uint32_t n) {
    if (n == 0) return true;
    return devCompactApply<float>(ctx, src, dst, mask, offsets, n,
        "cappf32", kernels::compactApplyF32);
}

bool compactApplyF64(Context& ctx, const core::Buffer& src,
                     core::Buffer& dst, const core::Buffer& mask,
                     const core::Buffer& offsets, uint32_t n) {
    if (n == 0) return true;
    return devCompactApply<double>(ctx, src, dst, mask, offsets, n,
        "cappf64", kernels::compactApplyF64);
}

bool searchSortedF64(Context& ctx, const core::Buffer& xs, uint32_t n,
                     const core::Buffer& qs, uint32_t m,
                     uint32_t side, core::Buffer& outI32) {
    if (m == 0) return true;
    return devSearchSortedF64(ctx, xs, n, qs, m, side, outI32);
}

bool nearestF64(Context& ctx, const core::Buffer& xs, uint32_t n,
                const core::Buffer& qs, uint32_t m,
                core::Buffer& outI32) {
    if (m == 0) return true;
    return devNearestF64(ctx, xs, n, qs, m, outI32);
}

// ── Span convenience ops ───────────────────────────────────────────

bool median5(Context& ctx, std::span<const float> in,
             std::span<float> out) {
    if (in.size() != out.size() || in.size() > UINT32_MAX) return false;
    const uint32_t n = uint32_t(in.size());
    if (n == 0) return true;
    return withFallback(ctx,
        [&] {
            core::Buffer src = stageIn(ctx, in);
            core::Buffer dst = stageOut<float>(ctx, n);
            return devMedian5F32(ctx, src, dst, n) &&
                   pullOut(ctx, dst, out);
        },
        [&] { cpu::median5(in, out); });
}

bool rangeOp(Context& ctx, std::span<const float> in,
             std::span<float> out, float lo, float hi, RangeMode mode) {
    if (in.size() != out.size() || in.size() > UINT32_MAX) return false;
    const uint32_t n = uint32_t(in.size());
    if (n == 0) return true;
    return withFallback(ctx,
        [&] {
            core::Buffer src = stageIn(ctx, in);
            core::Buffer dst = stageOut<float>(ctx, n);
            return devRangeF32(ctx, src, dst, n, lo, hi, mode) &&
                   pullOut(ctx, dst, out);
        },
        [&] { cpu::rangeOp(in, out, lo, hi, mode); });
}

bool reduce(Context& ctx, std::span<const float> in, ReduceResult& out) {
    if (in.size() > UINT32_MAX) return false;
    const uint32_t n = uint32_t(in.size());
    return withFallback(ctx,
        [&] {
            core::Buffer src = stageIn(ctx, in);
            return reduceF32(ctx, src, n, out);
        },
        [&] { out = cpu::reduce(in); });
}

bool reduce(Context& ctx, std::span<const double> in, ReduceResult& out) {
    if (in.size() > UINT32_MAX) return false;
    const uint32_t n = uint32_t(in.size());
    return withFallback(ctx,
        [&] {
            core::Buffer src = stageIn(ctx, in);
            return reduceF64(ctx, src, n, out);
        },
        [&] { out = cpu::reduce(in); });
}

bool scanU32(Context& ctx, std::span<const uint32_t> in,
             std::span<uint32_t> out) {
    if (in.size() != out.size() || in.size() > UINT32_MAX) return false;
    const uint32_t n = uint32_t(in.size());
    if (n == 0) return true;
    return withFallback(ctx,
        [&] {
            core::Buffer src = stageIn(ctx, in);
            core::Buffer dst = stageOut<uint32_t>(ctx, n);
            return devScanU32(ctx, src, dst, n) &&
                   pullOut(ctx, dst, out);
        },
        [&] { cpu::scanU32(in, out); });
}

bool scanF64(Context& ctx, std::span<const double> in,
             std::span<double> out) {
    if (in.size() != out.size() || in.size() > UINT32_MAX) return false;
    const uint32_t n = uint32_t(in.size());
    if (n == 0) return true;
    return withFallback(ctx,
        [&] {
            core::Buffer src = stageIn(ctx, in);
            core::Buffer dst = stageOut<double>(ctx, n);
            return devScanF64(ctx, src, dst, n) &&
                   pullOut(ctx, dst, out);
        },
        [&] { cpu::scanF64(in, out); });
}

template <typename T>
bool compactColsImpl(
        Context& ctx, std::span<const uint32_t> mask,
        std::span<const std::span<const T>> colsIn,
        std::span<std::span<T>> colsOut, uint32_t& keptOut,
        bool (*apply)(Context&, const core::Buffer&, core::Buffer&,
                      const core::Buffer&, const core::Buffer&, uint32_t),
        void (*cpuApply)(std::span<const T>, std::span<T>,
                         std::span<const uint32_t>,
                         std::span<const uint32_t>)) {
    if (colsIn.size() != colsOut.size() || mask.size() > UINT32_MAX)
        return false;
    for (size_t c = 0; c < colsIn.size(); ++c)
        if (colsIn[c].size() != mask.size() ||
            colsOut[c].size() < mask.size()) return false;
    const uint32_t n = uint32_t(mask.size());
    if (n == 0) { keptOut = 0; return true; }
    return withFallback(ctx,
        [&] {
            core::Buffer m = stageIn(ctx, mask);
            core::Buffer offs;                    // device-local scratch
            core::Buffer tots = stageOut<uint32_t>(ctx, 4);
            if (!devCompactOffsets(ctx, m, n, offs, &tots)) return false;
            tots.invalidate();
            keptOut = static_cast<const uint32_t*>(tots.mappedData())[0];
            if (keptOut == 0) return true;
            for (size_t c = 0; c < colsIn.size(); ++c) {
                core::Buffer src = stageIn(ctx, colsIn[c]);
                core::Buffer dst = stageOut<T>(ctx, keptOut);
                if (!apply(ctx, src, dst, m, offs, n)) return false;
                if (!pullOut(ctx, dst, colsOut[c].first(keptOut)))
                    return false;
            }
            return true;
        },
        [&] {
            std::vector<uint32_t> offs(n + 1);
            keptOut = cpu::compactOffsets(mask, offs);
            for (size_t c = 0; c < colsIn.size(); ++c)
                cpuApply(colsIn[c], colsOut[c], mask, offs);
        });
}

bool compactF32(Context& ctx, std::span<const uint32_t> mask,
                std::span<const std::span<const float>> colsIn,
                std::span<std::span<float>> colsOut, uint32_t& keptOut) {
    return compactColsImpl<float>(ctx, mask, colsIn, colsOut, keptOut,
        [](Context& c, const core::Buffer& s, core::Buffer& d,
           const core::Buffer& m, const core::Buffer& o, uint32_t n) {
            return compactApplyF32(c, s, d, m, o, n);
        },
        [](std::span<const float> a, std::span<float> b,
           std::span<const uint32_t> msk, std::span<const uint32_t> offs) {
            cpu::compactApply(a, b, msk, offs);
        });
}

bool compactF64(Context& ctx, std::span<const uint32_t> mask,
                std::span<const std::span<const double>> colsIn,
                std::span<std::span<double>> colsOut, uint32_t& keptOut) {
    return compactColsImpl<double>(ctx, mask, colsIn, colsOut, keptOut,
        [](Context& c, const core::Buffer& s, core::Buffer& d,
           const core::Buffer& m, const core::Buffer& o, uint32_t n) {
            return compactApplyF64(c, s, d, m, o, n);
        },
        [](std::span<const double> a, std::span<double> b,
           std::span<const uint32_t> msk, std::span<const uint32_t> offs) {
            cpu::compactApply(a, b, msk, offs);
        });
}

namespace {

bool searchImpl(Context& ctx, std::span<const double> xs,
                std::span<const double> qs, uint32_t side,
                std::span<int32_t> outIdx, uint32_t devSide) {
    if (outIdx.size() < qs.size() || xs.size() > UINT32_MAX ||
        qs.size() > UINT32_MAX) return false;
    const uint32_t n = uint32_t(xs.size());
    const uint32_t m = uint32_t(qs.size());
    if (m == 0) return true;
    return withFallback(ctx,
        [&] {
            core::Buffer xsb = stageIn(ctx, xs);
            core::Buffer qsb = stageIn(ctx, qs);
            core::Buffer outb = stageOut<int32_t>(ctx, m);
            return devSearchSortedF64(ctx, xsb, n, qsb, m, devSide, outb) &&
                   pullOut(ctx, outb, outIdx.first(m));
        },
        [&] { cpu::searchSorted(xs, qs, side, outIdx.first(m)); });
}

} // namespace

bool searchSorted(Context& ctx, std::span<const double> xs,
                  std::span<const double> qs, uint32_t side,
                  std::span<int32_t> outIdx) {
    return searchImpl(ctx, xs, qs, side, outIdx, side == 0 ? 0u : 1u);
}

bool nearest(Context& ctx, std::span<const double> xs,
             std::span<const double> qs, std::span<int32_t> outIdx) {
    if (outIdx.size() < qs.size() || xs.size() > UINT32_MAX ||
        qs.size() > UINT32_MAX) return false;
    const uint32_t n = uint32_t(xs.size());
    const uint32_t m = uint32_t(qs.size());
    if (m == 0) return true;
    return withFallback(ctx,
        [&] {
            core::Buffer xsb = stageIn(ctx, xs);
            core::Buffer qsb = stageIn(ctx, qs);
            core::Buffer outb = stageOut<int32_t>(ctx, m);
            return devNearestF64(ctx, xsb, n, qsb, m, outb) &&
                   pullOut(ctx, outb, outIdx.first(m));
        },
        [&] { cpu::nearest(xs, qs, outIdx.first(m)); });
}

// ── radix sort + keep-last dedup ──────────────────────────────────

namespace {

/// Workgroup tile for the radix passes: 256 threads x 8 items = 2048
/// consecutive elements per workgroup (matches the GLSL tiling).
constexpr uint32_t kRadixItems = 8;
constexpr uint32_t kRadixChunk = 256 * kRadixItems;

uint32_t radixBlocks(uint32_t n) {
    return (n + kRadixChunk - 1) / kRadixChunk;
}

/// 8-pass LSD radix sort of uvec2 keys + u32 payloads, in place.
/// Stable within equal keys. Returns false on kernel/dispatch failure.
bool devRadixSortPairs(Context& ctx, core::Buffer& keys,
                       core::Buffer& vals, uint32_t n) {
    const uint32_t nb = radixBlocks(n);
    const Kernel* kh = ctx.kernel("rxh", kernels::radixHistU64, 2, 16);
    const Kernel* ks = ctx.kernel("rxs", kernels::radixScatterU64, 6, 16);
    if (!kh || !ks) return false;
    core::Buffer kB = makeBuffer(ctx, vk::DeviceSize(n) * 8);
    core::Buffer vB = makeBuffer(ctx, vk::DeviceSize(n) * 4);
    const vk::DeviceSize hbytes = vk::DeviceSize(nb) * 256 * 4;
    core::Buffer hist = makeBuffer(ctx, hbytes);
    core::Buffer offs = makeBuffer(ctx, hbytes);
    core::Buffer* sk = &keys;
    core::Buffer* sv = &vals;
    core::Buffer* dk = &kB;
    core::Buffer* dv = &vB;
    struct { uint32_t n, pass, p0, p1; } pc{n, 0, 0, 0};
    for (uint32_t pass = 0; pass < 8; ++pass) {
        pc.pass = pass;
        if (!ctx.dispatch(*kh, {sk->handle(), hist.handle()}, &pc, 16, nb))
            return false;
        // Flat inclusive scan of hist[nb][256] -> offs; scatter uses
        // offs - hist as the exclusive bucket base.
        if (!devScanU32(ctx, hist, offs, nb * 256u)) return false;
        if (!ctx.dispatch(*ks,
                {sk->handle(), sv->handle(), dk->handle(),
                 dv->handle(), offs.handle(), hist.handle()},
                &pc, 16, nb))
            return false;
        std::swap(sk, dk);
        std::swap(sv, dv);
    }
    // 8 passes land the result back in the caller's buffers.
    return true;
}

} // namespace

bool radixSortF64(Context& ctx, core::Buffer& keys, core::Buffer& payloads,
                  uint32_t n) {
    if (n == 0) return true;
    if (!gpuReady(ctx)) return false;
    const Kernel* kf = ctx.kernel("f2o", kernels::f64ToOrderU64, 2, 16);
    const Kernel* ko = ctx.kernel("o2f", kernels::orderU64ToF64, 2, 16);
    if (!kf || !ko) return false;
    core::Buffer ku = makeBuffer(ctx, vk::DeviceSize(n) * 8);
    struct { uint32_t n, p0, p1, p2; } pc{n, 0, 0, 0};
    if (!ctx.dispatch(*kf, {keys.handle(), ku.handle()}, &pc, 16,
                      groups1D(n)))
        return false;
    if (!devRadixSortPairs(ctx, ku, payloads, n)) return false;
    return ctx.dispatch(*ko, {ku.handle(), keys.handle()}, &pc, 16,
                        groups1D(n));
}

bool dedupKeepLastF64(Context& ctx, const core::Buffer& keys,
                      const core::Buffer& payloads, uint32_t n,
                      core::Buffer& keepMask) {
    if (n == 0) return true;
    if (!gpuReady(ctx)) return false;
    const Kernel* kf = ctx.kernel("drf", kernels::dedupRunFlags, 2, 16);
    const Kernel* kc = ctx.kernel("drc", kernels::dedupClear, 1, 16);
    const Kernel* ka = ctx.kernel("dra", kernels::dedupArgmax, 3, 16);
    const Kernel* kk = ctx.kernel("drk", kernels::dedupKeep, 4, 16);
    if (!kf || !kc || !ka || !kk) return false;
    if (keepMask.handle() == VK_NULL_HANDLE)
        keepMask = makeBuffer(ctx, vk::DeviceSize(n) * 4);
    core::Buffer flags = makeBuffer(ctx, vk::DeviceSize(n) * 4);
    core::Buffer runIds = makeBuffer(ctx, vk::DeviceSize(n) * 4);
    core::Buffer maxPay = makeBuffer(ctx, vk::DeviceSize(n) * 4);
    struct { uint32_t n, p0, p1, p2; } pc{n, 0, 0, 0};
    if (!ctx.dispatch(*kf, {keys.handle(), flags.handle()}, &pc, 16,
                      groups1D(n)))
        return false;
    // runIds = inclusive scan of flags; kernels index runIds-1.
    if (!devScanU32(ctx, flags, runIds, n)) return false;
    if (!ctx.dispatch(*kc, {maxPay.handle()}, &pc, 16, groups1D(n)))
        return false;
    if (!ctx.dispatch(*ka,
            {runIds.handle(), payloads.handle(), maxPay.handle()},
            &pc, 16, groups1D(n)))
        return false;
    return ctx.dispatch(*kk,
        {runIds.handle(), payloads.handle(), maxPay.handle(),
         keepMask.handle()},
        &pc, 16, groups1D(n));
}

// ── batched LM curve fit ──────────────────────────────────────────

uint32_t lmParamCount(uint32_t model) noexcept {
    switch (model) {
        case 0: case 7: return 2;
        case 3:        return 3;
        case 1: case 4: return 5;
        case 2: case 5: case 6: return 4;
        default:       return 0;
    }
}

namespace {

/// Shared dispatch for lmFit: all inputs already device-resident.
bool devLmFit(Context& ctx, const core::Buffer& bx,
               const core::Buffer& by, const core::Buffer& bw,
               const core::Buffer& bo, const core::Buffer& bm,
               const core::Buffer& bp0, const core::Buffer& blo,
               const core::Buffer& bhi, uint32_t nc, uint32_t np,
               uint32_t maxIter, core::Buffer& bpar,
               core::Buffer& bcost) {
    const Kernel* k = ctx.kernel(
        "lmfit",
        std::string("#version 450\n"
                    "#extension GL_ARB_gpu_shader_fp64 : require\n") +
            kernels::lmModel + kernels::lmFitKernel,
        10, 16);
    if (!k) return false;
    struct { uint32_t nc, maxIter, p0, p1; } pc{nc, maxIter, 0, 0};
    return ctx.dispatch(*k,
        {bx.handle(), by.handle(), bw.handle(), bo.handle(),
         bm.handle(), bp0.handle(), blo.handle(), bhi.handle(),
         bpar.handle(), bcost.handle()},
        &pc, 16, nc);
}

} // namespace

bool lmFit(Context& ctx, const LmFitInput& in,
           std::span<double> paramsOut, std::span<double> costOut) {
    const uint32_t nc = uint32_t(in.model.size());
    const uint32_t np = uint32_t(in.xs.size());
    if (nc == 0 || np == 0 || in.ptOff.size() != size_t(nc) + 1 ||
        in.p0.size() != size_t(nc) * 5 || in.lo.size() != size_t(nc) * 5 ||
        in.hi.size() != size_t(nc) * 5 || paramsOut.size() != size_t(nc) * 5 ||
        costOut.size() != nc)
        return false;
    // Each curve needs >= 3 points (scipy parity) and monotonic offsets.
    for (uint32_t c = 0; c < nc; ++c)
        if (in.ptOff[c + 1] <= in.ptOff[c] + 2 ||
            in.ptOff[c + 1] > np)
            return false;
    if (!gpuReady(ctx)) return false;

    auto upF64 = [&](std::span<const double> s) {
        core::Buffer b = makeBuffer(ctx, vk::DeviceSize(s.size()) * 8);
        upload(ctx, b,
               std::span<const std::byte>(
                   reinterpret_cast<const std::byte*>(s.data()),
                   s.size() * 8));
        return b;
    };
    auto upU32 = [&](std::span<const uint32_t> s) {
        core::Buffer b = makeBuffer(ctx, vk::DeviceSize(s.size()) * 4);
        upload(ctx, b,
               std::span<const std::byte>(
                   reinterpret_cast<const std::byte*>(s.data()),
                   s.size() * 4));
        return b;
    };
    core::Buffer bx = upF64(in.xs), by = upF64(in.ys), bw = upF64(in.ws);
    core::Buffer bo = upU32(in.ptOff), bm = upU32(in.model);
    core::Buffer bp0 = upF64(in.p0), blo = upF64(in.lo), bhi = upF64(in.hi);
    core::Buffer bpar = makeBuffer(ctx, vk::DeviceSize(nc) * 5 * 8);
    core::Buffer bcost = makeBuffer(ctx, vk::DeviceSize(nc) * 8);

    bool ok = devLmFit(ctx, bx, by, bw, bo, bm, bp0, blo, bhi,
                       nc, np, in.maxIter, bpar, bcost);
    if (!ok) return false;
    download(ctx, bpar,
             std::span<std::byte>(
                 reinterpret_cast<std::byte*>(paramsOut.data()),
                 paramsOut.size() * 8));
    return download(ctx, bcost,
             std::span<std::byte>(
                 reinterpret_cast<std::byte*>(costOut.data()),
                 costOut.size() * 8));
}

bool lmFitBuffers(Context& ctx, const core::Buffer& xs, uint32_t npts,
                  const core::Buffer& ys, const core::Buffer& ws,
                  const core::Buffer& ptOff, uint32_t nc,
                  const core::Buffer& model, const core::Buffer& p0,
                  const core::Buffer& lo, const core::Buffer& hi,
                  uint32_t maxIter, core::Buffer& paramsOut,
                  core::Buffer& costOut) {
    if (nc == 0 || npts == 0 || !gpuReady(ctx)) return false;
    // Buffer-size validation (contents are the caller's contract,
    // same as the other device ops).
    if (xs.size() < vk::DeviceSize(npts) * 8 ||
        ys.size() < vk::DeviceSize(npts) * 8 ||
        ws.size() < vk::DeviceSize(npts) * 8 ||
        ptOff.size() < vk::DeviceSize(nc + 1) * 4 ||
        model.size() < vk::DeviceSize(nc) * 4 ||
        p0.size() < vk::DeviceSize(nc) * 5 * 8 ||
        lo.size() < vk::DeviceSize(nc) * 5 * 8 ||
        hi.size() < vk::DeviceSize(nc) * 5 * 8 ||
        paramsOut.size() < vk::DeviceSize(nc) * 5 * 8 ||
        costOut.size() < vk::DeviceSize(nc) * 8)
        return false;
    // ptOff content check only when host-mapped (no GPU stall).
    if (ptOff.mappedData()) {
        const uint32_t* off =
            static_cast<const uint32_t*>(ptOff.mappedData());
        for (uint32_t c = 0; c < nc; ++c)
            if (off[c + 1] <= off[c] + 2 || off[c + 1] > npts)
                return false;
    }
    return devLmFit(ctx, xs, ys, ws, ptOff, model, p0, lo, hi,
                    nc, npts, maxIter, paramsOut, costOut);
}

// ── bucketed statistics ───────────────────────────────────────────

bool bucketStatsF64(Context& ctx, const core::Buffer& xs, uint32_t n,
                    const core::Buffer& vals, const core::Buffer& edges,
                    uint32_t m, core::Buffer& statsOut) {
    if (m == 0) return true;
    if (!gpuReady(ctx) || !ctx.fp64Atomics()) return false;
    const Kernel* ki = ctx.kernel("bstat_i", kernels::bucketStatsInit,
                                  1, 16);
    const Kernel* ka = ctx.kernel("bstat_a", kernels::bucketStatsAccum,
                                  4, 16);
    if (!ki || !ka) return false;
    if (statsOut.handle() == VK_NULL_HANDLE)
        statsOut = makeBuffer(ctx, vk::DeviceSize(m) * 4 * 8);
    struct { uint32_t m, p0, p1, p2; } pci{m, 0, 0, 0};
    if (!ctx.dispatch(*ki, {statsOut.handle()}, &pci, 16, groups1D(m)))
        return false;
    struct { uint32_t n, m, p0, p1; } pca{n, m, 0, 0};
    return ctx.dispatch(*ka,
        {xs.handle(), vals.handle(), edges.handle(), statsOut.handle()},
        &pca, 16, groups1D(n));
}

bool bucketStats(Context& ctx, std::span<const double> xs,
                 std::span<const double> vals,
                 std::span<const double> edges,
                 std::span<BucketStats> statsOut) {
    if (xs.size() != vals.size() || edges.size() < 2 ||
        statsOut.size() + 1 != edges.size() ||
        xs.size() > UINT32_MAX || statsOut.size() > UINT32_MAX)
        return false;
    const uint32_t n = uint32_t(xs.size());
    const uint32_t m = uint32_t(statsOut.size());
    return withFallback(ctx,
        [&] {
            core::Buffer xb = stageIn(ctx, xs);
            core::Buffer vb = stageIn(ctx, vals);
            core::Buffer eb = stageIn(ctx, edges);
            core::Buffer sb = stageOut<double>(ctx, size_t(m) * 4);
            if (!bucketStatsF64(ctx, xb, n, vb, eb, m, sb)) return false;
            std::vector<std::byte> raw(size_t(m) * 4 * 8);
            if (!download(ctx, sb, raw)) return false;
            const double* d = reinterpret_cast<const double*>(raw.data());
            for (uint32_t b = 0; b < m; ++b) {
                statsOut[b].count = d[b * 4];
                statsOut[b].sum   = d[b * 4 + 1];
                statsOut[b].min   = d[b * 4 + 2];
                statsOut[b].max   = d[b * 4 + 3];
            }
            return true;
        },
        [&] { cpu::bucketStats(xs, vals, edges, statsOut); });
}

} // namespace volcano::compute

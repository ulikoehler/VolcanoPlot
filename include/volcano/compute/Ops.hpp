// volcano/compute/Ops.hpp — data-parallel column transforms on GPU
//
// NATIVE BUILDS ONLY. SoA column operations aimed at frame-style
// pipelines (frame-style ETL stages): median despike, range blank/clamp,
// reductions, mask+compact, prefix scan, searchsorted/nearest-pick,
// CRC64. All element counts are < 2^32.
//
// Two API layers:
//   * Device ops take `core::Buffer&` — the caller owns GPU residency
//     and buffer lifetime; no CPU fallback exists at this layer
//     (return false when the GPU path cannot run).
//   * Span ops take host memory, internally use host-visible buffers
//     (bounded VRAM) and fall back to the CPU reference per the
//     context's Backend policy.
//
// SEMANTICS (shared by GPU kernels and cpu:: references — parity is
// tested):
//   * NaN is the missing-value marker. Reductions count/sum/min/max
//     over non-NaN values only; min=+inf / max=-inf / sum=0 when the
//     column has no non-NaN values. ±inf participates normally.
//   * median5 uses a ±2 window with 'reflect' boundary (numpy
//     'reflect'/matplotlib 'reflect' mode — the edge value is NOT
//     repeated) and NaN-last ordering: with ≥3 NaNs in the window the
//     output is NaN, otherwise the median of the non-NaN values.
//   * scan* are INCLUSIVE prefix scans (out[i] = sum in[0..i]).
//   * searchsorted side: 0 = 'left' (first idx with xs[idx] >= q),
//     1 = 'right' (first idx with xs[idx] > q). Input must be sorted;
//     NaN behaviour is undefined.
//   * nearest returns the index minimizing |xs[i]-q|; exact ties pick
//     the EVEN index (round-half-even). Empty input → -1.
//   * compact keeps rows whose u32 mask element is non-zero.
#pragma once

#ifndef VOLCANO_WEB

#include <volcano/compute/Context.hpp>
#include <volcano/core/Buffer.hpp>

#include <cstdint>
#include <span>

namespace volcano::compute {

/// Range-op modes for rangeOpF32 / rangeOp.
enum class RangeMode : uint32_t {
    /// Out-of-range (v < lo || v > hi) → NaN. NaN stays NaN.
    Blank = 0,
    /// Clamp to [lo, hi]. NaN stays NaN.
    Clamp = 1,
};

/// Non-NaN reduction result (double accumulators on both paths).
struct ReduceResult {
    double count = 0;  ///< non-NaN element count
    double sum   = 0;
    double min   = 0;  ///< +inf when count == 0
    double max   = 0;  ///< -inf when count == 0
};

// ── Device-resident ops ────────────────────────────────────────────
// src/dst buffers: Storage usage, ≥ n*sizeof(T) bytes. In/out may not
// alias unless noted. All return false when the GPU path cannot run.

bool median5F32(Context& ctx, core::Buffer& src, core::Buffer& dst,
                uint32_t n);
bool rangeOpF32(Context& ctx, core::Buffer& src, core::Buffer& dst,
                uint32_t n, float lo, float hi, RangeMode mode);
bool reduceF32(Context& ctx, const core::Buffer& src, uint32_t n,
               ReduceResult& out);
/// Requires shaderFloat64; false when unsupported.
bool reduceF64(Context& ctx, const core::Buffer& src, uint32_t n,
               ReduceResult& out);
/// Inclusive scan; dst may alias src.
bool scanU32(Context& ctx, core::Buffer& src, core::Buffer& dst,
             uint32_t n);
bool scanF64(Context& ctx, core::Buffer& src, core::Buffer& dst,
             uint32_t n);

/// Mask compaction, phase 1: scan the u32 mask (nonzero = keep) and
/// emit per-row EXCLUSIVE write offsets into `offsetsOut` — allocated
/// here when null, otherwise must have ≥ (n+1)*4 bytes. offsets[i] =
/// rows kept before i; offsets[n] = total kept. Mask values are
/// treated as 0/1 (any nonzero counts as one).
bool compactOffsets(Context& ctx, core::Buffer& mask, uint32_t n,
                    core::Buffer& offsetsOut);
/// Phase 2: scatter one column. dst must have ≥ offsets[n]*sizeof(T)
/// bytes; only the first `kept` elements are written.
bool compactApplyF32(Context& ctx, const core::Buffer& src,
                     core::Buffer& dst, const core::Buffer& mask,
                     const core::Buffer& offsets, uint32_t n);
bool compactApplyF64(Context& ctx, const core::Buffer& src,
                     core::Buffer& dst, const core::Buffer& mask,
                     const core::Buffer& offsets, uint32_t n);

/// side: 0 = left, 1 = right. outI32 gets m int32 indices.
bool searchSortedF64(Context& ctx, const core::Buffer& xs, uint32_t n,
                     const core::Buffer& qs, uint32_t m,
                     uint32_t side, core::Buffer& outI32);
bool nearestF64(Context& ctx, const core::Buffer& xs, uint32_t n,
                const core::Buffer& qs, uint32_t m,
                core::Buffer& outI32);

// ── radix sort + keep-last dedup ──────────────────────────────────
// LSD radix sort of (f64 key, u32 payload) pairs, 8×8-bit stable
// passes, in place. keys/payloads are device buffers of
// n*8 / n*4 bytes; sorted result lands back in the same buffers.
// Requires ~2.5× input VRAM (ping-pong + histogram scratch); n < 2^32.
// On false return, buffer contents are undefined.
/// Sort f64 keys ascending (-0.0 < +0.0; NaNs order by sign bit —
/// +NaN last, -NaN first). Payloads are
/// carried along — pass row indices to keep provenance.
bool radixSortF64(Context& ctx, core::Buffer& keys, core::Buffer& payloads,
                  uint32_t n);

/// keep-last dedup on keys already sorted by radixSortF64: within each
/// equal-key run keeps the row with the largest payload (overlay-wins
/// when payloads are original row indices). Writes n u32 into
/// keepMask (allocated here when empty; ≥ n*4 bytes otherwise).
/// Pair with compactOffsets/compactApply* to gather columns; NaN keys
/// never group (each is its own run).
bool dedupKeepLastF64(Context& ctx, const core::Buffer& keys,
                      const core::Buffer& payloads, uint32_t n,
                      core::Buffer& keepMask);

// ── batched LM curve fit ──────────────────────────────────────────
// Batched Levenberg-Marquardt for small parametric models. One
// workgroup per curve runs the whole LM loop on-device (numeric
// jacobian -> normal equations -> Cholesky -> accept/reject), so a
// single dispatch fits thousands of curves. Requires fp64.
//
// Model registry (see lmParamCount / docs/COMPUTE.md):
//   Anchored models use y0/yend = first/last y of the curve and
//   T = last x (endpoint-anchored relaxation shapes):
//     0 anchored_stretched_exp   p=[tau,beta]
//     1 anchored_stretched_exp_biexp p=[tau,beta,amp,tau_fast,tau_gap]
//     2 anchored_stretched_exp_ring  p=[tau,beta,amp,tau_ring]
//   Unanchored models predict y directly from x and p (t = raw x):
//     3 exp_offset        p=[offset,amp,tau]       y=p0+p1*exp(-t/p2)
//     4 biexp_offset      p=[offset,a1,t1,a2,t2]   y=p0+p1*e^-t/p2+p3*e^-t/p4
//     5 stretched_offset  p=[offset,amp,tau,beta]  y=p0+p1*(1-e^-(t/p2)^p3)
//     6 gaussian_bump     p=[offset,amp,mu,sigma]  y=p0+p1*exp(-.5((t-p2)/p3)^2)
//     7 linear            p=[offset,slope]         y=p0+p1*t
// Params are padded to 5 slots per curve. Unknown model ids fit zero
// parameters: paramsOut = p0, costOut = +inf-ish (1e300).
struct LmFitInput {
    std::span<const double> xs;    // flattened point abscissae
    std::span<const double> ys;    // flattened point values
    std::span<const double> ws;    // flattened weights (>=0)
    std::span<const uint32_t> ptOff;  // nc+1 prefix offsets into points
    std::span<const uint32_t> model;  // nc model ids (see registry above)
    std::span<const double> p0;    // nc*5 initial params
    std::span<const double> lo;    // nc*5 lower bounds
    std::span<const double> hi;    // nc*5 upper bounds
    uint32_t maxIter = 40;
};

/// Parameter count for a model id (0 for unknown ids).
[[nodiscard]] uint32_t lmParamCount(uint32_t model) noexcept;

/// Fit all curves; paramsOut gets nc*5 doubles, costOut nc doubles
/// (sum of squared weighted residuals). GPU-only — returns false when
/// no fp64 device; callers should fall back to cpu::lmFit.
bool lmFit(Context& ctx, const LmFitInput& in,
           std::span<double> paramsOut, std::span<double> costOut);

/// Device-resident variant of lmFit: all inputs/outputs are caller
/// buffers (xs/ys/ws npts doubles, ptOff nc+1 u32, model nc u32,
/// p0/lo/hi nc*5 doubles, paramsOut nc*5 doubles, costOut nc doubles).
/// Same validation and semantics as lmFit.
bool lmFitBuffers(Context& ctx, const core::Buffer& xs, uint32_t npts,
                  const core::Buffer& ys, const core::Buffer& ws,
                  const core::Buffer& ptOff, uint32_t nc,
                  const core::Buffer& model, const core::Buffer& p0,
                  const core::Buffer& lo, const core::Buffer& hi,
                  uint32_t maxIter, core::Buffer& paramsOut,
                  core::Buffer& costOut);

// ── bucketed statistics ───────────────────────────────────────────
// Per-bucket non-NaN stats of (x, v) pairs grouped by a sorted edge
// vector — the generic "bin means / profiles" primitive.
//
// edges has m+1 ascending values; bucket i covers [edges[i],
// edges[i+1]). Pairs with NaN x or NaN v, or x outside
// [edges[0], edges[m]), are skipped. statsOut gets m BucketStats;
// empty buckets report count=0, sum=0, min=+inf, max=-inf.
struct BucketStats {
    double count = 0;
    double sum   = 0;
    double min   = 0;  // +inf when count == 0
    double max   = 0;  // -inf when count == 0
};

/// Device op: xs/vals are device buffers of n doubles, edges a device
/// buffer of (m+1) doubles, statsOut a device buffer of m*4 doubles
/// (AoS BucketStats). The stats buffer is zero/+inf/-inf-initialized
/// by the op — it need not be pre-initialized. Requires fp64 atomics
/// (shaderBufferFloat64Atomics); false when unsupported.
bool bucketStatsF64(Context& ctx, const core::Buffer& xs, uint32_t n,
                    const core::Buffer& vals, const core::Buffer& edges,
                    uint32_t m, core::Buffer& statsOut);

/// Span op: same semantics, host pointers, CPU fallback per policy.
bool bucketStats(Context& ctx, std::span<const double> xs,
                 std::span<const double> vals,
                 std::span<const double> edges,
                 std::span<BucketStats> statsOut);

// ── Span convenience ops (host-visible path + CPU fallback) ─────────

bool median5(Context& ctx, std::span<const float> in,
             std::span<float> out);
bool rangeOp(Context& ctx, std::span<const float> in,
             std::span<float> out, float lo, float hi, RangeMode mode);
bool reduce(Context& ctx, std::span<const float> in, ReduceResult& out);
bool reduce(Context& ctx, std::span<const double> in, ReduceResult& out);
bool scanU32(Context& ctx, std::span<const uint32_t> in,
             std::span<uint32_t> out);
bool scanF64(Context& ctx, std::span<const double> in,
             std::span<double> out);

/// Compact SoA columns selected by `mask` (nonzero = keep). in/out
/// spans are parallel; out[j] must have ≥ in[j].size() elements,
/// only the first `kept` are written. Returns kept via `keptOut`.
bool compactF32(Context& ctx, std::span<const uint32_t> mask,
                std::span<const std::span<const float>> colsIn,
                std::span<std::span<float>> colsOut, uint32_t& keptOut);
bool compactF64(Context& ctx, std::span<const uint32_t> mask,
                std::span<const std::span<const double>> colsIn,
                std::span<std::span<double>> colsOut, uint32_t& keptOut);

bool searchSorted(Context& ctx, std::span<const double> xs,
                  std::span<const double> qs, uint32_t side,
                  std::span<int32_t> outIdx);
bool nearest(Context& ctx, std::span<const double> xs,
             std::span<const double> qs, std::span<int32_t> outIdx);

// ── CPU reference implementations ──────────────────────────────────
// Exact parity targets for the GPU kernels; also the fallback path.
namespace cpu {

void median5(std::span<const float> in, std::span<float> out);
void rangeOp(std::span<const float> in, std::span<float> out,
             float lo, float hi, RangeMode mode);
ReduceResult reduce(std::span<const float> in);
ReduceResult reduce(std::span<const double> in);
void scanU32(std::span<const uint32_t> in, std::span<uint32_t> out);
void scanF64(std::span<const double> in, std::span<double> out);
/// Writes exclusive offsets (n+1 entries); returns total kept.
uint32_t compactOffsets(std::span<const uint32_t> mask,
                        std::span<uint32_t> offsets);
void compactApply(std::span<const float> in, std::span<float> out,
                  std::span<const uint32_t> mask,
                  std::span<const uint32_t> offsets);
void compactApply(std::span<const double> in, std::span<double> out,
                  std::span<const uint32_t> mask,
                  std::span<const uint32_t> offsets);
void searchSorted(std::span<const double> xs, std::span<const double> qs,
                  uint32_t side, std::span<int32_t> outIdx);
void nearest(std::span<const double> xs, std::span<const double> qs,
             std::span<int32_t> outIdx);
/// CPU reference for lmFit — same LM algorithm, serial per curve.
void lmFit(const LmFitInput& in, std::span<double> paramsOut,
           std::span<double> costOut);
/// Per-bucket stats, same semantics as bucketStatsF64.
void bucketStats(std::span<const double> xs, std::span<const double> vals,
                 std::span<const double> edges,
                 std::span<BucketStats> statsOut);
/// Sort (key, payload) pairs by f64 key ascending (NaN last), both
/// reordered in place. Unstable within equal keys.
void sortF64Pairs(std::span<double> keys, std::span<uint32_t> payloads);
/// keepMask[i]=1 iff payloads[i] is the max payload in its equal-key
/// run (input must be sorted by key).
void dedupKeepLast(std::span<const double> keys,
                   std::span<const uint32_t> payloads,
                   std::span<uint32_t> keepMask);

} // namespace cpu

/// CRC-64/XZ (poly 0xC96C5795D7870F42, reflected, init/xorout
/// 0xFFFFFFFFFFFFFFFF) over raw bytes — host-side, table-driven.
/// `crc` is the previous return value for chained calls (0 for the
/// first). GPU CRC was evaluated and rejected: parallel CRC needs GF(2)
/// carry-less-multiply combine logic that costs more than the ~GB/s
/// it would save; hashing is not the pipeline bottleneck.
[[nodiscard]] uint64_t crc64(std::span<const std::byte> data,
                             uint64_t crc = 0);

} // namespace volcano::compute

#endif // !VOLCANO_WEB

// src/compute/Kernels.cpp — GLSL sources for the compute ops.
//
// Conventions shared by every kernel:
//   * local_size_x = 256 unless noted.
//   * All buffers are storage buffers bound at set 0 in declaration
//     order; push constants carry scalar params.
//   * Indices/counts are uint (< 2^32 elements per op).
//   * NaN = missing value; see Ops.hpp for exact semantics.
#include <volcano/compute/Ops.hpp>

namespace volcano::compute::kernels {

// ── median5 (f32) ──────────────────────────────────────────────────
// out[i] = median of in[reflect(i-2..i+2)] with NaN-last ordering.
// reflect(): numpy 'reflect' mode — period 2n-2, edge value not repeated.
// Median via order-statistic counting (fixed indices, no data-dependent
// indexing): v[k] is the median iff ≤2 elements are < v[k] and ≤2 are
// > v[k]; NaN handling: ≥3 NaNs in window → NaN, else NaN→+inf for the
// comparison so they sort last.
const char* median5F32 = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Src { float v[]; } src;
layout(set = 0, binding = 1) writeonly buffer Dst { float v[]; } dst;
layout(push_constant) uniform PC { uint n; } pc;

uint reflectIdx(int i, uint n) {
    if (n <= 1u) return 0u;
    int period = int(2u * n - 2u);
    int r = i % period;
    if (r < 0) r += period;
    if (r >= int(n)) r = period - r;
    return uint(r);
}

void main() {
    uint g = gl_GlobalInvocationID.x;
    if (g >= pc.n) return;
    float v[5];
    uint nNan = 0u;
    for (int k = 0; k < 5; ++k) {
        int idx = int(g) + k - 2;
        float x = src.v[reflectIdx(idx, pc.n)];
        if (x != x) { ++nNan; x = uintBitsToFloat(0x7f800000u); }
        v[k] = x;
    }
    if (nNan >= 3u) { dst.v[g] = uintBitsToFloat(0x7fc00000u); return; }
    // median = smallest value with ≤2 strictly-less and ≤2 strictly-greater
    float best = uintBitsToFloat(0x7f800000u);
    for (int a = 0; a < 5; ++a) {
        uint less = 0u, greater = 0u;
        for (int b = 0; b < 5; ++b) {
            if (v[b] < v[a]) ++less;
            else if (v[b] > v[a]) ++greater;
        }
        if (less <= 2u && greater <= 2u && v[a] < best) best = v[a];
    }
    dst.v[g] = best;
}
)GLSL";

// ── range op (f32) ─────────────────────────────────────────────────
// Blank: out-of-range → NaN. Clamp: clamp to [lo,hi]. NaN preserved.
const char* rangeF32 = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Src { float v[]; } src;
layout(set = 0, binding = 1) writeonly buffer Dst { float v[]; } dst;
layout(push_constant) uniform PC { float lo; float hi; uint mode; uint n; } pc;
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= pc.n) return;
    float v = src.v[i];
    if (v != v) { dst.v[i] = v; return; }
    if (pc.mode == 0u) {
        dst.v[i] = (v < pc.lo || v > pc.hi) ? uintBitsToFloat(0x7fc00000u) : v;
    } else {
        dst.v[i] = clamp(v, pc.lo, pc.hi);
    }
}
)GLSL";

// ── reductions (f32 / f64), two passes ─────────────────────────────
// Pass 1: grid-stride per-thread partials → workgroup tree reduce →
//         Part{count,sum,mn,mx} per workgroup.
// Pass 2: single workgroup reduces the partials → one Part.
const char* reduceBlocksF32 = R"GLSL(
#version 450
layout(local_size_x = 256) in;
struct Part { uint count; float sum; float mn; float mx; };
layout(set = 0, binding = 0) readonly buffer Src { float v[]; } src;
layout(set = 0, binding = 1) writeonly buffer Parts { Part p[]; } parts;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
shared Part sd[256];
Part combine(Part a, Part b) {
    uint ac = a.count, bc = b.count;
    a.count = ac + bc;
    a.sum += b.sum;
    if (bc > 0u) {
        a.mn = (ac > 0u) ? min(a.mn, b.mn) : b.mn;
        a.mx = (ac > 0u) ? max(a.mx, b.mx) : b.mx;
    }
    return a;
}
void main() {
    uint lid = gl_LocalInvocationIndex;
    uint gid = gl_GlobalInvocationID.x;
    uint total = gl_NumWorkGroups.x * 256u;
    uint cnt = 0u; float s = 0.0, mn = 0.0, mx = 0.0;
    for (uint i = gid; i < pc.n; i += total) {
        float v = src.v[i];
        if (v == v) {
            if (cnt == 0u) { mn = v; mx = v; }
            else { mn = min(mn, v); mx = max(mx, v); }
            ++cnt; s += v;
        }
    }
    sd[lid] = Part(cnt, s, mn, mx);
    barrier();
    for (uint d = 128u; d > 0u; d >>= 1) {
        if (lid < d) sd[lid] = combine(sd[lid], sd[lid + d]);
        barrier();
    }
    if (lid == 0u) parts.p[gl_WorkGroupID.x] = sd[0];
}
)GLSL";

const char* reduceFinalF32 = R"GLSL(
#version 450
layout(local_size_x = 256) in;
struct Part { uint count; float sum; float mn; float mx; };
layout(set = 0, binding = 0) readonly buffer Parts { Part p[]; } parts;
layout(set = 0, binding = 1) writeonly buffer Out { Part p[]; } outp;
layout(push_constant) uniform PC { uint numParts; uint pad0; uint pad1; uint pad2; } pc;
shared Part sd[256];
Part combine(Part a, Part b) {
    uint ac = a.count, bc = b.count;
    a.count = ac + bc;
    a.sum += b.sum;
    if (bc > 0u) {
        a.mn = (ac > 0u) ? min(a.mn, b.mn) : b.mn;
        a.mx = (ac > 0u) ? max(a.mx, b.mx) : b.mx;
    }
    return a;
}
void main() {
    uint lid = gl_LocalInvocationIndex;
    uint cnt = 0u; float s = 0.0, mn = 0.0, mx = 0.0;
    for (uint i = lid; i < pc.numParts; i += 256u) {
        Part p = parts.p[i];
        cnt += p.count; s += p.sum;
        if (p.count > 0u) {
            if (cnt == p.count) { mn = p.mn; mx = p.mx; }
            else { mn = min(mn, p.mn); mx = max(mx, p.mx); }
        }
    }
    sd[lid] = Part(cnt, s, mn, mx);
    barrier();
    for (uint d = 128u; d > 0u; d >>= 1) {
        if (lid < d) sd[lid] = combine(sd[lid], sd[lid + d]);
        barrier();
    }
    if (lid == 0u) outp.p[0] = sd[0];
}
)GLSL";

const char* reduceBlocksF64 = R"GLSL(
#version 450
#extension GL_ARB_gpu_shader_fp64 : require
layout(local_size_x = 256) in;
struct PartD { uint count; double sum; double mn; double mx; };
layout(set = 0, binding = 0) readonly buffer Src { double v[]; } src;
layout(set = 0, binding = 1) writeonly buffer Parts { PartD p[]; } parts;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
shared PartD sd[256];
PartD combine(PartD a, PartD b) {
    uint ac = a.count, bc = b.count;
    a.count = ac + bc;
    a.sum += b.sum;
    if (bc > 0u) {
        a.mn = (ac > 0u) ? min(a.mn, b.mn) : b.mn;
        a.mx = (ac > 0u) ? max(a.mx, b.mx) : b.mx;
    }
    return a;
}
void main() {
    uint lid = gl_LocalInvocationIndex;
    uint gid = gl_GlobalInvocationID.x;
    uint total = gl_NumWorkGroups.x * 256u;
    uint cnt = 0u; double s = 0.0, mn = 0.0, mx = 0.0;
    for (uint i = gid; i < pc.n; i += total) {
        double v = src.v[i];
        if (v == v) {
            if (cnt == 0u) { mn = v; mx = v; }
            else { mn = min(mn, v); mx = max(mx, v); }
            ++cnt; s += v;
        }
    }
    sd[lid] = PartD(cnt, s, mn, mx);
    barrier();
    for (uint d = 128u; d > 0u; d >>= 1) {
        if (lid < d) sd[lid] = combine(sd[lid], sd[lid + d]);
        barrier();
    }
    if (lid == 0u) parts.p[gl_WorkGroupID.x] = sd[0];
}
)GLSL";

const char* reduceFinalF64 = R"GLSL(
#version 450
#extension GL_ARB_gpu_shader_fp64 : require
layout(local_size_x = 256) in;
struct PartD { uint count; double sum; double mn; double mx; };
layout(set = 0, binding = 0) readonly buffer Parts { PartD p[]; } parts;
layout(set = 0, binding = 1) writeonly buffer Out { PartD p[]; } outp;
layout(push_constant) uniform PC { uint numParts; uint pad0; uint pad1; uint pad2; } pc;
shared PartD sd[256];
PartD combine(PartD a, PartD b) {
    uint ac = a.count, bc = b.count;
    a.count = ac + bc;
    a.sum += b.sum;
    if (bc > 0u) {
        a.mn = (ac > 0u) ? min(a.mn, b.mn) : b.mn;
        a.mx = (ac > 0u) ? max(a.mx, b.mx) : b.mx;
    }
    return a;
}
void main() {
    uint lid = gl_LocalInvocationIndex;
    uint cnt = 0u; double s = 0.0, mn = 0.0, mx = 0.0;
    for (uint i = lid; i < pc.numParts; i += 256u) {
        PartD p = parts.p[i];
        cnt += p.count; s += p.sum;
        if (p.count > 0u) {
            if (cnt == p.count) { mn = p.mn; mx = p.mx; }
            else { mn = min(mn, p.mn); mx = max(mx, p.mx); }
        }
    }
    sd[lid] = PartD(cnt, s, mn, mx);
    barrier();
    for (uint d = 128u; d > 0u; d >>= 1) {
        if (lid < d) sd[lid] = combine(sd[lid], sd[lid + d]);
        barrier();
    }
    if (lid == 0u) outp.p[0] = sd[0];
}
)GLSL";

// ── inclusive scan, u32 ────────────────────────────────────────────
// Pass 1: per-256-block Hillis-Steele scan → dst + per-block sums.
// Pass 2: single workgroup scans the block sums → exclusive block
//         offsets + grand total.
// Pass 3: elementwise add of block offset → global inclusive scan.
const char* scanBlocksU32 = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Src { uint v[]; } src;
layout(set = 0, binding = 1) writeonly buffer Dst { uint v[]; } dst;
layout(set = 0, binding = 2) writeonly buffer Sums { uint v[]; } sums;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
shared uint sd[256];
void main() {
    uint lid = gl_LocalInvocationIndex;
    uint i = gl_GlobalInvocationID.x;
    uint v = (i < pc.n) ? src.v[i] : 0u;
    sd[lid] = v;
    barrier();
    for (uint d = 1u; d < 256u; d <<= 1) {
        uint t = (lid >= d) ? sd[lid - d] : 0u;
        barrier();
        sd[lid] += t;
        barrier();
    }
    if (i < pc.n) dst.v[i] = sd[lid];
    if (lid == 255u) sums.v[gl_WorkGroupID.x] = sd[255];
}
)GLSL";

// Mask variant of scanBlocksU32: counts nonzero as 1 so callers can
// pass arbitrary u32 masks without a normalize pass.
const char* scanBlocksMaskU32 = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Src { uint v[]; } src;
layout(set = 0, binding = 1) writeonly buffer Dst { uint v[]; } dst;
layout(set = 0, binding = 2) writeonly buffer Sums { uint v[]; } sums;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
shared uint sd[256];
void main() {
    uint lid = gl_LocalInvocationIndex;
    uint i = gl_GlobalInvocationID.x;
    uint v = (i < pc.n && src.v[i] != 0u) ? 1u : 0u;
    sd[lid] = v;
    barrier();
    for (uint d = 1u; d < 256u; d <<= 1) {
        uint t = (lid >= d) ? sd[lid - d] : 0u;
        barrier();
        sd[lid] += t;
        barrier();
    }
    if (i < pc.n) dst.v[i] = sd[lid];
    if (lid == 255u) sums.v[gl_WorkGroupID.x] = sd[255];
}
)GLSL";

const char* scanOffsetsU32 = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Sums { uint v[]; } sums;
layout(set = 0, binding = 1) writeonly buffer Offs { uint v[]; } offs;
layout(set = 0, binding = 2) writeonly buffer Tot { uint v[]; } tot;
layout(push_constant) uniform PC { uint numBlocks; uint pad0; uint pad1; uint pad2; } pc;
shared uint sd[256];
shared uint run;
void main() {
    uint lid = gl_LocalInvocationIndex;
    if (lid == 0u) run = 0u;
    barrier();
    uint nchunks = (pc.numBlocks + 255u) / 256u;
    for (uint c = 0u; c < nchunks; ++c) {
        uint b = c * 256u + lid;
        uint v = (b < pc.numBlocks) ? sums.v[b] : 0u;
        sd[lid] = v;
        barrier();
        for (uint d = 1u; d < 256u; d <<= 1) {
            uint t = (lid >= d) ? sd[lid - d] : 0u;
            barrier();
            sd[lid] += t;
            barrier();
        }
        if (b < pc.numBlocks) offs.v[b] = run + sd[lid] - v;
        barrier();
        if (lid == 0u) run += sd[255];
        barrier();
    }
    if (lid == 0u) tot.v[0] = run;
}
)GLSL";

const char* scanApplyU32 = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) buffer Dst { uint v[]; } dst;
layout(set = 0, binding = 1) readonly buffer Offs { uint v[]; } offs;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i < pc.n) dst.v[i] += offs.v[i >> 8];
}
)GLSL";

// ── inclusive scan, f64 ────────────────────────────────────────────
const char* scanBlocksF64 = R"GLSL(
#version 450
#extension GL_ARB_gpu_shader_fp64 : require
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Src { double v[]; } src;
layout(set = 0, binding = 1) writeonly buffer Dst { double v[]; } dst;
layout(set = 0, binding = 2) writeonly buffer Sums { double v[]; } sums;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
shared double sd[256];
void main() {
    uint lid = gl_LocalInvocationIndex;
    uint i = gl_GlobalInvocationID.x;
    double v = (i < pc.n) ? src.v[i] : 0.0;
    sd[lid] = v;
    barrier();
    for (uint d = 1u; d < 256u; d <<= 1) {
        double t = (lid >= d) ? sd[lid - d] : 0.0;
        barrier();
        sd[lid] += t;
        barrier();
    }
    if (i < pc.n) dst.v[i] = sd[lid];
    if (lid == 255u) sums.v[gl_WorkGroupID.x] = sd[255];
}
)GLSL";

const char* scanOffsetsF64 = R"GLSL(
#version 450
#extension GL_ARB_gpu_shader_fp64 : require
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Sums { double v[]; } sums;
layout(set = 0, binding = 1) writeonly buffer Offs { double v[]; } offs;
layout(set = 0, binding = 2) writeonly buffer Tot { double v[]; } tot;
layout(push_constant) uniform PC { uint numBlocks; uint pad0; uint pad1; uint pad2; } pc;
shared double sd[256];
shared double run;
void main() {
    uint lid = gl_LocalInvocationIndex;
    if (lid == 0u) run = 0.0;
    barrier();
    uint nchunks = (pc.numBlocks + 255u) / 256u;
    for (uint c = 0u; c < nchunks; ++c) {
        uint b = c * 256u + lid;
        double v = (b < pc.numBlocks) ? sums.v[b] : 0.0;
        sd[lid] = v;
        barrier();
        for (uint d = 1u; d < 256u; d <<= 1) {
            double t = (lid >= d) ? sd[lid - d] : 0.0;
            barrier();
            sd[lid] += t;
            barrier();
        }
        if (b < pc.numBlocks) offs.v[b] = run + sd[lid] - v;
        barrier();
        if (lid == 0u) run += sd[255];
        barrier();
    }
    if (lid == 0u) tot.v[0] = run;
}
)GLSL";

const char* scanApplyF64 = R"GLSL(
#version 450
#extension GL_ARB_gpu_shader_fp64 : require
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) buffer Dst { double v[]; } dst;
layout(set = 0, binding = 1) readonly buffer Offs { double v[]; } offs;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i < pc.n) dst.v[i] += offs.v[i >> 8];
}
)GLSL";

// ── compact offsets (u32 mask) ─────────────────────────────────────
// Inputs: mask (0/1), scanned = within-block inclusive scan of mask
// (scanBlocksU32 output), blockExcl = exclusive per-block offsets,
// totals[0] = grand total. Output: offsets[n+1] exclusive per-row.
const char* compactOffsets = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Mask { uint v[]; } mask;
layout(set = 0, binding = 1) readonly buffer Scanned { uint v[]; } scanned;
layout(set = 0, binding = 2) readonly buffer BlockExcl { uint v[]; } bexcl;
layout(set = 0, binding = 3) readonly buffer Totals { uint v[]; } totals;
layout(set = 0, binding = 4) writeonly buffer Offsets { uint v[]; } offs;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
void main() {
    uint g = gl_GlobalInvocationID.x;
    if (g > pc.n) return;
    if (g == pc.n) { offs.v[g] = totals.v[0]; return; }
    uint own = (mask.v[g] != 0u) ? 1u : 0u;
    offs.v[g] = bexcl.v[g >> 8] + scanned.v[g] - own;
}
)GLSL";

// ── compact apply (f32 / f64) ──────────────────────────────────────
const char* compactApplyF32 = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Mask { uint v[]; } mask;
layout(set = 0, binding = 1) readonly buffer Offsets { uint v[]; } offs;
layout(set = 0, binding = 2) readonly buffer Src { float v[]; } src;
layout(set = 0, binding = 3) writeonly buffer Dst { float v[]; } dst;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i < pc.n && mask.v[i] != 0u) dst.v[offs.v[i]] = src.v[i];
}
)GLSL";

const char* compactApplyF64 = R"GLSL(
#version 450
#extension GL_ARB_gpu_shader_fp64 : require
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Mask { uint v[]; } mask;
layout(set = 0, binding = 1) readonly buffer Offsets { uint v[]; } offs;
layout(set = 0, binding = 2) readonly buffer Src { double v[]; } src;
layout(set = 0, binding = 3) writeonly buffer Dst { double v[]; } dst;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i < pc.n && mask.v[i] != 0u) dst.v[offs.v[i]] = src.v[i];
}
)GLSL";

// ── searchsorted / nearest (f64) ───────────────────────────────────
// xs sorted ascending, n elements; qs m queries. side 0=left,1=right.
const char* searchSortedF64 = R"GLSL(
#version 450
#extension GL_ARB_gpu_shader_fp64 : require
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Xs { double v[]; } xs;
layout(set = 0, binding = 1) readonly buffer Qs { double v[]; } qs;
layout(set = 0, binding = 2) writeonly buffer Out { int v[]; } outp;
layout(push_constant) uniform PC { uint n; uint m; uint side; uint pad; } pc;
void main() {
    uint g = gl_GlobalInvocationID.x;
    if (g >= pc.m) return;
    double q = qs.v[g];
    uint lo = 0u, hi = pc.n;
    while (lo < hi) {
        uint mid = (lo + hi) >> 1;
        double x = xs.v[mid];
        bool take = (pc.side == 0u) ? (x >= q) : (x > q);
        if (take) hi = mid; else lo = mid + 1u;
    }
    outp.v[g] = int(lo);
}
)GLSL";

// nearest: index minimizing |xs[i]-q|; exact ties → even index.
const char* nearestF64 = R"GLSL(
#version 450
#extension GL_ARB_gpu_shader_fp64 : require
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Xs { double v[]; } xs;
layout(set = 0, binding = 1) readonly buffer Qs { double v[]; } qs;
layout(set = 0, binding = 2) writeonly buffer Out { int v[]; } outp;
layout(push_constant) uniform PC { uint n; uint m; uint side; uint pad; } pc;
void main() {
    uint g = gl_GlobalInvocationID.x;
    if (g >= pc.m) return;
    if (pc.n == 0u) { outp.v[g] = -1; return; }
    double q = qs.v[g];
    // lower_bound: first idx with xs[idx] >= q
    uint lo = 0u, hi = pc.n;
    while (lo < hi) {
        uint mid = (lo + hi) >> 1;
        if (xs.v[mid] >= q) hi = mid; else lo = mid + 1u;
    }
    int best = -1;
    double bestD = 0.0;
    for (int k = -1; k <= 0; ++k) {
        int c = int(lo) + k;
        if (c < 0 || c >= int(pc.n)) continue;
        double d = abs(xs.v[uint(c)] - q);
        if (best < 0 || d < bestD ||
            (d == bestD && (c & 1) == 0 && (best & 1) != 0)) {
            best = c; bestD = d;
        }
    }
    outp.v[g] = best;
}
)GLSL";

// ── radix sort (u64 keys as uvec2, u32 payloads) ──────────────────
// Sort keys are order-preserving u64 values packed as uvec2
// (x=low32, y=high32) so no 64-bit int GLSL types are needed.
// Tiling: each workgroup owns 2048 consecutive elements
// (256 threads x 8 items); hist row = workgroup.

const char* radixHistU64 = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Keys { uvec2 v[]; } keys;
layout(set = 0, binding = 1) writeonly buffer Hist { uint v[]; } hist;
layout(push_constant) uniform PC { uint n; uint pass; uint pad0; uint pad1; } pc;
shared uint sh[256];
void main() {
    uint lid = gl_LocalInvocationIndex;
    uint wid = gl_WorkGroupID.x;
    uint base = wid * 2048u;
    sh[lid] = 0u;
    barrier();
    for (uint k = 0u; k < 8u; ++k) {
        uint i = base + lid + k * 256u;
        if (i >= pc.n) continue;
        uvec2 key = keys.v[i];
        uint word = (pc.pass < 4u) ? key.x : key.y;
        uint d = (word >> ((pc.pass & 3u) * 8u)) & 255u;
        atomicAdd(sh[d], 1u);
    }
    barrier();
    // Digit-major layout hist[digit * nb + wg]: the flat scan then
    // yields bucket bases ordered by (digit, wg) — required for a
    // globally stable pass.
    uint nb = (pc.n + 2047u) / 2048u;
    hist.v[lid * nb + wid] = sh[lid];
}
)GLSL";

// Stable scatter: LSD radix requires each pass to preserve incoming
// order within equal digits. Per workgroup we compute, for every
// element, its rank among same-digit elements earlier in the tile
// (rc = per-row-per-digit counts, rk = row digits for the rank scan),
// then pos = globalBucketBase + rowsBefore + rankInRow.
const char* radixScatterU64 = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Keys { uvec2 v[]; } keys;
layout(set = 0, binding = 1) readonly buffer Vals { uint v[]; } vals;
layout(set = 0, binding = 2) writeonly buffer DstKeys { uvec2 v[]; } dk;
layout(set = 0, binding = 3) writeonly buffer DstVals { uint v[]; } dv;
layout(set = 0, binding = 4) readonly buffer Offs { uint v[]; } offs;
layout(set = 0, binding = 5) readonly buffer Hist { uint v[]; } hist;
layout(push_constant) uniform PC { uint n; uint pass; uint pad0; uint pad1; } pc;
shared uint rc[2048];   // rc[row*256 + digit]
shared uint rk[256];    // digits of current row
void main() {
    uint lid = gl_LocalInvocationIndex;
    uint wid = gl_WorkGroupID.x;
    uint base = wid * 2048u;
    for (uint t = 0u; t < 8u; ++t) rc[lid + t * 256u] = 0u;
    barrier();
    for (uint k = 0u; k < 8u; ++k) {
        uint i = base + lid + k * 256u;
        if (i < pc.n) {
            uvec2 key = keys.v[i];
            uint word = (pc.pass < 4u) ? key.x : key.y;
            uint d = (word >> ((pc.pass & 3u) * 8u)) & 255u;
            atomicAdd(rc[k * 256u + d], 1u);
        }
    }
    barrier();
    for (uint k = 0u; k < 8u; ++k) {
        uint i = base + lid + k * 256u;
        uint d = 0xFFFFFFFFu;
        uvec2 key = uvec2(0u);
        if (i < pc.n) {
            key = keys.v[i];
            uint word = (pc.pass < 4u) ? key.x : key.y;
            d = (word >> ((pc.pass & 3u) * 8u)) & 255u;
        }
        rk[lid] = d;
        barrier();
        uint rank = 0u;
        for (uint q = 0u; q < lid; ++q)
            rank += (rk[q] == d) ? 1u : 0u;
        if (d != 0xFFFFFFFFu) {
            uint rowsBefore = 0u;
            for (uint c = 0u; c < k; ++c)
                rowsBefore += rc[c * 256u + d];
            // Digit-major hist/offs: bucket (d, wid) base =
            // offs[d*nb+wid] - hist[d*nb+wid] (exclusive). pos adds
            // the within-workgroup tile-order rank for stability.
            uint nb = (pc.n + 2047u) / 2048u;
            uint pos = offs.v[d * nb + wid] - hist.v[d * nb + wid]
                     + rowsBefore + rank;
            dk.v[pos] = key;
            dv.v[pos] = vals.v[i];
        }
        barrier();
    }
}
)GLSL";

// f64 -> order-preserving uvec2 (sign flip / complement transform).
const char* f64ToOrderU64 = R"GLSL(
#version 450
#extension GL_ARB_gpu_shader_fp64 : require
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Src { double v[]; } src;
layout(set = 0, binding = 1) writeonly buffer Dst { uvec2 v[]; } dst;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= pc.n) return;
    uvec2 b = unpackDouble2x32(src.v[i]);
    if ((b.y >> 31) != 0u) { b.x = ~b.x; b.y = ~b.y; }
    else                    { b.y ^= 0x80000000u; }
    dst.v[i] = b;
}
)GLSL";

// Inverse of f64ToOrderU64.
const char* orderU64ToF64 = R"GLSL(
#version 450
#extension GL_ARB_gpu_shader_fp64 : require
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Src { uvec2 v[]; } src;
layout(set = 0, binding = 1) writeonly buffer Dst { double v[]; } dst;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= pc.n) return;
    uvec2 b = src.v[i];
    if ((b.y >> 31) != 0u) { b.y ^= 0x80000000u; }
    else                    { b.x = ~b.x; b.y = ~b.y; }
    dst.v[i] = packDouble2x32(b);
}
)GLSL";

// ── keep-last dedup on sorted keys ─────────────────────────────────
// flags[i] = 1 at each run start (i==0 or key differs from i-1).
const char* dedupRunFlags = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Keys { double v[]; } keys;
layout(set = 0, binding = 1) writeonly buffer Flags { uint v[]; } flags;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= pc.n) return;
    flags.v[i] = (i == 0u || keys.v[i] != keys.v[i - 1u]) ? 1u : 0u;
}
)GLSL";

const char* dedupClear = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) writeonly buffer V { uint v[]; } v;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i < pc.n) v.v[i] = 0u;
}
)GLSL";

// maxPay[runId[i]] = max(payload) within the run (atomicMax).
const char* dedupArgmax = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer RunIds { uint v[]; } runIds;
layout(set = 0, binding = 1) readonly buffer Vals { uint v[]; } vals;
layout(set = 0, binding = 2) buffer MaxPay { uint v[]; } maxPay;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= pc.n) return;
    atomicMax(maxPay.v[runIds.v[i] - 1u], vals.v[i]);
}
)GLSL";

// keep[i] = 1 iff vals[i] is the run's max payload (unique: payloads
// are distinct row indices, so exactly one survivor per run).
const char* dedupKeep = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer RunIds { uint v[]; } runIds;
layout(set = 0, binding = 1) readonly buffer Vals { uint v[]; } vals;
layout(set = 0, binding = 2) readonly buffer MaxPay { uint v[]; } maxPay;
layout(set = 0, binding = 3) writeonly buffer Keep { uint v[]; } keep;
layout(push_constant) uniform PC { uint n; uint pad0; uint pad1; uint pad2; } pc;
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= pc.n) return;
    keep.v[i] = (vals.v[i] == maxPay.v[runIds.v[i] - 1u]) ? 1u : 0u;
}
)GLSL";

// ── batched depol LM fit ──────────────────────────────────────────
// One workgroup (64 threads) per curve runs the WHOLE Levenberg-
// Marquardt loop in a single dispatch: jacobian pass -> normal
// equations -> Cholesky solve -> trial-cost accept/reject. All state
// stays in shared memory; params/cost are written once at the end.
//
// Model ids (generic registry — see Ops.hpp):
//   Anchored (y0/yend/T from curve endpoints):
//     0 stretched_exp        p=[tau,beta]               (P=2)
//     1 stretched_exp_biexp  p=[tau,beta,amp,tf,tg]      (P=5)
//     2 stretched_exp_ring   p=[tau,beta,amp,tr]        (P=4)
//   Unanchored (raw t, direct y):
//     3 exp_offset     p=[offset,amp,tau]      (P=3)
//     4 biexp_offset   p=[offset,a1,t1,a2,t2]  (P=5)
//     5 stretched_off  p=[offset,amp,tau,beta] (P=4)
//     6 gaussian_bump  p=[offset,amp,mu,sigma] (P=4)
//     7 linear         p=[offset,slope]        (P=2)
const char* lmModel = R"GLSL(
#ifndef VP_LM_MODEL_GLSL
#define VP_LM_MODEL_GLSL
// Vulkan GLSL has no fp64 transcendentals — implement the few needed
// (exp/ln/pow/sin) in double via bit manipulation + series. Accuracy
// target ~1e-15 relative, ample for LM fitting.

// 2^k for k in [-1022, 1023]; outside -> 0 (underflow) / huge.
double vpPow2i(int k) {
    if (k > 1023) return 1.7976931348623157e308 * 2.0;
    if (k < -1022) return 0.0;
    return packDouble2x32(uvec2(0u, uint(k + 1023) << 20));
}

// exp(x), |result| clamped to double range.
double vpExp(double x) {
    if (x > 709.7) return 1.7976931348623157e308 * 2.0;
    if (x < -745.0) return 0.0;
    // x = k*ln2 + r, |r| <= ln2/2
    double kf = floor(x * 1.4426950408889634 + 0.5);
    int k = int(kf);
    double r = x - kf * 6.93147180369123816490e-01
                 - kf * 1.90821492927058770002e-10;
    // Taylor exp(r), |r| <= 0.347 -> ~1e-17 after r^13
    double p = 1.0/6227020800.0;   // 1/13!
    p = p * r + 1.0/479001600.0;   // 1/12!
    p = p * r + 1.0/39916800.0;    // 1/11!
    p = p * r + 1.0/3628800.0;     // 1/10!
    p = p * r + 1.0/362880.0;      // 1/9!
    p = p * r + 1.0/40320.0;       // 1/8!
    p = p * r + 1.0/5040.0;        // 1/7!
    p = p * r + 1.0/720.0;         // 1/6!
    p = p * r + 1.0/120.0;         // 1/5!
    p = p * r + 1.0/24.0;          // 1/4!
    p = p * r + 1.0/6.0;           // 1/3!
    p = p * r + 0.5;               // 1/2!
    p = p * r + 1.0;               // 1/1!
    p = p * r + 1.0;               // 1/0!
    return vpPow2i(k) * p;
}

// ln(x) for x > 0; x <= 0 -> -1e300 (callers clamp).
double vpLn(double x) {
    if (x <= 0.0) return -1e300;
    uvec2 b = unpackDouble2x32(x);
    int E = int((b.y >> 20) & 0x7FFu) - 1023;
    double m = x * vpPow2i(-E);           // m in [1,2)
    if (m > 1.4142135623730951) { m *= 0.5; ++E; }
    // ln(m) = 2*atanh(z), z=(m-1)/(m+1) in [-0.172,0.172]
    double z = (m - 1.0) / (m + 1.0);
    double z2 = z * z;
    double s = 1.0/25.0;
    s = s * z2 + 1.0/23.0;
    s = s * z2 + 1.0/21.0;
    s = s * z2 + 1.0/19.0;
    s = s * z2 + 1.0/17.0;
    s = s * z2 + 1.0/15.0;
    s = s * z2 + 1.0/13.0;
    s = s * z2 + 1.0/11.0;
    s = s * z2 + 1.0/9.0;
    s = s * z2 + 1.0/7.0;
    s = s * z2 + 1.0/5.0;
    s = s * z2 + 1.0/3.0;
    s = s * z2 + 1.0;
    return 2.0 * z * s + double(E) * 0.693147180559945309417232121458;
}

double vpPow(double u, double v) {
    return vpExp(v * vpLn(u));
}

// sin(x): reduce mod 2pi then Taylor on [-pi,pi] (~1e-18).
double vpSin(double x) {
    double kf = floor(x * 0.159154943091895335768883763373 + 0.5);
    double r = x - kf * 6.283185307179586476925286766559
                 - kf * 2.449293598294706414467621884883e-16;
    if (r > 3.14159265358979323846) r -= 6.28318530717958647693;
    else if (r < -3.14159265358979323846) r += 6.28318530717958647693;
    double z = r * r;
    // sin(r)/r = sum (-1)^k z^k/(2k+1)!, k=0..15
    double s = -1.339679773897220393551991199093e-34;  // -1/31!
    s = s * z + 1.147074559772972471385169797868e-31;  // 1/29!
    s = s * z - 9.183689863795364886423628562544e-29;  // -1/27!
    s = s * z + 6.446950284384473396194853597488e-26;  // 1/25!
    s = s * z - 3.868170170630683608542727389515e-23;  // -1/23!
    s = s * z + 1.957294106339126123497216992844e-20;  // 1/21!
    s = s * z - 8.220635246624329717703487897859e-18;  // -1/19!
    s = s * z + 2.811457254345520763198945583010e-15;  // 1/17!
    s = s * z - 7.647163731819816475901131985788e-13;  // -1/15!
    s = s * z + 1.605904383682161459939237717015e-10;  // 1/13!
    s = s * z - 2.505210838544171877505210838544e-8;  // -1/11!
    s = s * z + 2.755731922398589065255731922399e-6;   // 1/9!
    s = s * z - 1.984126984126984126984126984127e-4;  // -1/7!
    s = s * z + 8.333333333333333217685101241e-3;      // 1/5!
    s = s * z - 0.166666666666666657414808128124;      // -1/3!
    s = s * z + 1.0;
    return r * s;
}

double vpLmShape(double t, double T, double tau, double beta) {
    tau = max(tau, 1e-9);
    beta = max(beta, 1e-9);
    double end = vpExp(-vpPow(T / tau, beta));
    return (vpExp(-vpPow(t / tau, beta)) - end) / (1.0 - end + 1e-12);
}
double vpLmBiexp(double t, double T, double tf, double tg) {
    tf = max(tf, 1e-9);
    double ts = tf + max(tg, 1e-9);
    double tr = vpExp(-t / tf) - vpExp(-t / ts);
    double tre = vpExp(-T / tf) - vpExp(-T / ts);
    return tr - (t / max(T, 1e-9)) * tre;
}
double vpLmRing(double t, double T, double tr) {
    tr = max(tr, 1e-9);
    return vpExp(-t / tr) * vpSin(6.283185307179586 * t / max(T, 1e-9));
}
uint vpLmPcount(uint m) {
    if (m == 0u || m == 7u) return 2u;
    if (m == 3u) return 3u;
    if (m == 1u || m == 4u) return 5u;
    if (m == 2u || m == 5u || m == 6u) return 4u;
    return 0u;
}

double vpLmPredict(uint m, double t, double T, double y0, double yend,
                   double p0, double p1, double p2, double p3, double p4) {
    if (m <= 2u) {
        double base = yend + (y0 - yend) * vpLmShape(t, T, p0, p1);
        if (m == 1u) return base + p2 * vpLmBiexp(t, T, p3, p4);
        if (m == 2u) return base + p2 * vpLmRing(t, T, p3);
        return base;
    }
    if (m == 3u) return p0 + p1 * vpExp(-t / max(p2, 1e-12));
    if (m == 4u) return p0 + p1 * vpExp(-t / max(p2, 1e-12))
                      + p3 * vpExp(-t / max(p4, 1e-12));
    if (m == 5u) {
        double tau = max(p2, 1e-12);
        double beta = max(p3, 1e-12);
        return p0 + p1 * (1.0 - vpExp(-vpPow(max(t, 0.0) / tau, beta)));
    }
    if (m == 6u) {
        double s = (t - p2) / max(p3, 1e-12);
        return p0 + p1 * vpExp(-0.5 * s * s);
    }
    if (m == 7u) return p0 + p1 * t;
    return 0.0 / 0.0;  // unknown model -> NaN cost, params stay p0
}
#endif
)GLSL";

// NOTE: lmFitKernel has no #version/#extension — lmFitDepol prepends
// them so lmModel's fp64 helpers compile under the same header.
const char* lmFitKernel = R"GLSL(
layout(local_size_x = 64) in;
layout(set = 0, binding = 0) readonly buffer XS { double v[]; } xs;
layout(set = 0, binding = 1) readonly buffer YS { double v[]; } ys;
layout(set = 0, binding = 2) readonly buffer WS { double v[]; } ws;
layout(set = 0, binding = 3) readonly buffer PtOff { uint v[]; } ptOff;
layout(set = 0, binding = 4) readonly buffer Model { uint v[]; } model;
layout(set = 0, binding = 5) readonly buffer P0 { double v[]; } p0;
layout(set = 0, binding = 6) readonly buffer LO { double v[]; } lo;
layout(set = 0, binding = 7) readonly buffer HI { double v[]; } hi;
layout(set = 0, binding = 8) writeonly buffer Params { double v[]; } params;
layout(set = 0, binding = 9) writeonly buffer Costs { double v[]; } costs;
layout(push_constant) uniform PC { uint nc; uint maxIter; uint pad0; uint pad1; } pc;

shared double part[64 * 21];  // per-thread partials: A upper-tri(15)+g(5)+cost
shared double sred[21];
shared double sp[5], slo[5], shi[5], spt[5];
shared double slam, scost, sptcost;
shared uint sactive, sniter;

// upper-tri index for 5x5, j<=k
int tri(uint j, uint k) {
    if (j > k) { uint t = j; j = k; k = t; }
    return int(j * 5u - (j * (j - 1u)) / 2u + (k - j));
}

void main() {
    uint c = gl_WorkGroupID.x;
    uint tid = gl_LocalInvocationIndex;
    uint pstart = ptOff.v[c];
    uint pend = ptOff.v[c + 1u];
    uint np = pend - pstart;
    uint mc = model.v[c];
    uint P = uint(vpLmPcount(mc));
    double T = xs.v[pend - 1u];
    double y0 = ys.v[pstart];
    double yend = ys.v[pend - 1u];

    if (tid == 0u) {
        for (uint j = 0u; j < 5u; ++j) {
            sp[j]  = p0.v[c * 5u + j];
            slo[j] = lo.v[c * 5u + j];
            shi[j] = hi.v[c * 5u + j];
        }
        slam = 1e-3;
        scost = 1e300;
        sptcost = 1e300;
        sactive = 1u;
        sniter = 0u;
    }
    barrier();

    for (uint it = 0u; it < pc.maxIter && sactive != 0u; ++it) {
        // ── pass 1: residuals + central-diff jacobian -> normal eqs
        double acc[21];
        for (uint j = 0u; j < 21u; ++j) acc[j] = 0.0;
        double lp[5];
        for (uint j = 0u; j < 5u; ++j) lp[j] = sp[j];
        for (uint i = pstart + tid; i < pend; i += 64u) {
            double t = xs.v[i];
            double w = ws.v[i];
            double sw = sqrt(w);
            double f0 = vpLmPredict(mc, t, T, y0, yend,
                                    sp[0], sp[1], sp[2], sp[3], sp[4]);
            double r = sw * (f0 - ys.v[i]);
            acc[20] += r * r;
            double Jv[5];
            for (uint j = 0u; j < P; ++j) {
                double h = 1e-5 * max(abs(sp[j]), 1e-2);
                lp[j] = sp[j] + h;
                double fp = vpLmPredict(mc, t, T, y0, yend,
                                        lp[0], lp[1], lp[2], lp[3], lp[4]);
                lp[j] = sp[j] - h;
                double fm = vpLmPredict(mc, t, T, y0, yend,
                                        lp[0], lp[1], lp[2], lp[3], lp[4]);
                lp[j] = sp[j];
                Jv[j] = sw * (fp - fm) / (2.0 * h);
            }
            for (uint j = 0u; j < P; ++j)
                for (uint k = j; k < P; ++k)
                    acc[tri(j, k)] += Jv[j] * Jv[k];
            for (uint j = 0u; j < P; ++j) acc[15 + j] += Jv[j] * r;
        }
        for (uint j = 0u; j < 21u; ++j) part[tid * 21u + j] = acc[j];
        barrier();
        if (tid < 21u) {
            double s = 0.0;
            for (uint t2 = 0u; t2 < 64u; ++t2) s += part[t2 * 21u + tid];
            sred[tid] = s;
        }
        barrier();

        // ── thread 0: Cholesky (A + lambda*diag) solve for delta
        if (tid == 0u) {
            double L[25];
            double delta[5];
            bool solved = false;
            for (uint attempt = 0u; attempt < 6u && !solved; ++attempt) {
                for (uint j = 0u; j < 5u; ++j)
                    for (uint k = 0u; k < 5u; ++k) L[j * 5u + k] = 0.0;
                // expand upper-tri sred[0..14] into symmetric A; pad
                // unused params with identity so delta stays 0.
                for (uint j = 0u; j < 5u; ++j)
                    for (uint k = j; k < 5u; ++k) {
                        double a = (j < P && k < P) ? sred[tri(j, k)] : 0.0;
                        if (j == k) {
                            a = (j < P) ? a : 1.0;
                            double d = (j < P) ? max(a, 1e-12) : 1.0;
                            a += slam * d;
                        }
                        L[j * 5u + k] = a;
                        L[k * 5u + j] = a;
                    }
                // Cholesky L = L*L^T (lower)
                bool okc = true;
                for (uint i = 0u; i < 5u && okc; ++i) {
                    for (uint j = 0u; j <= i; ++j) {
                        double s = L[i * 5u + j];
                        for (uint k = 0u; k < j; ++k)
                            s -= L[i * 5u + k] * L[j * 5u + k];
                        if (i == j) {
                            if (!(s > 0.0)) { okc = false; break; }
                            L[i * 5u + i] = sqrt(s);
                        } else {
                            L[i * 5u + j] = s / L[j * 5u + j];
                        }
                    }
                }
                if (!okc) { slam *= 10.0; continue; }
                // solve L y = -g, L^T d = y
                double y[5];
                for (uint i = 0u; i < 5u; ++i) {
                    double s = -(i < P ? sred[15u + i] : 0.0);
                    for (uint k = 0u; k < i; ++k) s -= L[i * 5u + k] * y[k];
                    y[i] = s / L[i * 5u + i];
                }
                for (uint ii = 0u; ii < 5u; ++ii) {
                    uint i = 4u - ii;
                    double s = y[i];
                    for (uint k = i + 1u; k < 5u; ++k)
                        s -= L[k * 5u + i] * delta[k];
                    delta[i] = s / L[i * 5u + i];
                }
                solved = true;
            }
            if (!solved) { slam *= 10.0; for (uint j=0u;j<5u;++j) delta[j]=0.0; }
            for (uint j = 0u; j < 5u; ++j)
                spt[j] = min(max(sp[j] + delta[j], slo[j]), shi[j]);
            // NaN cost (unknown model) -> 1e300, matching cpu::lmFit.
            scost = (sred[20] == sred[20]) ? sred[20] : 1e300;
        }
        barrier();

        // ── pass 2: trial cost at spt
        double cacc = 0.0;
        for (uint i = pstart + tid; i < pend; i += 64u) {
            double f = vpLmPredict(mc, xs.v[i], T, y0, yend,
                                   spt[0], spt[1], spt[2], spt[3], spt[4]);
            double r = ws.v[i] > 0.0 ? sqrt(ws.v[i]) * (f - ys.v[i]) : 0.0;
            cacc += r * r;
        }
        part[tid * 21u] = cacc;
        barrier();
        if (tid == 0u) {
            double s = 0.0;
            for (uint t2 = 0u; t2 < 64u; ++t2) s += part[t2 * 21u];
            sptcost = s;
        }
        barrier();

        // ── LM accept/reject (thread 0, serial bookkeeping)
        if (tid == 0u) {
            ++sniter;
            if (sptcost < scost) {
                for (uint j = 0u; j < 5u; ++j) sp[j] = spt[j];
                slam = max(slam * 0.3, 1e-9);
                scost = sptcost;
            } else {
                slam = min(slam * 5.0, 1e12);
                if (slam >= 1e12) sactive = 0u;
            }
            if (sniter >= pc.maxIter) sactive = 0u;
        }
        barrier();
    }

    if (tid == 0u) {
        for (uint j = 0u; j < 5u; ++j) params.v[c * 5u + j] = sp[j];
        costs.v[c] = scost;
    }
}
)GLSL";

// ── bucketStatsF64 ─────────────────────────────────────────────────
// Per-bucket (count,sum,min,max) over (x,v) pairs binned by sorted
// edges[0..m]. Two dispatches: init writes count=0,sum=0,min=+inf,
// max=-inf per bucket; accum does one atomic update per element.
// Requires GL_EXT_shader_atomic_float2 (fp64 atomics).
const char* bucketStatsInit = R"GLSL(
#version 450
#extension GL_ARB_gpu_shader_fp64 : require
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) buffer ST { double v[]; } stats;
layout(push_constant) uniform PC { uint m; uint p0; uint p1; uint p2; } pc;
void main() {
    uint b = gl_GlobalInvocationID.x;
    if (b >= pc.m) return;
    double pinf = unpackDouble2x32(uvec2(0u, 0x7FF00000u));
    double ninf = unpackDouble2x32(uvec2(0u, 0xFFF00000u));
    stats.v[b * 4u]     = 0.0;
    stats.v[b * 4u + 1u] = 0.0;
    stats.v[b * 4u + 2u] = pinf;
    stats.v[b * 4u + 3u] = ninf;
}
)GLSL";

const char* bucketStatsAccum = R"GLSL(
#version 450
#extension GL_ARB_gpu_shader_fp64 : require
#extension GL_EXT_shader_atomic_float : require
#extension GL_EXT_shader_atomic_float2 : require
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer XS { double v[]; } xs;
layout(set = 0, binding = 1) readonly buffer VS { double v[]; } vs;
layout(set = 0, binding = 2) readonly buffer ED { double v[]; } edges;
layout(set = 0, binding = 3) buffer ST { double v[]; } stats;
layout(push_constant) uniform PC { uint n; uint m; uint p0; uint p1; } pc;
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= pc.n) return;
    double x = xs.v[i];
    double v = vs.v[i];
    if (x != x || v != v) return;
    if (x < edges.v[0] || x >= edges.v[pc.m]) return;
    // bucket = upper_bound(edges, x) - 1, in [0, m)
    uint a = 0u, b = pc.m + 1u;
    while (b - a > 1u) {
        uint mid = (a + b) >> 1u;
        if (edges.v[mid] <= x) a = mid; else b = mid;
    }
    if (a >= pc.m) return;
    uint o = a * 4u;
    atomicAdd(stats.v[o],       1.0);
    atomicAdd(stats.v[o + 1u],  v);
    atomicMin(stats.v[o + 2u],  v);
    atomicMax(stats.v[o + 3u],  v);
}
)GLSL";

} // namespace volcano::compute::kernels

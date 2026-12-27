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

} // namespace volcano::compute::kernels

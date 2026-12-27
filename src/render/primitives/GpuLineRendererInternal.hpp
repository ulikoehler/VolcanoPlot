// src/render/primitives/GpuLineRendererInternal.hpp — GLSL sources, the
// Vk implementation class, and helpers shared across the
// GpuLineRenderer*.cpp translation units.
#pragma once

#include "volcano/render/primitives/GpuLineRenderer.hpp"
#include "../VkFactory.hpp"
#include "../VulkanGpuServices.hpp"

#include <volcano/core/CommandBuffer.hpp>
#include <volcano/core/DescriptorPool.hpp>
#include <volcano/core/PipelineCache.hpp>
#include <volcano/core/ShaderModule.hpp>

#include <cstring>
#include <mutex>

namespace volcano::render::primitives {

namespace {

// One invocation per element: elements [0, nSeg) are segment quads,
// elements [nSeg, nSeg+n) are per-point join/cap slots. Unused slot
// verts are written as zero-area alpha-0 triangles.
// Slot layout must match kSegVerts / kJoinVerts in the header.
const char* kTessGlsl = R"GLSL(
#version 450
layout(local_size_x = 256) in;

layout(std430, binding = 0) readonly buffer InPts { vec2 pts[]; };
layout(std430, binding = 1) writeonly buffer OutVerts { float v[]; };

layout(push_constant) uniform PC {
    uint n;            // point count
    uint nSeg;         // n-1
    float hwidth;      // stroke half-width px
    uint join;         // 0 miter, 1 round, 2 bevel
    uint cap;          // 0 butt, 1 round, 2 square
    float miterLimit;  // x half-width
    uint inBase;       // first point index
    uint outBase;      // first out vertex index
    vec4 color;
} pc;

const uint SEGV = 6u;
const uint JOINV = 24u;

vec2 perp(vec2 d) { return vec2(-d.y, d.x); }

bool finitePt(uint i) {
    vec2 p = pts[pc.inBase + i];
    return p.x == p.x && p.y == p.y &&
           abs(p.x) < 1e30 && abs(p.y) < 1e30;
}

void emitVert(uint idx, vec2 p) {
    uint b = (pc.outBase + idx) * 6u;
    v[b+0]=p.x; v[b+1]=p.y;
    v[b+2]=pc.color.r; v[b+3]=pc.color.g;
    v[b+4]=pc.color.b; v[b+5]=pc.color.a;
}
void emitTri(uint idx, vec2 a, vec2 b, vec2 c) {
    emitVert(idx, a); emitVert(idx+1u, b); emitVert(idx+2u, c);
}
void zeroSlot(uint idx, uint count) {
    for (uint k = 0u; k < count; ++k) {
        uint b = (pc.outBase + idx + k) * 6u;
        for (uint f = 0u; f < 6u; ++f) v[b+f] = 0.0;
    }
}

// Arc fan centered at `c` radius `h` sweeping from `from` to `to`
// through `through` (all points on/near the circle), apex `apex`.
// Writes `steps` triangles starting at slot idx.
void arcFan(uint idx, vec2 apex, vec2 c, float h, vec2 from, vec2 to,
            vec2 through, uint steps) {
    const float TAU = 6.28318530718;
    float a0 = atan(from.y - c.y, from.x - c.x);
    float a1 = atan(to.y - c.y, to.x - c.x);
    float am = atan(through.y - c.y, through.x - c.x);
    // CCW span a0->a1 in (0, TAU]; if `am` is not on that arc, sweep CW.
    float ccw = mod(a1 - a0, TAU);
    if (ccw < 1e-6) ccw = TAU;
    float mOnCcw = mod(am - a0, TAU);
    float dir = (mOnCcw <= ccw) ? 1.0 : -1.0;
    float span = dir > 0.0 ? ccw : -(TAU - ccw);
    vec2 prev = from;
    uint vi = idx;
    for (uint k = 1u; k <= steps; ++k) {
        float a = a0 + span * float(k) / float(steps);
        vec2 cur = c + vec2(cos(a), sin(a)) * h;
        emitTri(vi, apex, prev, cur);
        prev = cur;
        vi += 3u;
    }
}

void main() {
    uint e = gl_GlobalInvocationID.x;
    if (e >= pc.nSeg + pc.n) return;
    if (pc.n < 2u) return;

    if (e < pc.nSeg) {
        // --- segment quad for pts[i] -> pts[i+1] ---
        uint i = e;
        uint slot = i * SEGV;
        vec2 a = pts[pc.inBase + i];
        vec2 b = pts[pc.inBase + i + 1u];
        vec2 d = b - a;
        float len = length(d);
        if (len < 1e-6 || !finitePt(i) || !finitePt(i + 1u)) {
            zeroSlot(slot, SEGV);
            return;
        }
        vec2 n = perp(d / len) * pc.hwidth;
        emitTri(slot,     a - n, a + n, b + n);
        emitTri(slot + 3u, a - n, b + n, b - n);
        return;
    }

    // --- per-point join or cap slot ---
    uint i = e - pc.nSeg;
    uint slot = pc.nSeg * SEGV + i * JOINV;
    bool prevOk = i > 0u && finitePt(i - 1u) && finitePt(i);
    bool nextOk = i + 1u < pc.n && finitePt(i + 1u) && finitePt(i);
    vec2 p = pts[pc.inBase + i];

    if (prevOk && nextOk) {
        // join between segment i-1 and i
        vec2 pa = pts[pc.inBase + i - 1u];
        vec2 pb = pts[pc.inBase + i + 1u];
        vec2 d0 = p - pa, d1 = pb - p;
        float l0 = length(d0), l1 = length(d1);
        if (l0 < 1e-6 || l1 < 1e-6) { zeroSlot(slot, JOINV); return; }
        d0 /= l0; d1 /= l1;
        vec2 n0 = perp(d0), n1 = perp(d1);
        float cross = d0.x * d1.y - d0.y * d1.x;
        if (abs(cross) < 1e-6) { zeroSlot(slot, JOINV); return; }
        float s = cross > 0.0 ? 1.0 : -1.0;
        vec2 oA = p + n0 * (s * pc.hwidth);
        vec2 oB = p + n1 * (s * pc.hwidth);
        if (pc.join == 0u) {
            // miter: apex along the normal bisector, length h/dot(m,n0);
            // beyond miterLimit the join degrades to bevel (no fill).
            vec2 m = n0 + n1;
            float ml = length(m);
            vec2 mdir = ml > 1e-6 ? m / ml : n0;
            float dt = max(dot(mdir, n0), 1e-6);
            if (dt >= 1.0 / pc.miterLimit) {
                emitTri(slot, oA, p + mdir * (s * pc.hwidth / dt), oB);
                zeroSlot(slot + 3u, JOINV - 3u);
            } else {
                zeroSlot(slot, JOINV);
            }
        } else if (pc.join == 1u) {
            // round: fan around p from oA to oB through the outer side
            arcFan(slot, p, p, pc.hwidth, oA, oB,
                   p + (n0 + n1) * s, 8u);
        } else {
            zeroSlot(slot, JOINV);       // bevel: chord already covered
        }
        return;
    }

    if (!finitePt(i)) { zeroSlot(slot, JOINV); return; }

    // cap: run start when the previous point is missing/NaN
    bool isStart = !prevOk && nextOk;
    bool isEnd = prevOk && !nextOk;
    if (!isStart && !isEnd) { zeroSlot(slot, JOINV); return; }
    if (pc.cap == 0u) { zeroSlot(slot, JOINV); return; }

    vec2 other = isStart ? pts[pc.inBase + i + 1u]
                         : pts[pc.inBase + i - 1u];
    vec2 d = other - p;
    float len = length(d);
    if (len < 1e-6) { zeroSlot(slot, JOINV); return; }
    d /= len;
    if (isStart) d = -d;         // outward dir
    vec2 n = perp(d) * pc.hwidth;

    if (pc.cap == 2u) {
        // square: quad extending half-width outward
        vec2 o = p + d * pc.hwidth;
        emitTri(slot,     p - n, p + n, o + n);
        emitTri(slot + 3u, p - n, o + n, o - n);
        zeroSlot(slot + 6u, JOINV - 6u);
    } else {
        // round: semicircle fan centered at p spanning ±n
        arcFan(slot, p, p, pc.hwidth, p - n, p + n, p + d, 8u);
    }
}
)GLSL";

// Envelope reduce: one thread per segment updates the pixel-column
// min/max envelope with atomicMin/Max on order-preserving float bits.
// Mirrors the scan in plot::envelopeDecimateData (pixel-x via the
// hoisted affine ax + kx*x, boundary interpolation in data y).
const char* kEnvelopeGlsl = R"GLSL(
#version 450
layout(local_size_x = 256) in;

layout(set = 0, binding = 0) readonly buffer Src   { vec2 p[]; } src;
layout(set = 0, binding = 1) buffer ColMin { uint m[]; } cmn;
layout(set = 0, binding = 2) buffer ColMax { uint m[]; } cmx;

layout(push_constant) uniform PC {
    float ax; float kx;
    int   cx0; int cx1;
    uint  n;
} pc;

// Order-preserving float→uint map for atomics.
uint ord(float f) {
    uint u = floatBitsToUint(f);
    return u ^ (((u & 0x80000000u) != 0u) ? 0xFFFFFFFFu : 0x80000000u);
}

void upd(int c, float lo, float hi) {
    int i = c - pc.cx0;
    if (i < 0 || i >= pc.cx1 - pc.cx0 + 1) return;
    atomicMin(cmn.m[i], ord(lo));
    atomicMax(cmx.m[i], ord(hi));
}

void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i == 0u || i >= pc.n) return;
    vec2 a = src.p[i - 1u], b = src.p[i];
    if (isnan(a.x) || isinf(a.x) || isnan(a.y) || isinf(a.y) ||
        isnan(b.x) || isinf(b.x) || isnan(b.y) || isinf(b.y))
        return;
    float xa = pc.ax + pc.kx * a.x, xb = pc.ax + pc.kx * b.x;
    float xlo = min(xa, xb), xhi = max(xa, xb);
    int s = max(pc.cx0, int(floor(xlo)));
    int e = min(pc.cx1, int(floor(xhi)));
    if (s > e) return;
    if (s == e) { upd(s, min(a.y, b.y), max(a.y, b.y)); return; }
    for (int c = s; c <= e; ++c) {
        float lo, hi;
        if (xhi - xlo < 1e-6) {
            lo = min(a.y, b.y); hi = max(a.y, b.y);
        } else {
            float xl = max(xlo, float(c)), xr = min(xhi, float(c + 1));
            float t0 = (xl - xa) / (xb - xa);
            float t1 = (xr - xa) / (xb - xa);
            float yl = a.y + (b.y - a.y) * t0;
            float yr = a.y + (b.y - a.y) * t1;
            lo = min(yl, yr); hi = max(yl, yr);
        }
        upd(c, lo, hi);
    }
}
)GLSL";

} // namespace

class GpuLineRendererVk final : public GpuLineRenderer {
public:
    explicit GpuLineRendererVk(VulkanGpuServices& svcs) : svcs_(&svcs) {}

    void init();

    std::vector<Mesh> tessellate(Cmd& cmd,
                                 std::span<const plot::Point2D> px,
                                 const plot::StrokeParams& sp,
                                 plot::Color color) override;
    [[nodiscard]] bool envelopeColumns(GpuBuf points, uint32_t count,
                                       float ax, float kx,
                                       int cx0, int cx1,
                                       std::vector<float>& mn,
                                       std::vector<float>& mx) override;
    void resetScratch() override;
    [[nodiscard]] bool inited() const noexcept override { return inited_; }

private:
    static constexpr uint32_t kJoinVerts = 8 * 3;
    static constexpr uint32_t kCapVerts = 8 * 3;
    static constexpr uint32_t kSegVerts = 6;
    static constexpr vk::DeviceSize kMaxBufferBytes =
        vk::DeviceSize(3) << 30;
    static constexpr size_t kMaxChunkPoints = 1'000'000;

    Mesh tessellateChunk(vk::CommandBuffer cmd,
                         std::span<const plot::Point2D> px,
                         const plot::StrokeParams& sp,
                         plot::Color color);
    void ensureIn(size_t points);
    void ensureOut(size_t verts);
    void rebind();

    VulkanGpuServices* svcs_ = nullptr;
    vk::Device device_;
    VmaAllocator allocator_ = nullptr;
    core::DescriptorPool* descPool_ = nullptr;
    bool inited_ = false;

    vk::UniqueDescriptorSetLayout descLayout_;
    vk::UniquePipelineLayout pipeLayout_;
    vk::UniquePipeline pipe_;
    vk::DescriptorSet dset_;

    vk::UniqueDescriptorSetLayout envDescLayout_;
    vk::UniquePipelineLayout envPipeLayout_;
    vk::UniquePipeline envPipe_;

    core::Buffer inBuf_;
    core::Buffer outBuf_;
    std::vector<core::Buffer> retiredIn_, retiredOut_;
    vk::DeviceSize inOff_ = 0, outOff_ = 0;
};

namespace {
// Inverse of the shader's order-preserving map.
float unord(uint32_t u) {
    u ^= (u & 0x80000000u) ? 0x80000000u : 0xFFFFFFFFu;
    float f;
    std::memcpy(&f, &u, sizeof(f));
    return f;
}
constexpr uint32_t kOrdPosInf = 0xFF800000u; // ord(+inf)
constexpr uint32_t kOrdNegInf = 0x007FFFFFu; // ord(-inf)
} // namespace
} // namespace volcano::render::primitives

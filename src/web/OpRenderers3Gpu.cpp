// src/web/OpRenderers3Gpu.cpp — op-recording impls, part 3 GPU offload
// (gpuline tessellation/mailbox, async reduce). Split from OpRenderers3.cpp.
#include "OpGpuServices.hpp"
#include <volcano/render/Offload.hpp>
#include "OpCmd.hpp"
#include "OpPayloads.hpp"
#include "OpFactory.hpp"
#include <algorithm>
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

#include <volcano/plot/DataSeries.hpp>
#include <volcano/plot/Colormap.hpp>

#include <cmath>
#include <cstring>
#include <vector>
#include "OpRenderersInternal.hpp"

namespace volcano::web {

using render::Cmd;
using render::GpuBuf;
using namespace plot;
namespace pr = render::primitives;

// ═══ OpGpuLineRenderer (TessLines emit; mailbox deferred) ════════════

class OpGpuLineRenderer final : public pr::GpuLineRenderer {
public:
    explicit OpGpuLineRenderer(OpGpuServices& s) : s_(&s) {}

    std::vector<Mesh> tessellate(Cmd& cmd,
                               std::span<const Point2D> px,
                               const StrokeParams& sp,
                               Color color) override {
        if (px.size() < 2) return {};
        auto& os = ops(cmd);
        const uint32_t nSeg = uint32_t(px.size() - 1);
        uint32_t inBuf = s_->createBufferRaw(px.size_bytes() + 16, 1|2);
        s_->writeBufferRaw(inBuf, 0, px.data(), px.size_bytes());

        // Dashes: the pattern runs continuously along the polyline, so
        // the shader needs each point's cumulative arc length. Computing
        // it here is a cheap O(n) scalar pass — the expensive part (the
        // per-segment stroking) is what moves to the device.
        uint32_t lenBuf = 0, dashBuf = 0, dashCount = 0, dashMul = 1;
        float dashOffset = sp.dashOffset;
        if (!sp.dashes.empty() &&
            render::OffloadConfig::allowGpu(
                render::OffloadConfig::global().dashes)) {
            std::vector<float> cum(px.size(), 0.0f);
            float maxSeg = 0.0f;
            for (size_t i = 1; i < px.size(); ++i) {
                const float dx = px[i].x - px[i - 1].x;
                const float dy = px[i].y - px[i - 1].y;
                const float len = std::hypot(dx, dy);
                // Non-finite points break the run; restart the phase.
                cum[i] = std::isfinite(len) ? cum[i - 1] + len
                                            : cum[i - 1];
                if (std::isfinite(len)) maxSeg = std::max(maxSeg, len);
            }
            float period = 0.0f;
            for (float d : sp.dashes) period += std::max(d, 0.0f);
            if (period > 0.0f && maxSeg > 0.0f) {
                dashMul = std::min<uint32_t>(
                    uint32_t(std::ceil(maxSeg / period)) + 1u, 64u);
                lenBuf = s_->createBufferRaw(cum.size() * 4 + 16, 1|2);
                s_->writeBufferRaw(lenBuf, 0, cum.data(),
                                   cum.size() * 4);
                dashBuf = s_->createBufferRaw(
                    sp.dashes.size() * 4 + 16, 1|2);
                s_->writeBufferRaw(dashBuf, 0, sp.dashes.data(),
                                   sp.dashes.size() * 4);
                dashCount = uint32_t(sp.dashes.size());
            }
        }

        // Worst-case tess output: 6 verts/segment (join may add), times
        // the dash slots when dashing. Joins are not stroked on the
        // dashed path but the slots stay allocated for layout parity.
        uint64_t outBytes = uint64_t(px.size()) * 6 * 32 * dashMul + 64;
        uint32_t outBuf = s_->createBufferRaw(outBytes, 1|2);
        PTessLines p{inBuf, 0, outBuf, 0,
                     uint32_t(px.size()), nSeg,
                     sp.width * 0.5f,
                     uint8_t(sp.join), uint8_t(sp.cap), sp.miterLimit,
                     color.r, color.g, color.b, color.a};
        p.lenBuf = lenBuf;
        p.dashBuf = dashBuf;
        p.dashCount = dashCount;
        p.dashMul = dashMul;
        p.dashOffset = dashOffset;
        os.emit(Op::TessLines, p);
        // The interpreter fills in the real vertex count after
        // dispatch; v1 assumes the 6-verts/segment upper bound.
        return {Mesh{GpuBuf(outBuf), 0,
                     uint32_t(px.size() - 1) * 6 * dashMul}};
    }
    /// Device-side data→pixel mapping (op 62): allocates the pixel-space
    /// vec2 buffer and emits one invocation per point. The buffer feeds
    /// tessellateDevice directly, so no host pass over the data happens.
    bool transformPoints(Cmd& cmd, GpuBuf points, uint32_t count,
                         const plot::Transform2D& t, Rect2D rect,
                         GpuBuf& out) override {
        if (!points || count < 2) return false;
        if (!render::OffloadConfig::allowGpu(
                render::OffloadConfig::global().xform))
            return false;
        // Only the rectilinear projection is handled — polar/geo need the
        // joint (x,y) mapping the CPU path does.
        if (t.projection.kind != ProjectionKind::Rectilinear) return false;
        auto ubo = makeTransformUBO(t, rect, {});
        const uint32_t outBuf = s_->createBufferRaw(
            size_t(count) * 8 + 16, 1 | 2);
        ops(cmd).emit(Op::TransformPoints,
                      PTransformPoints{uint32_t(points), outBuf, count,
                                       1u, ubo});
        out = GpuBuf(outBuf);
        return true;
    }

    /// Stroke an already-device-resident pixel-space polyline. Identical
    /// to tessellate() minus the host upload; the dashed path needs the
    /// CPU cumulative arc lengths, so it stays on the upload path.
    std::vector<Mesh> tessellateDevice(Cmd& cmd, GpuBuf points,
                                       uint32_t count,
                                       const StrokeParams& sp,
                                       Color color) override {
        if (!points || count < 2 || !sp.dashes.empty()) return {};
        auto& os = ops(cmd);
        uint64_t outBytes = uint64_t(count) * 6 * 32 + 64;
        uint32_t outBuf = s_->createBufferRaw(outBytes, 1 | 2);
        PTessLines p{uint32_t(points), 0, outBuf, 0, count, count - 1,
                     sp.width * 0.5f,
                     uint8_t(sp.join), uint8_t(sp.cap), sp.miterLimit,
                     color.r, color.g, color.b, color.a};
        p.dashMul = 1;               // solid layout: 6 verts/segment
        p.dashOffset = sp.dashOffset;
        os.emit(Op::TessLines, p);
        return {Mesh{GpuBuf(outBuf), 0, (count - 1) * 6}};
    }

    /// Eventual-delivery envelope: the first call for a parameter set
    /// seeds the key buffer, emits EnvelopeCols + a bulk mailbox, and
    /// returns false (the caller takes its CPU path for that frame).
    /// Identical later calls serve the delivered key columns, decoded
    /// back to floats — one frame of latency, then all-GPU.
    bool envelopeColumns(GpuBuf points, uint32_t count,
                         float ax, float kx, int cx0, int cx1,
                         std::vector<float>& mn,
                         std::vector<float>& mx) override {
        if (!points || count < 2 || cx1 < cx0 ||
            !render::OffloadConfig::allowGpu(
                render::OffloadConfig::global().envelope))
            return false;
        const uint32_t W = uint32_t(cx1 - cx0 + 1);

        auto sameReq = [&] {
            return env_.buf == uint32_t(points) && env_.count == count &&
                   env_.ax == ax && env_.kx == kx &&
                   env_.cx0 == cx0 && env_.cx1 == cx1;
        };
        if (sameReq() && env_.slot && s_->mailboxReady(env_.slot)) {
            auto bytes = s_->mailboxTake(env_.slot);
            if (bytes.size() < size_t(W) * 8) return false;
            const auto* keys =
                reinterpret_cast<const uint32_t*>(bytes.data());
            mn.resize(W);
            mx.resize(W);
            bool any = false;
            for (uint32_t i = 0; i < W; ++i) {
                mn[i] = unord(keys[i]);
                mx[i] = unord(keys[W + i]);
                any = any || keys[i] != 0xFF800000u;
            }
            return any;
        }
        if (sameReq() && env_.slot) return false;  // still in flight

        // Fresh request: ordered-int identities seeded per column.
        std::vector<uint32_t> seed(size_t(W) * 2);
        std::fill(seed.begin(), seed.begin() + W, 0xFF800000u);
        std::fill(seed.begin() + W, seed.end(), 0x007FFFFFu);
        uint32_t outBuf =
            s_->createBufferRaw(seed.size() * 4 + 16, 2 | 16);
        s_->writeBufferRaw(outBuf, 0, seed.data(), seed.size() * 4);
        env_ = EnvReq{uint32_t(points), count, ax, kx, cx0, cx1,
                      s_->allocMailbox()};
        s_->curStream()->emit(Op::EnvelopeCols,
            PEnvelopeCols{uint32_t(points), count, outBuf, ax, kx,
                          cx0, cx1, W, env_.slot});
        return false;
    }
    bool supportsDashes() const noexcept override { return true; }
    void resetScratch() override {}
    bool inited() const noexcept override { return true; }
private:
    static float unord(uint32_t u) {
        float f;
        uint32_t b = (u & 0x80000000u) ? (u & 0x7fffffffu) : ~u;
        std::memcpy(&f, &b, 4);
        return f;
    }
    struct EnvReq {
        uint32_t buf = 0, count = 0;
        float ax = 0, kx = 0;
        int cx0 = 0, cx1 = 0;
        uint32_t slot = 0;
    } env_;
    OpGpuServices* s_;
};

// ═══ OpReduceRenderer (async — v1 returns nullopt) ═══════════════════

class OpReduceRenderer final : public pr::ReduceRenderer {
public:
    explicit OpReduceRenderer(OpGpuServices& s) : s_(&s) {}
    std::optional<pr::MinMax2D> reduceMinMax2D(GpuBuf buf,
                                         uint32_t count) override {
        // Emit the reduce with a fresh mailbox slot; the JS interpreter
        // computes it via WGSL and delivers through _vp_mailbox next
        // frame (§6). Meanwhile return the last delivered result for
        // this buffer — one frame of latency under streaming data, no
        // synchronous GPU→CPU stall.
        if (s_->curStream() && count) {
            uint32_t slot = s_->allocMailbox();
            s_->trackReduceSlot(slot, uint32_t(buf));
            PReduceMinMax p{uint32_t(buf), count, slot};
            s_->curStream()->emit(Op::ReduceMinMax, p);
        }
        if (auto* r = s_->reduceResult(uint32_t(buf))) return *r;
        return std::nullopt;   // first frame: caller falls back to CPU
    }
    bool ready() const noexcept override { return true; }
private:
    OpGpuServices* s_;
};

namespace op {
std::unique_ptr<render::primitives::GpuLineRenderer>
    makeGpuLine(OpGpuServices& s) {
    return std::make_unique<OpGpuLineRenderer>(s);
}
std::unique_ptr<render::primitives::ReduceRenderer>
    makeReduce(OpGpuServices& s) {
    return std::make_unique<OpReduceRenderer>(s);
}
} // namespace op

} // namespace volcano::web

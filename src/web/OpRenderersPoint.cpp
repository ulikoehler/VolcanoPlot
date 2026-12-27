// src/web/OpRenderersPoint.cpp — op-recording impl, point renderer
// (split from OpRenderers.cpp; see that file for spine/line/segment).
#include "OpGpuServices.hpp"
#include "OpCmd.hpp"
#include "OpPayloads.hpp"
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
#include "OpRenderersInternal.hpp"

namespace volcano::web {

using render::Cmd;
using render::GpuBuf;
using render::GpuTex;
using namespace plot;

// ═══ OpPointRenderer ═════════════════════════════════════════════════

class OpPointRenderer final : public render::primitives::PointRenderer {
public:
    explicit OpPointRenderer(OpGpuServices& s) : s_(&s) {}

    void upload(std::span<const Point2D> points,
                std::span<const Color> colors,
                std::span<const float> sizes) override {
        is3D_ = false;
        count_ = uint32_t(points.size());
        ensureBufs(count_);
        hasCol_ = !colors.empty(); hasSize_ = !sizes.empty();
        s_->writeBufferRaw(posBuf_, 0, points.data(), points.size_bytes());
        if (!colors.empty())
            s_->writeBufferRaw(colBuf_, 0, colors.data(),
                               colors.size_bytes());
        if (!sizes.empty())
            s_->writeBufferRaw(sizeBuf_, 0, sizes.data(),
                               sizes.size_bytes());
    }
    /// GPU projection3d offload: raw Point3D centers + vp.
    bool upload3DDevice(std::span<const Point3D> points,
                        std::span<const Color> colors,
                        std::span<const float> sizes,
                        const std::array<float, 16>& vp) override {
        is3D_ = true;
        for (int j = 0; j < 4; ++j)
            for (int i = 0; i < 4; ++i)
                vp_[j * 4 + i] = vp[i * 4 + j];   // row → column major
        count_ = uint32_t(points.size());
        ensureBufs3D(count_);
        hasCol_ = !colors.empty(); hasSize_ = !sizes.empty();
        s_->writeBufferRaw(posBuf_, 0, points.data(), points.size_bytes());
        if (!colors.empty())
            s_->writeBufferRaw(colBuf_, 0, colors.data(),
                               colors.size_bytes());
        if (!sizes.empty())
            s_->writeBufferRaw(sizeBuf_, 0, sizes.data(),
                               sizes.size_bytes());
        return true;
    }
    void updatePoints(std::span<const Point2D> points,
                      std::span<const Color> colors,
                      std::span<const float> sizes) override {
        if (points.size() > capacity_) { upload(points, colors, sizes); return; }
        is3D_ = false;
        count_ = uint32_t(points.size());
        hasCol_ = !colors.empty(); hasSize_ = !sizes.empty();
        s_->writeBufferRaw(posBuf_, 0, points.data(), points.size_bytes());
        if (!colors.empty())
            s_->writeBufferRaw(colBuf_, 0, colors.data(),
                               colors.size_bytes());
        if (!sizes.empty())
            s_->writeBufferRaw(sizeBuf_, 0, sizes.data(),
                               sizes.size_bytes());
    }
    void draw(Cmd& cmd, Rect2D rect, const Transform2D& t,
              uint32_t count,
              render::primitives::MarkerParams marker) const override {
        draw(cmd, rect, rect, t, count, marker);
    }
    void draw(Cmd& cmd, Rect2D viewport, Rect2D scissor,
              const Transform2D& t, uint32_t count,
              render::primitives::MarkerParams marker) const override {
        if (!posBuf_ || count == 0) return;
        if (is3D_) {
            PDraw3D p{};
            p.clip = clipF(scissor); p.view = clipF(viewport);
            std::copy(std::begin(vp_), std::end(vp_), p.vp);
            p.posBuf = posBuf_;
            p.colBuf = hasCol_ ? colBuf_ : 0;
            p.auxBuf = hasSize_ ? sizeBuf_ : 0;
            p.count = count;
            p.flags = (hasCol_ ? 1u : 0u) | (hasSize_ ? 2u : 0u);
            p.marker[0] = marker.code; p.marker[1] = marker.fill;
            p.marker[2] = marker.numsides; p.marker[3] = marker.angle;
            ops(cmd).emit(Op::DrawPoints3D, p);
            return;
        }
        PDrawPoints p{clipF(scissor), clipF(viewport),
                      makeTransformUBO(t, viewport, {}),
                      posBuf_, colBuf_, sizeBuf_, count,
                      (hasCol_ ? 1u : 0u) | (hasSize_ ? 2u : 0u),
                      {marker.code, marker.fill, marker.numsides,
                       marker.angle}};
        ops(cmd).emit(Op::DrawPoints, p);
    }
    GpuBuf pointBuffer() const noexcept override { return posBuf_; }
    uint32_t pointCount() const noexcept override { return count_; }
    bool hasData() const noexcept override { return posBuf_ != 0; }
    void resetScratch() override {}
private:
    void ensureBufs(uint32_t n) {
        if (n <= capacity_) return;
        if (posBuf_) { s_->releaseBuffer(posBuf_);
                       s_->releaseBuffer(colBuf_);
                       s_->releaseBuffer(sizeBuf_); }
        cap3D_ = 0;
        posBuf_ = s_->createBufferRaw(uint64_t(n) * 8 + 16, 1|2);
        colBuf_ = s_->createBufferRaw(uint64_t(n) * 16 + 16, 1|2);
        sizeBuf_ = s_->createBufferRaw(uint64_t(n) * 4 + 16, 1|2);
        capacity_ = n;
    }
    /// Point3D records are 12 B — grow the position buffer when needed.
    void ensureBufs3D(uint32_t n) {
        if (n <= cap3D_) return;
        if (posBuf_) { s_->releaseBuffer(posBuf_);
                       s_->releaseBuffer(colBuf_);
                       s_->releaseBuffer(sizeBuf_);
                       posBuf_ = colBuf_ = sizeBuf_ = 0;
                       capacity_ = 0; }
        posBuf_ = s_->createBufferRaw(uint64_t(n) * 12 + 16, 1|2);
        colBuf_ = s_->createBufferRaw(uint64_t(n) * 16 + 16, 1|2);
        sizeBuf_ = s_->createBufferRaw(uint64_t(n) * 4 + 16, 1|2);
        cap3D_ = n;
    }
    OpGpuServices* s_;
    uint32_t posBuf_ = 0, colBuf_ = 0, sizeBuf_ = 0;
    uint32_t count_ = 0, capacity_ = 0, cap3D_ = 0;
    bool hasCol_ = false, hasSize_ = false;
    bool is3D_ = false;
    float vp_[16] = {};
};

namespace op {
std::unique_ptr<render::primitives::PointRenderer>
    makePoint(OpGpuServices& s) {
    return std::make_unique<OpPointRenderer>(s);
}
} // namespace op

} // namespace volcano::web

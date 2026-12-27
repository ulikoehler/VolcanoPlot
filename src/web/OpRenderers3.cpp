// src/web/OpRenderers3.cpp — op-recording impls, part 3
// (heatmap, surface, instanced, gpuline, reduce, eval, kde, grid3d, text)
// (split: GpuLine/Reduce in OpRenderers3Gpu.cpp, Eval/Kde in OpRenderers3Eval.cpp)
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

// ═══ OpHeatmapRenderer ═══════════════════════════════════════════════

class OpHeatmapRenderer final : public pr::HeatmapRenderer {
public:
    explicit OpHeatmapRenderer(OpGpuServices& s) : s_(&s) {}

    void upload(const Grid2D& grid, const Colormap& cmap,
                bool nanTransparent) override {
        nanTransparent_ = nanTransparent;
        w_ = grid.width; h_ = grid.height;
        rgbaMode_ = !grid.rgba.empty();
        xRange_ = grid.xRange; yRange_ = grid.yRange;
        valueRange_ = grid.valueRange;
        originLower_ = grid.origin == "lower";

        // Grid texture: rgba8 or r32float.
        if (gridTex_) s_->releaseTexture(gridTex_);
        gridTex_ = s_->createTextureRaw(w_, h_, rgbaMode_ ? 1 : 2);
        if (rgbaMode_)
            s_->writeTextureRaw(gridTex_, 0, 0, w_, h_,
                                grid.rgba.data(), grid.rgba.size() * 4);
        else
            s_->writeTextureRaw(gridTex_, 0, 0, w_, h_,
                                grid.values.data(),
                                grid.values.size() * 4);

        // Colormap LUT (256×1 rgba8) — same lookup as the Vulkan impl.
        if (cmapTex_) s_->releaseTexture(cmapTex_);
        cmapTex_ = s_->createTextureRaw(256, 1, 1);
        std::vector<uint8_t> lut(256 * 4);
        for (uint32_t i = 0; i < 256; ++i) {
            auto c = cmap.sample(i / 255.0f);
            lut[i*4+0] = uint8_t(c.r * 255);
            lut[i*4+1] = uint8_t(c.g * 255);
            lut[i*4+2] = uint8_t(c.b * 255);
            lut[i*4+3] = uint8_t(c.a * 255);
        }
        s_->writeTextureRaw(cmapTex_, 0, 0, 256, 1, lut.data(), lut.size());
    }
    void draw(Cmd& cmd, Rect2D rect, const Transform2D& t) const override {
        if (!gridTex_) return;
        PDrawImage p{clipF(rect), makeTransformUBO(t, rect, {}),
                     gridTex_, cmapTex_,
                     {float(rgbaMode_), float(originLower_),
                      float(nanTransparent_),
                      valueRange_.min, valueRange_.max,
                      xRange_.min, yRange_.min, float(w_)}};
        // valueRange/gridRange detail — interpreter packs remaining
        // fields from TexParams; keep payload compact here.
        (void)p;
        ops(cmd).emit(Op::DrawImage, p);
    }
private:
    OpGpuServices* s_;
    uint32_t gridTex_ = 0, cmapTex_ = 0;
    uint32_t w_ = 0, h_ = 0;
    bool rgbaMode_ = false, originLower_ = false, nanTransparent_ = false;
    Range xRange_{}, yRange_{}, valueRange_{};
};

// ═══ OpSurfaceRenderer — CPU grid tessellation → DrawSurface op ═════
// Same vertex/index construction as SurfaceRendererVk::upload; the VP
// matrix and shading parameters travel in the op payload.

class OpSurfaceRenderer final : public pr::SurfaceRenderer {
public:
    explicit OpSurfaceRenderer(OpGpuServices& s) : s_(&s) {}
    void upload(const Grid2D& grid) override {
        if (grid.width < 2 || grid.height < 2) { indexCount_ = 0; return; }
        // Vertex-pull offload: upload the flat z grid only — the VS
        // derives positions/topology from vertex_index (no CPU vertex
        // or index expansion, ~7× less upload bandwidth).
        if (render::OffloadConfig::allowGpu(
                render::OffloadConfig::global().surfacemesh)) {
            pullGrid_ = true;
            gridW_ = grid.width; gridH_ = grid.height;
            if (vertBuf_) s_->releaseBuffer(vertBuf_);
            if (idxBuf_) { s_->releaseBuffer(idxBuf_); idxBuf_ = 0; }
            vertBuf_ = s_->createBufferRaw(grid.values.size() * 4 + 16,
                                         1|2);
            s_->writeBufferRaw(vertBuf_, 0, grid.values.data(),
                               grid.values.size() * 4);
            indexCount_ = 0;
            valueMin_ = grid.valueRange.min;
            valueMax_ = grid.valueRange.max;
            xRange_ = grid.xRange; yRange_ = grid.yRange;
            return;
        }
        pullGrid_ = false;
        std::vector<Point3D> verts(grid.width * grid.height);
        const float xMin = grid.xRange.min, xMax = grid.xRange.max;
        const float yMin = grid.yRange.min, yMax = grid.yRange.max;
        for (uint32_t j = 0; j < grid.height; ++j)
            for (uint32_t i = 0; i < grid.width; ++i) {
                float x = xMin + float(i) / float(grid.width - 1)
                                * (xMax - xMin);
                float y = yMin + float(j) / float(grid.height - 1)
                                * (yMax - yMin);
                verts[j * grid.width + i] = {x, y,
                                             grid.values[j * grid.width + i]};
            }
        std::vector<uint32_t> indices;
        indices.reserve((grid.width - 1) * (grid.height - 1) * 6);
        for (uint32_t j = 0; j < grid.height - 1; ++j)
            for (uint32_t i = 0; i < grid.width - 1; ++i) {
                uint32_t a = j * grid.width + i;
                uint32_t b = a + 1, c = a + grid.width, d = c + 1;
                indices.insert(indices.end(), {a, c, b, b, c, d});
            }
        indexCount_ = uint32_t(indices.size());
        if (vertBuf_) s_->releaseBuffer(vertBuf_);
        if (idxBuf_) s_->releaseBuffer(idxBuf_);
        vertBuf_ = s_->createBufferRaw(verts.size() * 12 + 16, 1|2);
        idxBuf_ = s_->createBufferRaw(indices.size() * 4 + 16, 4|2);
        s_->writeBufferRaw(vertBuf_, 0, verts.data(), verts.size() * 12);
        s_->writeBufferRaw(idxBuf_, 0, indices.data(), indices.size() * 4);
        valueMin_ = grid.valueRange.min; valueMax_ = grid.valueRange.max;
        xRange_ = grid.xRange; yRange_ = grid.yRange;
    }
    void draw(Cmd& cmd, Rect2D rect, const Camera3D& camera, bool shade,
              float lightAzdeg, float lightAltdeg) const override {
        if (!pullGrid_ && !indexCount_) return;
        PDrawSurface p{};
        p.clip = clipF(rect);
        const auto vp = camera.viewProjection();
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                p.vp[j * 4 + i] = vp[i * 4 + j];   // row → column major
        p.gridRange[0] = xRange_.min; p.gridRange[1] = xRange_.max;
        p.gridRange[2] = yRange_.min; p.gridRange[3] = yRange_.max;
        const float az = lightAzdeg * 3.14159265f / 180.0f;
        const float al = lightAltdeg * 3.14159265f / 180.0f;
        p.light[0] = std::cos(al) * std::cos(az);
        p.light[1] = std::cos(al) * std::sin(az);
        p.light[2] = std::sin(al);
        p.light[3] = shade ? 1.0f : 0.0f;
        p.valueMin = valueMin_; p.valueMax = valueMax_;
        p.vertBuf = vertBuf_; p.idxBuf = idxBuf_;
        p.indexCount = pullGrid_
            ? (gridW_ - 1) * (gridH_ - 1) * 6 : indexCount_;
        p.gridW = pullGrid_ ? gridW_ : 0;
        p.gridH = pullGrid_ ? gridH_ : 0;
        ops(cmd).emit(Op::DrawSurface, p);
    }
private:
    OpGpuServices* s_;
    uint32_t vertBuf_ = 0, idxBuf_ = 0, indexCount_ = 0;
    uint32_t gridW_ = 0, gridH_ = 0;
    bool pullGrid_ = false;
    float valueMin_ = 0, valueMax_ = 1;
    Range xRange_{0, 1}, yRange_{0, 1};
};

// ═══ OpInstancedPathRenderer ═════════════════════════════════════════

class OpInstancedPathRenderer final : public pr::InstancedPathRenderer {
public:
    explicit OpInstancedPathRenderer(OpGpuServices& s) : s_(&s) {}

    bool inited() const noexcept override { return true; }
    uint32_t templateVertCount() const noexcept override {
        return tplVerts_;
    }
    void setTemplate(std::span<const Point2D> triVerts) override {
        tpl_.assign(triVerts.begin(), triVerts.end());
        tplVerts_ = uint32_t(tpl_.size());
    }
    void drawInstanced(Cmd& cmd, Rect2D clip, Extent2D res,
                       std::span<const pr::PathInstance> instances) override {
        if (tpl_.empty() || instances.empty()) return;
        TransformUBO ubo{};
        ubo.rectW = float(res.width); ubo.rectH = float(res.height);
        PDrawInstanced p{clipF(clip),
                         ops(cmd).arenaCopy(
                             std::span<const Point2D>{tpl_}),
                         ops(cmd).arenaCopy(instances), ubo};
        ops(cmd).emit(Op::DrawInstanced, p);
    }
    void resetScratch() override {}
private:
    OpGpuServices* s_;
    std::vector<Point2D> tpl_;
    uint32_t tplVerts_ = 0;
};

namespace op {
std::unique_ptr<render::primitives::HeatmapRenderer>
    makeHeatmap(OpGpuServices& s) {
    return std::make_unique<OpHeatmapRenderer>(s);
}
std::unique_ptr<render::primitives::SurfaceRenderer>
    makeSurface(OpGpuServices& s) {
    return std::make_unique<OpSurfaceRenderer>(s);
}
std::unique_ptr<render::primitives::InstancedPathRenderer>
    makeInstancedPath(OpGpuServices& s) {
    return std::make_unique<OpInstancedPathRenderer>(s);
}
} // namespace op

} // namespace volcano::web

// src/render/VulkanGpuServicesTess.cpp — VulkanGpuServices pcmTessellate
#include "VulkanGpuServices.hpp"
#include "VkFactory.hpp"
#include <volcano/render/primitives/SpineRenderer.hpp>
#include <volcano/render/primitives/PointRenderer.hpp>
#include <volcano/render/primitives/LineRenderer.hpp>
#include <volcano/render/primitives/LineSegmentRenderer.hpp>
#include <volcano/render/primitives/FillRenderer.hpp>
#include <volcano/render/primitives/EnvelopeRenderer.hpp>
#include <volcano/render/primitives/BarRenderer.hpp>
#include <volcano/render/primitives/PieRenderer.hpp>
#include <volcano/render/primitives/HeatmapRenderer.hpp>
#include <volcano/render/primitives/SurfaceRenderer.hpp>
#include <volcano/render/primitives/InstancedPathRenderer.hpp>
#include <volcano/render/primitives/GpuLineRenderer.hpp>
#include <volcano/render/primitives/ReduceRenderer.hpp>
#include <volcano/render/primitives/EvalRenderer.hpp>
#include <volcano/render/primitives/KdeEvalRenderer.hpp>
#include <volcano/render/Grid3DRenderer.hpp>

#include <volcano/core/ShaderModule.hpp>
#include <volcano/plot/Types.hpp>
#include <volcano/text/TextRenderer.hpp>

#include <algorithm>
#include <filesystem>
#include <cstring>
#include <stdexcept>
#include <unordered_map>

#include "VulkanGpuServicesInternal.hpp"

namespace volcano::render {

namespace {
constexpr const char* kPcmTessGlsl = R"GLSL(
#version 460
layout(local_size_x = 256) in;

layout(set = 0, binding = 0) readonly buffer Xs { float v[]; } xs;
layout(set = 0, binding = 1) readonly buffer Ys { float v[]; } ys;
// Per-cell normalized t (flat shading) or per-corner t (gouraud).
layout(set = 0, binding = 2) readonly buffer Ts { float v[]; } ts;
// Colormap LUT: [0..255] = t∈[0,1], 256 = under, 257 = over, 258 = bad.
layout(set = 0, binding = 3) readonly buffer Lut { vec4 c[]; } lut;
layout(set = 0, binding = 4) writeonly buffer Pos { vec2 v[]; } pos;
layout(set = 0, binding = 5) writeonly buffer Col { vec4 v[]; } col;

layout(push_constant) uniform PC {
    uint nCols;   // cells per row (flat) or corner count (gouraud)
    uint nRows;
    uint gouraud;
    uint flags;   // bit0 = cmap.bad set, bit1 = skipNaN
} pc;

vec4 colorOf(float t) {
    if (isnan(t)) return lut.c[258];
    if (t < 0.0)  return lut.c[256];
    if (t > 1.0)  return lut.c[257];
    return lut.c[uint(t * 255.0 + 0.5)];
}

void main() {
    uint cell = gl_GlobalInvocationID.x;
    if (pc.gouraud == 0u) {
        if (cell >= pc.nCols * pc.nRows) return;
        uint i = cell % pc.nCols, j = cell / pc.nCols;
        vec4 c = colorOf(ts.v[cell]);
        vec2 bl = vec2(xs.v[i],   ys.v[j]);
        vec2 br = vec2(xs.v[i+1], ys.v[j]);
        vec2 ur = vec2(xs.v[i+1], ys.v[j+1]);
        vec2 ul = vec2(xs.v[i],   ys.v[j+1]);
        uint v = cell * 6u;
        pos.v[v]    = bl; pos.v[v+1u] = br; pos.v[v+2u] = ul;
        pos.v[v+3u] = br; pos.v[v+4u] = ur; pos.v[v+5u] = ul;
        for (uint k = 0u; k < 6u; ++k) col.v[v + k] = c;
    } else {
        // Gouraud: (nCols-1)*(nRows-1) quads, 4 tris meeting at the
        // averaged center vertex (mpl _convert_mesh_to_triangles).
        uint qw = pc.nCols - 1u;
        if (cell >= qw * (pc.nRows - 1u)) return;
        uint i = cell % qw, j = cell / qw;
        float ta = ts.v[j*pc.nCols + i],       tb = ts.v[j*pc.nCols + i+1];
        float tc = ts.v[(j+1u)*pc.nCols + i+1u], td = ts.v[(j+1u)*pc.nCols + i];
        vec4 ca = colorOf(ta), cb = colorOf(tb);
        vec4 cc = colorOf(tc), cd = colorOf(td);
        // mpl drops the quad if any corner is masked and no bad color.
        if ((pc.flags & 3u) == 2u && (isnan(ta) || isnan(tb) || isnan(tc) || isnan(td))) {
            ca = cb = cc = cd = vec4(0.0);
        }
        vec4 cCtr = (ca + cb + cc + cd) * 0.25;
        vec2 pa = vec2(xs.v[i],   ys.v[j]);
        vec2 pb = vec2(xs.v[i+1], ys.v[j]);
        vec2 pq = vec2(xs.v[i+1], ys.v[j+1]);
        vec2 pd = vec2(xs.v[i],   ys.v[j+1]);
        vec2 pCtr = (pa + pb + pq + pd) * 0.25;
        uint v = cell * 12u;
        vec2 pts[12] = vec2[12](pa, pb, pCtr, pb, pq, pCtr,
                                pq, pd, pCtr, pd, pa, pCtr);
        vec4 cls[12] = vec4[12](ca, cb, cCtr, cb, cc, cCtr,
                                cc, cd, cCtr, cd, ca, cCtr);
        for (uint k = 0u; k < 12u; ++k) {
            pos.v[v + k] = pts[k];
            col.v[v + k] = cls[k];
        }
    }
}
)GLSL";

// Process-lifetime: the Unique* members would call vkDestroy* during
// static teardown — after the device (and possibly the driver) is
// already gone. Leaking three small pipeline objects is the standard
// fix for GPU globals that outlive the context.
ComputePipe* pcmPipe_   = new ComputePipe();

} // namespace

bool VulkanGpuServices::pcmTessellate(
        std::span<const float> x, std::span<const float> y,
        std::span<const float> t, std::span<const plot::Color> lut,
        uint32_t nCols, uint32_t nRows, bool gouraud,
        uint32_t flags, GpuBuf& posOut, GpuBuf& colOut) {
    const vk::Device dev = device();
    const uint32_t cells = gouraud ? (nCols - 1) * (nRows - 1)
                                   : nCols * nRows;
    const uint32_t vertsPerCell = gouraud ? 12 : 6;
    const uint64_t nVerts = uint64_t(cells) * vertsPerCell;
    if (cells == 0 || nVerts > (1ull << 31)) return false;
    if (!pcmPipe_->build(dev, kPcmTessGlsl, 6, 16)) return false;

    auto mkStorage = [&](const void* data, size_t bytes) {
        core::BufferDesc d{};
        d.size = bytes;
        d.usage = core::BufferUsage::Storage;
        core::Buffer buf(allocator(), d);
        buf.upload(dev, graphicsQueue(), graphicsPool(),
                   std::span{static_cast<const std::byte*>(data), bytes});
        return buf;
    };
    core::Buffer xBuf = mkStorage(x.data(), x.size_bytes());
    core::Buffer yBuf = mkStorage(y.data(), y.size_bytes());
    core::Buffer tBuf = mkStorage(t.data(), t.size_bytes());
    core::Buffer lutBuf = mkStorage(lut.data(),
                                    lut.size() * sizeof(plot::Color));

    core::BufferDesc pdesc{};
    pdesc.size = nVerts * sizeof(plot::Point2D);
    pdesc.usage = core::BufferUsage::VertexStorage;
    core::Buffer posBuf(allocator(), pdesc);
    core::BufferDesc cdesc{};
    cdesc.size = nVerts * sizeof(plot::Color);
    cdesc.usage = core::BufferUsage::VertexStorage;
    core::Buffer colBuf(allocator(), cdesc);

    vk::DescriptorPoolSize ps{};
    ps.setType(vk::DescriptorType::eStorageBuffer).setDescriptorCount(6);
    core::DescriptorPool descPool(dev, {ps}, 1);
    vk::DescriptorSet dset = descPool.allocate(pcmPipe_->descLayout.get());

    vk::DescriptorBufferInfo infos[6];
    std::array<std::pair<vk::Buffer, vk::DeviceSize>, 6> bufs{{
        {xBuf.handle(), xBuf.size()}, {yBuf.handle(), yBuf.size()},
        {tBuf.handle(), tBuf.size()}, {lutBuf.handle(), lutBuf.size()},
        {posBuf.handle(), posBuf.size()}, {colBuf.handle(), colBuf.size()}}};
    vk::WriteDescriptorSet writes[6];
    for (uint32_t b = 0; b < 6; ++b) {
        infos[b].setBuffer(bufs[b].first).setOffset(0).setRange(bufs[b].second);
        writes[b].setDstSet(dset).setDstBinding(b)
            .setDescriptorType(vk::DescriptorType::eStorageBuffer)
            .setBufferInfo(infos[b]);
    }
    dev.updateDescriptorSets(writes, {});

    {
        core::OneTimeCommands cmd(dev, graphicsPool(), graphicsQueue());
        auto c = cmd.handle();
        c.bindPipeline(vk::PipelineBindPoint::eCompute,
                       pcmPipe_->pipe.get());
        c.bindDescriptorSets(vk::PipelineBindPoint::eCompute,
                             pcmPipe_->pipeLayout.get(), 0, dset, {});
        uint32_t pcv[4] = {nCols, nRows, gouraud ? 1u : 0u, flags};
        c.pushConstants(pcmPipe_->pipeLayout.get(),
                        vk::ShaderStageFlagBits::eCompute, 0, 16, pcv);
        c.dispatch((cells + 255) / 256, 1, 1);
        vk::BufferMemoryBarrier barriers[2];
        for (uint32_t b = 0; b < 2; ++b) {
            barriers[b].setSrcAccessMask(vk::AccessFlagBits::eShaderWrite)
                .setDstAccessMask(vk::AccessFlagBits::eVertexAttributeRead)
                .setBuffer(bufs[4 + b].first).setOffset(0)
                .setSize(bufs[4 + b].second);
        }
        c.pipelineBarrier(vk::PipelineStageFlagBits::eComputeShader,
                          vk::PipelineStageFlagBits::eVertexInput,
                          {}, {}, barriers, {});
    }

    posOut = adoptBuffer(std::move(posBuf));
    colOut = adoptBuffer(std::move(colBuf));
    return true;
}

} // namespace volcano::render

// volcano/render/primitives/GpuLineRendererTess.cpp — GPU polyline tessellation
#include "volcano/render/primitives/GpuLineRenderer.hpp"
#include "../VkFactory.hpp"
#include "../VulkanGpuServices.hpp"

#include <volcano/core/CommandBuffer.hpp>
#include <volcano/core/DescriptorPool.hpp>
#include <volcano/core/PipelineCache.hpp>
#include <volcano/core/ShaderModule.hpp>

#include <cstring>
#include <mutex>

#include "GpuLineRendererInternal.hpp"

namespace volcano::render::primitives {

void GpuLineRendererVk::ensureIn(size_t points) {
    if (inOff_ + points <= inBuf_.size() / sizeof(float) / 2) return;
    retiredIn_.push_back(std::move(inBuf_));
    size_t cap = std::max<size_t>(points + inOff_, 4096) * 2;
    // Don't grow past the device allocation limit — chunking keeps the
    // requirement bounded; use an exact fit for huge calls.
    if (vk::DeviceSize(cap * sizeof(float) * 2) > kMaxBufferBytes)
        cap = points + inOff_;
    core::BufferDesc d{};
    d.size = cap * sizeof(float) * 2;
    d.usage = core::BufferUsage::Storage;
    d.hostVisible = true;
    inBuf_ = core::Buffer(allocator_, d);
    rebind();
}

void GpuLineRendererVk::ensureOut(size_t verts) {
    if (outOff_ + verts <= outBuf_.size() / (sizeof(float) * 6)) return;
    retiredOut_.push_back(std::move(outBuf_));
    size_t cap = std::max<size_t>(verts + outOff_, 16384) * 2;
    if (vk::DeviceSize(cap * sizeof(float) * 6) > kMaxBufferBytes)
        cap = verts + outOff_;
    core::BufferDesc d{};
    d.size = cap * sizeof(float) * 6;
    d.usage = core::BufferUsage::VertexStorage;
    outBuf_ = core::Buffer(allocator_, d);
    rebind();
}

void GpuLineRendererVk::rebind() {
    if (!inBuf_.handle() || !outBuf_.handle()) return;
    vk::DescriptorBufferInfo infos[2];
    infos[0].setBuffer(inBuf_.handle()).setOffset(0).setRange(inBuf_.size());
    infos[1].setBuffer(outBuf_.handle()).setOffset(0).setRange(outBuf_.size());
    vk::WriteDescriptorSet writes[2];
    for (uint32_t b = 0; b < 2; ++b)
        writes[b].setDstSet(dset_).setDstBinding(b)
            .setDescriptorType(vk::DescriptorType::eStorageBuffer)
            .setBufferInfo(infos[b]);
    device_.updateDescriptorSets(writes, {});
}

std::vector<GpuLineRendererVk::Mesh>
GpuLineRendererVk::tessellate(Cmd& cmdRef,
                            std::span<const plot::Point2D> px,
                            const plot::StrokeParams& sp,
                            plot::Color color) {
    const vk::CommandBuffer cmd = vkCmd(cmdRef);
    std::vector<Mesh> out;
    if (px.size() < 2) return out;
    // Huge inputs are split so each chunk's output stays under the
    // device single-allocation limit. Chunks share ONE boundary point
    // (px[e]) so the bridging segment is drawn exactly once — by the
    // left chunk — while the seam point gets caps instead of a join
    // wedge (invisible at these densities). Non-finite boundaries are
    // harmless: segments touching a NaN are dropped either way.
    size_t b = 0;
    const size_t last = px.size() - 1;
    while (b < last) {
        size_t e = std::min(last, b + kMaxChunkPoints - 1);
        out.push_back(tessellateChunk(cmd, px.subspan(b, e - b + 1),
                                      sp, color));
        b = e;
    }
    return out;
}

GpuLineRendererVk::Mesh
GpuLineRendererVk::tessellateChunk(vk::CommandBuffer cmd,
                                 std::span<const plot::Point2D> px,
                                 const plot::StrokeParams& sp,
                                 plot::Color color) {
    const uint32_t n = uint32_t(px.size());
    if (n < 2) return {};
    const uint32_t nSeg = n - 1;
    const size_t outVerts = size_t(nSeg) * kSegVerts + size_t(n) * kJoinVerts;

    ensureIn(n);
    ensureOut(outVerts);

    // Upload points into the host-visible input buffer at the bump offset.
    auto* dst = static_cast<char*>(inBuf_.mappedData()) +
                inOff_ * 2 * sizeof(float);
    std::memcpy(dst, px.data(), n * sizeof(plot::Point2D));

    struct PC {
        uint32_t n, nSeg;
        float hwidth;
        uint32_t join, cap;
        float miterLimit;
        uint32_t inBase, outBase;
        float r, g, b, a;
    } pc{n, nSeg, sp.width * 0.5f,
         uint32_t(sp.join), uint32_t(sp.cap), sp.miterLimit,
         uint32_t(inOff_), uint32_t(outOff_),
         color.r, color.g, color.b, color.a};

    cmd.bindPipeline(vk::PipelineBindPoint::eCompute, pipe_.get());
    cmd.bindDescriptorSets(vk::PipelineBindPoint::eCompute,
                           pipeLayout_.get(), 0, dset_, {});
    cmd.pushConstants(pipeLayout_.get(), vk::ShaderStageFlagBits::eCompute,
                      0, sizeof(PC), &pc);
    cmd.dispatch((n + nSeg + 255) / 256, 1, 1);

    vk::BufferMemoryBarrier bar{};
    bar.setSrcAccessMask(vk::AccessFlagBits::eShaderWrite)
       .setDstAccessMask(vk::AccessFlagBits::eVertexAttributeRead)
       .setBuffer(outBuf_.handle()).setOffset(0).setSize(outBuf_.size());
    cmd.pipelineBarrier(vk::PipelineStageFlagBits::eComputeShader,
                        vk::PipelineStageFlagBits::eVertexInput,
                        {}, {}, bar, {});

    Mesh m;
    m.buffer = GpuBuf(VkBuffer(outBuf_.handle()));
    m.firstVertex = uint32_t(outOff_);
    m.vertexCount = uint32_t(outVerts);
    inOff_ += n;
    outOff_ += outVerts;
    return m;
}

} // namespace volcano::render::primitives

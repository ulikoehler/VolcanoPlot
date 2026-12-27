// src/render/VulkanGpuServicesCompute.cpp — VulkanGpuServices bespoke compute (histBin / kde1d)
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
constexpr const char* kHistGlsl = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Src  { float v[]; } src;
layout(set = 0, binding = 1) buffer Bins { uint b[]; } dst;
layout(push_constant) uniform PC {
    uint n; uint nbins; float e0; float invW;
} pc;
shared uint sbins[1024];
void main() {
    uint lid = gl_LocalInvocationIndex;
    bool useShared = pc.nbins <= 1024u;
    if (useShared)
        for (uint i = lid; i < pc.nbins; i += 256u) sbins[i] = 0u;
    barrier();
    uint total = gl_NumWorkGroups.x * 256u;
    for (uint i = gl_GlobalInvocationID.x; i < pc.n; i += total) {
        float s = src.v[i];
        if (isnan(s) || isinf(s)) continue;
        if (s < pc.e0 || s > pc.e0 + float(pc.nbins) / pc.invW) continue;
        uint idx = uint((s - pc.e0) * pc.invW);
        if (idx >= pc.nbins) idx = pc.nbins - 1u;
        if (useShared) atomicAdd(sbins[idx], 1u);
        else           atomicAdd(dst.b[idx], 1u);
    }
    if (useShared) {
        barrier();
        for (uint i = lid; i < pc.nbins; i += 256u)
            if (sbins[i] > 0u) atomicAdd(dst.b[i], sbins[i]);
    }
}
)GLSL";

constexpr const char* kKde1dGlsl = R"GLSL(
#version 450
layout(local_size_x = 256) in;
layout(set = 0, binding = 0) readonly buffer Src { float v[]; } src;
layout(set = 0, binding = 1) writeonly buffer Dst { float d[]; } dst;
layout(push_constant) uniform PC {
    uint ns;    // sample count
    uint ne;    // evaluation points
    float lo;   // first evaluation x
    float step; // evaluation spacing
    float bw;   // bandwidth
} pc;
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= pc.ne) return;
    float y = pc.lo + float(i) * pc.step;
    float sum = 0.0;
    for (uint s = 0u; s < pc.ns; ++s) {
        float t = (y - src.v[s]) / pc.bw;
        sum += exp(-0.5 * t * t) * 0.39894228;
    }
    dst.d[i] = sum / (float(pc.ns) * pc.bw);
}
)GLSL";

// Process-lifetime: the Unique* members would call vkDestroy* during
// static teardown — after the device (and possibly the driver) is
// already gone. Leaking three small pipeline objects is the standard
// fix for GPU globals that outlive the context.
ComputePipe* histPipe_  = new ComputePipe();
ComputePipe* kde1dPipe_ = new ComputePipe();

} // namespace

// ── Bespoke compute ─────────────────────────────────────────────────

std::optional<std::vector<uint32_t>>
VulkanGpuServices::histBin(std::span<const float> data, uint32_t nBins,
                           float e0, float invW) {
    const vk::Device dev = device();
    if (data.empty() || nBins == 0 || !histPipe_->build(dev, kHistGlsl, 2, 16))
        return std::nullopt;

    core::BufferDesc inDesc{};
    inDesc.size = data.size_bytes();
    inDesc.usage = core::BufferUsage::Storage;
    inDesc.hostVisible = true;
    core::Buffer inBuf(allocator(), inDesc);
    std::memcpy(inBuf.mappedData(), data.data(), data.size_bytes());

    const vk::DeviceSize binsBytes = vk::DeviceSize(nBins) * 4;
    core::BufferDesc binDesc{};
    binDesc.size = binsBytes;
    binDesc.usage = core::BufferUsage::Storage;
    binDesc.hostVisible = true;
    core::Buffer binBuf(allocator(), binDesc);

    vk::DescriptorPoolSize ps{};
    ps.setType(vk::DescriptorType::eStorageBuffer).setDescriptorCount(2);
    core::DescriptorPool onePool(dev, {ps}, 1);
    vk::DescriptorSet set = onePool.allocate(histPipe_->descLayout.get());
    vk::DescriptorBufferInfo ii{}, oi{};
    ii.setBuffer(inBuf.handle()).setOffset(0).setRange(inDesc.size);
    oi.setBuffer(binBuf.handle()).setOffset(0).setRange(binsBytes);
    vk::WriteDescriptorSet w[2];
    w[0].setDstSet(set).setDstBinding(0)
        .setDescriptorType(vk::DescriptorType::eStorageBuffer)
        .setBufferInfo(ii);
    w[1].setDstSet(set).setDstBinding(1)
        .setDescriptorType(vk::DescriptorType::eStorageBuffer)
        .setBufferInfo(oi);
    dev.updateDescriptorSets(w, {});

    {
        core::OneTimeCommands cmd(dev, graphicsPool(), graphicsQueue());
        cmd.handle().fillBuffer(binBuf.handle(), 0, binsBytes, 0);
        vk::MemoryBarrier2 bar{};
        bar.setSrcStageMask(vk::PipelineStageFlagBits2::eTransfer)
           .setSrcAccessMask(vk::AccessFlagBits2::eTransferWrite)
           .setDstStageMask(vk::PipelineStageFlagBits2::eComputeShader)
           .setDstAccessMask(vk::AccessFlagBits2::eShaderRead |
                             vk::AccessFlagBits2::eShaderWrite);
        vk::DependencyInfo dep{};
        dep.setMemoryBarriers(bar);
        cmd.handle().pipelineBarrier2(dep);
        cmd.handle().bindPipeline(vk::PipelineBindPoint::eCompute,
                                  histPipe_->pipe.get());
        cmd.handle().bindDescriptorSets(vk::PipelineBindPoint::eCompute,
                                        histPipe_->pipeLayout.get(), 0,
                                        set, {});
        struct { uint32_t n, nbins; float e0, invW; } pcv{
            uint32_t(data.size()), nBins, e0, invW};
        cmd.handle().pushConstants(histPipe_->pipeLayout.get(),
                                   vk::ShaderStageFlagBits::eCompute, 0,
                                   16, &pcv);
        uint32_t threads = uint32_t(std::min<size_t>(
            data.size(), size_t(64) * 1024));
        cmd.handle().dispatch((threads + 255) / 256, 1, 1);
    }
    binBuf.invalidate();
    std::vector<uint32_t> out(nBins);
    std::memcpy(out.data(), binBuf.mappedData(), binsBytes);
    return out;
}

std::optional<std::vector<float>>
VulkanGpuServices::kde1d(std::span<const float> data, float lo,
                        float step, float bw, uint32_t n) {
    const vk::Device dev = device();
    if (data.empty() || n == 0 || !kde1dPipe_->build(dev, kKde1dGlsl, 2, 20))
        return std::nullopt;

    core::BufferDesc sd{};
    sd.size = data.size_bytes();
    sd.usage = core::BufferUsage::Storage;
    sd.hostVisible = true;
    core::Buffer srcBuf(allocator(), sd);
    std::memcpy(srcBuf.mappedData(), data.data(), sd.size);

    core::BufferDesc dd{};
    dd.size = size_t(n) * 4;
    dd.usage = core::BufferUsage::Storage;
    dd.hostVisible = true;
    dd.hostCached = true;
    core::Buffer dstBuf(allocator(), dd);

    vk::DescriptorPoolSize ps{};
    ps.setType(vk::DescriptorType::eStorageBuffer).setDescriptorCount(2);
    core::DescriptorPool onePool(dev, {ps}, 1);
    vk::DescriptorSet set = onePool.allocate(kde1dPipe_->descLayout.get());
    vk::DescriptorBufferInfo ii{}, oi{};
    ii.setBuffer(srcBuf.handle()).setOffset(0).setRange(sd.size);
    oi.setBuffer(dstBuf.handle()).setOffset(0).setRange(dd.size);
    vk::WriteDescriptorSet w[2];
    w[0].setDstSet(set).setDstBinding(0)
        .setDescriptorType(vk::DescriptorType::eStorageBuffer)
        .setBufferInfo(ii);
    w[1].setDstSet(set).setDstBinding(1)
        .setDescriptorType(vk::DescriptorType::eStorageBuffer)
        .setBufferInfo(oi);
    dev.updateDescriptorSets(w, {});

    {
        core::OneTimeCommands cmd(dev, graphicsPool(), graphicsQueue());
        cmd.handle().bindPipeline(vk::PipelineBindPoint::eCompute,
                                  kde1dPipe_->pipe.get());
        cmd.handle().bindDescriptorSets(vk::PipelineBindPoint::eCompute,
                                        kde1dPipe_->pipeLayout.get(), 0,
                                        set, {});
        struct { uint32_t ns, ne; float lo, step, bw; } pcv{
            uint32_t(data.size()), n, lo, step, bw};
        cmd.handle().pushConstants(kde1dPipe_->pipeLayout.get(),
                                   vk::ShaderStageFlagBits::eCompute, 0,
                                   20, &pcv);
        cmd.handle().dispatch((n + 255) / 256, 1, 1);
    }
    dstBuf.invalidate();
    std::vector<float> out(n);
    std::memcpy(out.data(), dstBuf.mappedData(), dd.size);
    return out;
}

} // namespace volcano::render

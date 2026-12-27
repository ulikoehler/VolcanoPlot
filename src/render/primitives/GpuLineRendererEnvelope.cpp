// volcano/render/primitives/GpuLineRendererEnvelope.cpp — GPU envelope reduce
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

bool GpuLineRendererVk::envelopeColumns(GpuBuf points, uint32_t count,
                                      float ax, float kx,
                                      int cx0, int cx1,
                                      std::vector<float>& mn,
                                      std::vector<float>& mx) {
    const vk::Queue queue = svcs_->computeQueue();
    const vk::CommandPool pool = svcs_->computePool();
    if (!inited_ || !points || count < 2 || cx1 < cx0) return false;
    const uint32_t W = uint32_t(cx1 - cx0 + 1);
    const vk::DeviceSize outBytes = vk::DeviceSize(W) * 2 * 4;

    core::BufferDesc outDesc{};
    outDesc.size = outBytes;
    outDesc.usage = core::BufferUsage::Storage;
    outDesc.hostVisible = true;
    core::Buffer outBuf(allocator_, outDesc);

    // Fresh descriptor set per call (same pattern as GpuPngEncoder).
    vk::DescriptorPoolSize ps{};
    ps.setType(vk::DescriptorType::eStorageBuffer).setDescriptorCount(3);
    core::DescriptorPool onePool(device_, {ps}, 1);
    vk::DescriptorSet set = onePool.allocate(envDescLayout_.get());

    vk::DescriptorBufferInfo infos[3];
    infos[0].setBuffer(svcs_->vkBufferOf(points)).setOffset(0)
             .setRange(vk::DeviceSize(count) * 8);
    infos[1].setBuffer(outBuf.handle()).setOffset(0)
             .setRange(vk::DeviceSize(W) * 4);
    infos[2].setBuffer(outBuf.handle()).setOffset(vk::DeviceSize(W) * 4)
             .setRange(vk::DeviceSize(W) * 4);
    vk::WriteDescriptorSet writes[3];
    for (int i = 0; i < 3; ++i)
        writes[i].setDstSet(set).setDstBinding(i)
                 .setDescriptorType(vk::DescriptorType::eStorageBuffer)
                 .setBufferInfo(infos[i]);
    device_.updateDescriptorSets(writes, {});

    {
        core::OneTimeCommands cmd(device_, pool, queue);
        // Init: columns to ord(+inf) / ord(-inf) identities.
        cmd.handle().fillBuffer(outBuf.handle(), 0, vk::DeviceSize(W) * 4,
                                kOrdPosInf);
        cmd.handle().fillBuffer(outBuf.handle(), vk::DeviceSize(W) * 4,
                                vk::DeviceSize(W) * 4, kOrdNegInf);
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
                                  envPipe_.get());
        cmd.handle().bindDescriptorSets(vk::PipelineBindPoint::eCompute,
                                        envPipeLayout_.get(), 0, set, {});
        struct { float ax, kx; int32_t cx0, cx1; uint32_t n; } pcv{
            ax, kx, cx0, cx1, count};
        cmd.handle().pushConstants(envPipeLayout_.get(),
                                   vk::ShaderStageFlagBits::eCompute, 0,
                                   20, &pcv);
        cmd.handle().dispatch((count + 255) / 256, 1, 1);
    } // submit + wait in ~OneTimeCommands

    outBuf.invalidate();
    const auto* words = static_cast<const uint32_t*>(outBuf.mappedData());
    mn.resize(W);
    mx.resize(W);
    for (uint32_t i = 0; i < W; ++i) {
        mn[i] = unord(words[i]);
        mx[i] = unord(words[W + i]);
    }
    return true;
}

} // namespace volcano::render::primitives

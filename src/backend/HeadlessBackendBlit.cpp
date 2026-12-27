// volcano/backend/HeadlessBackendBlit.cpp — blit snapshot/restore
// (mpl restore_region), framebuffer readback, and GPU services for
// HeadlessBackend. See HeadlessBackend.cpp for the model.
#include "volcano/backend/HeadlessBackend.hpp"
#include "../render/VulkanGpuServices.hpp"

#include <volcano/core/Buffer.hpp>
#include <volcano/core/CommandBuffer.hpp>

#include <stdexcept>

namespace volcano::backend {

// ─── Blitting (mpl restore_region) ──────────────────────────────────────────

bool HeadlessBackend::blitCapture() {
    // Only single-sampled colorImage_ can be snapshotted — with MSAA the
    // resolve target is rewritten by the render pass resolve each frame.
    if (samples_ != vk::SampleCountFlagBits::e1) return false;

    if (!blitImage_.handle()) {
        core::ImageDesc bdesc{};
        bdesc.format = colorFormat_;
        bdesc.extent = extent_;
        bdesc.usage = vk::ImageUsageFlagBits::eTransferSrc |
                      vk::ImageUsageFlagBits::eTransferDst;
        blitImage_ = core::Image(ctx_.allocator.handle(), bdesc);
        // First transition: undefined → transfer dst.
        core::OneTimeCommands init(ctx_.device.handle(),
                                   ctx_.graphicsPool.handle(),
                                   ctx_.device.graphicsQueue());
        core::Image::transitionLayout(init.handle(), blitImage_.handle(),
            colorFormat_, vk::ImageLayout::eUndefined,
            vk::ImageLayout::eTransferDstOptimal);
    }

    // colorImage_ sits in eTransferSrcOptimal after endFrame(); copy it
    // into the snapshot (kept in eTransferDstOptimal between frames).
    core::OneTimeCommands cmd(ctx_.device.handle(),
                              ctx_.graphicsPool.handle(),
                              ctx_.device.graphicsQueue());
    vk::ImageCopy region{};
    region.setSrcSubresource({vk::ImageAspectFlagBits::eColor, 0, 0, 1})
          .setDstSubresource({vk::ImageAspectFlagBits::eColor, 0, 0, 1})
          .setExtent({extent_.width, extent_.height, 1});
    cmd.handle().copyImage(colorImage_.handle(), vk::ImageLayout::eTransferSrcOptimal,
                           blitImage_.handle(), vk::ImageLayout::eTransferDstOptimal,
                           region);
    blitCaptured_ = true;
    return true;
}

std::unique_ptr<render::Cmd> HeadlessBackend::beginFrameLoad() {
    if (!blitCaptured_ || !renderPassLoad_) return beginFrame();

    auto cb = commandBuffer_.get();
    cb.reset();
    vk::CommandBufferBeginInfo bi{};
    bi.setFlags(vk::CommandBufferUsageFlagBits::eOneTimeSubmit);
    cb.begin(bi);

    // Restore: snapshot (TransferDst) → color attachment.
    core::Image::transitionLayout(cb, blitImage_.handle(), colorFormat_,
        vk::ImageLayout::eTransferDstOptimal,
        vk::ImageLayout::eTransferSrcOptimal);
    core::Image::transitionLayout(cb, colorImage_.handle(), colorFormat_,
        vk::ImageLayout::eTransferSrcOptimal,
        vk::ImageLayout::eTransferDstOptimal);
    vk::ImageCopy region{};
    region.setSrcSubresource({vk::ImageAspectFlagBits::eColor, 0, 0, 1})
          .setDstSubresource({vk::ImageAspectFlagBits::eColor, 0, 0, 1})
          .setExtent({extent_.width, extent_.height, 1});
    cb.copyImage(blitImage_.handle(), vk::ImageLayout::eTransferSrcOptimal,
                 colorImage_.handle(), vk::ImageLayout::eTransferDstOptimal,
                 region);
    core::Image::transitionLayout(cb, colorImage_.handle(), colorFormat_,
        vk::ImageLayout::eTransferDstOptimal,
        vk::ImageLayout::eColorAttachmentOptimal);
    core::Image::transitionLayout(cb, blitImage_.handle(), colorFormat_,
        vk::ImageLayout::eTransferSrcOptimal,
        vk::ImageLayout::eTransferDstOptimal);

    // Begin the load-variant pass (clear values are ignored but the
    // count must match the attachment list).
    std::array<vk::ClearValue, 3> clears{};
    clears[samples_ != vk::SampleCountFlagBits::e1 ? 2 : 1]
        .depthStencil.setDepth(1.0f).setStencil(0);
    vk::RenderPassBeginInfo rpi{};
    rpi.setRenderPass(renderPassLoad_.get())
       .setFramebuffer(framebuffer_.get())
       .setRenderArea(vk::Rect2D{}.setOffset({0,0}).setExtent(extent_))
       .setClearValues(clears);
    cb.beginRenderPass(rpi, vk::SubpassContents::eInline);
    frameBegun_ = true;
    return std::make_unique<render::VkCmd>(cb);
}

std::vector<uint8_t> HeadlessBackend::readbackRgba8() {
    auto dev = ctx_.device.handle();
    auto queue = ctx_.device.graphicsQueue();
    auto pool = ctx_.graphicsPool.handle();

    // Create a host-visible staging buffer.
    vk::DeviceSize size = vk::DeviceSize(extent_.width) * extent_.height * 4;
    core::BufferDesc bdesc{};
    bdesc.size = size;
    bdesc.usage = core::BufferUsage::Staging;
    bdesc.hostVisible = true;
    bdesc.hostCached = true;
    core::Buffer staging(ctx_.allocator.handle(), bdesc);

    // Copy image → buffer via a one-time command buffer.
    // The color image is already in eTransferSrcOptimal (render pass final layout).
    {
        core::OneTimeCommands cmd(dev, pool, queue);

        // Ensure render pass writes are visible to the transfer read.
        vk::ImageMemoryBarrier barrier{};
        barrier.setSrcAccessMask(vk::AccessFlagBits::eColorAttachmentWrite)
               .setDstAccessMask(vk::AccessFlagBits::eTransferRead)
               .setOldLayout(vk::ImageLayout::eTransferSrcOptimal)
               .setNewLayout(vk::ImageLayout::eTransferSrcOptimal)
               .setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
               .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
               .setImage(colorImage_.handle())
               .setSubresourceRange(vk::ImageSubresourceRange{}
                   .setAspectMask(vk::ImageAspectFlagBits::eColor)
                   .setBaseMipLevel(0).setLevelCount(1)
                   .setBaseArrayLayer(0).setLayerCount(1));
        cmd.handle().pipelineBarrier(
            vk::PipelineStageFlagBits::eColorAttachmentOutput,
            vk::PipelineStageFlagBits::eTransfer,
            {}, {}, {}, barrier);

        vk::BufferImageCopy region{};
        region.setBufferOffset(0)
              .setBufferRowLength(extent_.width)
              .setBufferImageHeight(extent_.height)
              .setImageSubresource(vk::ImageSubresourceLayers{}
                  .setAspectMask(vk::ImageAspectFlagBits::eColor)
                  .setMipLevel(0).setBaseArrayLayer(0).setLayerCount(1))
              .setImageOffset({0,0,0})
              .setImageExtent({extent_.width, extent_.height, 1});
        cmd.handle().copyImageToBuffer(colorImage_.handle(),
                                       vk::ImageLayout::eTransferSrcOptimal,
                                       staging.handle(), region);
    } // ~OneTimeCommands submits and waits for completion.

    // Map and copy out.
    std::vector<uint8_t> out(size);
    std::memcpy(out.data(), staging.mappedData(), size);
    return out;
}

render::GpuServices& HeadlessBackend::gpu() {
    if (!gpuServices_)
        gpuServices_ = std::make_unique<render::VulkanGpuServices>(
            ctx_, renderPass_.get(), colorFormat_, depthFormat_, samples_);
    auto& s = static_cast<render::VulkanGpuServices&>(*gpuServices_);
    s.setExtent({extent_.width, extent_.height});
    return s;
}

} // namespace volcano::backend

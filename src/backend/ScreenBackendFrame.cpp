// volcano/backend/ScreenBackendFrame.cpp — per-frame command
// buffer recording, present, and GPU services for
// ScreenBackend. See ScreenBackend.cpp for the model.
#include "ScreenBackendInternal.hpp"
#include "volcano/backend/ScreenBackend.hpp"
#include "../render/VulkanGpuServices.hpp"

#include <volcano/core/CommandBuffer.hpp>

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <iostream>
#include <stdexcept>

namespace volcano::backend {

std::unique_ptr<render::Cmd> ScreenBackend::beginFrame() {
    if (resized_) recreateSwapchain();

    auto dev = ctx_.device.handle();
    dev.waitForFences(inFlightFences_[currentFrame_].get(), true, UINT64_MAX);
    auto result = dev.acquireNextImageKHR(swapchain_.get(), UINT64_MAX,
                                          imageAvailableSem_[currentFrame_].get(),
                                          VK_NULL_HANDLE, &imageIndex_);
    if (result == vk::Result::eErrorOutOfDateKHR) {
        recreateSwapchain();
        return beginFrame();
    }
    dev.resetFences(inFlightFences_[currentFrame_].get());

    auto cb = commandBuffers_[currentFrame_].get();
    cb.reset();
    vk::CommandBufferBeginInfo bi{};
    bi.setFlags(vk::CommandBufferUsageFlagBits::eOneTimeSubmit);
    cb.begin(bi);

    // MSAA adds a resolve attachment at index 1, pushing depth to 2.
    bool msaa = samples_ != vk::SampleCountFlagBits::e1;
    std::array<vk::ClearValue, 3> clears{};
    clears[0].color.setFloat32({clearColor_[0], clearColor_[1],
                                clearColor_[2], clearColor_[3]});
    clears[msaa ? 2 : 1].depthStencil.setDepth(1.0f).setStencil(0);
    vk::RenderPassBeginInfo rpi{};
    rpi.setRenderPass(renderPass_.get())
       .setFramebuffer(framebuffers_[imageIndex_].get())
       .setRenderArea(vk::Rect2D{}.setOffset({0,0}).setExtent(extent_))
       .setClearValues(clears);
    cb.beginRenderPass(rpi, vk::SubpassContents::eInline);
    return std::make_unique<render::VkCmd>(cb);
}

void ScreenBackend::endFrame() {
    auto cb = commandBuffers_[currentFrame_].get();
    cb.endRenderPass();
    cb.end();

    vk::SubmitInfo si{};
    vk::PipelineStageFlags waitStage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
    si.setWaitSemaphores(imageAvailableSem_[currentFrame_].get())
       .setWaitDstStageMask(waitStage)
       .setCommandBuffers(cb)
       .setSignalSemaphores(renderFinishedSem_[currentFrame_].get());
    ctx_.device.graphicsQueue().submit(si, inFlightFences_[currentFrame_].get());

    vk::PresentInfoKHR pi{};
    pi.setWaitSemaphores(renderFinishedSem_[currentFrame_].get())
       .setSwapchains(swapchain_.get())
       .setImageIndices(imageIndex_);
    // Use Vulkan-Hpp's pointer overload here. Its enhanced reference overload
    // throws on eErrorOutOfDateKHR before we can recreate the swapchain.
    const auto result = ctx_.device.graphicsQueue().presentKHR(&pi);
    if (result == vk::Result::eErrorOutOfDateKHR || result == vk::Result::eSuboptimalKHR || resized_) {
        recreateSwapchain();
    }
    currentFrame_ = (currentFrame_ + 1) % MAX_FRAMES_IN_FLIGHT;
}

render::GpuServices& ScreenBackend::gpu() {
    if (!gpuServices_)
        gpuServices_ = std::make_unique<render::VulkanGpuServices>(
            ctx_, renderPass_.get(), colorFormat_, depthFormat_, samples_);
    auto& s = static_cast<render::VulkanGpuServices&>(*gpuServices_);
    s.setExtent({extent_.width, extent_.height});
    return s;
}
} // namespace volcano::backend

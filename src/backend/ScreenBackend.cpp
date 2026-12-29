// volcano/backend/ScreenBackend.cpp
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

ScreenBackend::ScreenBackend(const BackendDesc& desc) : desc_(desc) {
    glfwSetErrorCallback([](int code, const char* msg) {
        std::cerr << std::format("GLFW error {}: {}\n", code, msg);
    });
    if (!glfwInit()) {
        throw std::runtime_error("glfwInit failed");
    }
    // Vulkan window — no GL context.
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
    glfwWindowHint(GLFW_MAXIMIZED, desc.maximized ? GLFW_TRUE : GLFW_FALSE);
    window_ = glfwCreateWindow(int(desc.width), int(desc.height),
                               desc.windowTitle.c_str(), nullptr, nullptr);
    if (!window_) throw std::runtime_error("glfwCreateWindow failed");

    glfwSetWindowUserPointer(window_, this);
    glfwSetFramebufferSizeCallback(window_, &ScreenBackend::cbFramebufferSize);
    glfwSetMouseButtonCallback(window_, &ScreenBackend::cbMouseButton);
    glfwSetCursorPosCallback(window_, &ScreenBackend::cbCursorPos);
    glfwSetScrollCallback(window_, &ScreenBackend::cbScroll);
    glfwSetKeyCallback(window_, &ScreenBackend::cbKey);
    glfwSetCharCallback(window_, &ScreenBackend::cbChar);
    glfwSetWindowCloseCallback(window_, &ScreenBackend::cbClose);
    // Instance
    core::InstanceDesc idesc{};
    idesc.applicationName = desc.windowTitle;
    idesc.enableValidation = desc.enableValidation;
    // GLFW reports the platform surface extensions it needs; dedup
    // against the hardcoded fallbacks below.
    {
        std::vector<std::string> exts;
        auto add = [&exts](const char* e) {
            if (std::ranges::find(exts, e) == exts.end())
                exts.emplace_back(e);
        };
        uint32_t n = 0;
        if (const char** req = glfwGetRequiredInstanceExtensions(&n))
            for (uint32_t i = 0; i < n; ++i) add(req[i]);
        add(VK_KHR_SURFACE_EXTENSION_NAME);
#if defined(__linux__)
        // Fallback surface extensions in case GLFW's hint list is empty.
        add("VK_KHR_xlib_surface");
        add("VK_KHR_xcb_surface");
        add("VK_KHR_wayland_surface");
#endif
        idesc.extraExtensions = std::move(exts);
    }
    ctx_.instance = core::Instance(idesc);

    // Surface
    VkSurfaceKHR surf{};
    if (glfwCreateWindowSurface(ctx_.instance.handle(), window_,
                                nullptr, &surf) != VK_SUCCESS) {
        throw std::runtime_error("glfwCreateWindowSurface failed");
    }
    surface_ = surf;

    // Physical device + logical device
    ctx_.physical = core::PhysicalDevice(ctx_.instance.handle(), surface_);
    core::DeviceDesc ddesc{};
    ddesc.extensions = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    ddesc.features.features.wideLines = VK_TRUE;
    ctx_.device = core::Device(ctx_.physical, ddesc);

    // Allocator
    ctx_.allocator = core::Allocator(ctx_.instance.handle(), ctx_.physical.handle(), ctx_.device.handle());

    // Command pools
    ctx_.graphicsPool = core::CommandPool(ctx_.device.handle(), ctx_.device.graphicsFamily(),
                                          vk::CommandPoolCreateFlagBits::eResetCommandBuffer);
    ctx_.computePool = core::CommandPool(ctx_.device.handle(), ctx_.device.computeFamily(),
                                         vk::CommandPoolCreateFlagBits::eResetCommandBuffer);
    ctx_.pipelineCache = std::make_shared<core::PipelineCache>(
        ctx_.device.handle(), core::PipelineCache::defaultCacheFile());

    // Determine MSAA sample count supported by the device.
    auto props = ctx_.physical.properties();
    auto maxSamples = props.limits.framebufferColorSampleCounts;
    samples_ = desc.samples;
    if (!(maxSamples & samples_)) {
        // Fall back to highest supported <= requested.
        for (auto s : {vk::SampleCountFlagBits::e16, vk::SampleCountFlagBits::e8,
                       vk::SampleCountFlagBits::e4, vk::SampleCountFlagBits::e2,
                       vk::SampleCountFlagBits::e1}) {
            if (maxSamples & s) { samples_ = s; break; }
        }
    }

    createSwapchain();
    createRenderPass();
    createFramebuffers();

    // Sync objects + command buffers
    vk::CommandBufferAllocateInfo ai{};
    ai.setCommandPool(ctx_.graphicsPool.handle())
       .setLevel(vk::CommandBufferLevel::ePrimary)
       .setCommandBufferCount(MAX_FRAMES_IN_FLIGHT);
    auto cbs = ctx_.device.handle().allocateCommandBuffersUnique(ai);
    commandBuffers_ = std::move(cbs);

    for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        imageAvailableSem_.push_back(ctx_.device.handle().createSemaphoreUnique({}));
        renderFinishedSem_.push_back(ctx_.device.handle().createSemaphoreUnique({}));
        inFlightFences_.push_back(ctx_.device.handle().createFenceUnique(
            vk::FenceCreateInfo{}.setFlags(vk::FenceCreateFlagBits::eSignaled)));
    }

    if (desc.maximized) {
        // Some window managers ignore GLFW_MAXIMIZED as a creation hint.  Do
        // the explicit request only after the initial swapchain is complete;
        // the regular event loop will then handle the resulting resize.
        glfwMaximizeWindow(window_);
    }
}

ScreenBackend::~ScreenBackend() {
    ctx_.device.waitIdle();
    if (surface_) ctx_.instance.handle().destroySurfaceKHR(surface_);
    if (window_) glfwDestroyWindow(window_);
    glfwTerminate();
}

void ScreenBackend::createSurface() {
    // Created in ctor; kept for clarity.
}

void ScreenBackend::createSwapchain() {
    auto phys = ctx_.physical.handle();
    auto caps = phys.getSurfaceCapabilitiesKHR(surface_);
    auto formats = phys.getSurfaceFormatsKHR(surface_);
    auto modes = phys.getSurfacePresentModesKHR(surface_);

    auto fmt = pickFormat(formats);
    colorFormat_ = fmt.format;
    extent_ = pickExtent(caps, window_);

    uint32_t imageCount = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && imageCount > caps.maxImageCount) imageCount = caps.maxImageCount;

    vk::SwapchainCreateInfoKHR ci{};
    ci.setSurface(surface_)
       .setMinImageCount(imageCount)
       .setImageFormat(fmt.format)
       .setImageColorSpace(fmt.colorSpace)
       .setImageExtent(extent_)
       .setImageArrayLayers(1)
       .setImageUsage(vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eTransferSrc)
       .setImageSharingMode(vk::SharingMode::eExclusive)
       .setPreTransform(caps.currentTransform)
       .setCompositeAlpha(vk::CompositeAlphaFlagBitsKHR::eOpaque)
       .setPresentMode(pickPresentMode(modes))
       // A fullscreen/resize transition replaces an existing swapchain.
       // Supplying it lets the WSI release the native window atomically.
       .setOldSwapchain(swapchain_.get())
       .setClipped(true);

    swapchain_ = ctx_.device.handle().createSwapchainKHRUnique(ci);
    swapchainImages_ = ctx_.device.handle().getSwapchainImagesKHR(swapchain_.get());

    swapchainViews_.clear();
    for (auto img : swapchainImages_) {
        vk::ImageViewCreateInfo vci{};
        vci.setImage(img)
           .setViewType(vk::ImageViewType::e2D)
           .setFormat(colorFormat_)
           .setComponents({})
           .setSubresourceRange(vk::ImageSubresourceRange{}
               .setAspectMask(vk::ImageAspectFlagBits::eColor)
               .setBaseMipLevel(0).setLevelCount(1)
               .setBaseArrayLayer(0).setLayerCount(1));
        swapchainViews_.push_back(ctx_.device.handle().createImageViewUnique(vci));
    }

    // MSAA color target
    if (samples_ != vk::SampleCountFlagBits::e1) {
        core::ImageDesc idesc{};
        idesc.format = colorFormat_;
        idesc.extent = extent_;
        idesc.samples = samples_;
        idesc.usage = vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eTransientAttachment;
        msaaColor_ = core::Image(ctx_.allocator.handle(), idesc);
        vk::ImageViewCreateInfo vci{};
        vci.setImage(msaaColor_.handle())
           .setViewType(vk::ImageViewType::e2D)
           .setFormat(colorFormat_)
           .setSubresourceRange(vk::ImageSubresourceRange{}
               .setAspectMask(vk::ImageAspectFlagBits::eColor)
               .setBaseMipLevel(0).setLevelCount(1)
               .setBaseArrayLayer(0).setLayerCount(1));
        msaaView_ = ctx_.device.handle().createImageViewUnique(vci);
    }
}

void ScreenBackend::createRenderPass() {
    bool msaa = samples_ != vk::SampleCountFlagBits::e1;
    depthFormat_ = findDepthFormat(ctx_.physical.handle());

    vk::AttachmentDescription colorAtt{};
    colorAtt.setFormat(colorFormat_)
        .setSamples(samples_)
        .setLoadOp(vk::AttachmentLoadOp::eClear)
        .setStoreOp(msaa ? vk::AttachmentStoreOp::eDontCare : vk::AttachmentStoreOp::eStore)
        .setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
        .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
        .setInitialLayout(vk::ImageLayout::eUndefined)
        .setFinalLayout(vk::ImageLayout::ePresentSrcKHR);

    vk::AttachmentDescription resolveAtt{};
    resolveAtt.setFormat(colorFormat_)
        .setSamples(vk::SampleCountFlagBits::e1)
        .setLoadOp(vk::AttachmentLoadOp::eDontCare)
        .setStoreOp(vk::AttachmentStoreOp::eStore)
        .setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
        .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
        .setInitialLayout(vk::ImageLayout::eUndefined)
        .setFinalLayout(vk::ImageLayout::ePresentSrcKHR);

    vk::AttachmentDescription depthAtt{};
    depthAtt.setFormat(depthFormat_)
        .setSamples(samples_)
        .setLoadOp(vk::AttachmentLoadOp::eClear)
        .setStoreOp(vk::AttachmentStoreOp::eDontCare)
        .setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
        .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
        .setInitialLayout(vk::ImageLayout::eUndefined)
        .setFinalLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal);

    vk::AttachmentReference colorRef{};
    colorRef.setAttachment(0).setLayout(vk::ImageLayout::eColorAttachmentOptimal);
    vk::AttachmentReference resolveRef{};
    resolveRef.setAttachment(1).setLayout(vk::ImageLayout::eColorAttachmentOptimal);

    uint32_t depthIdx = msaa ? 2 : 1;
    vk::AttachmentReference depthRef{};
    depthRef.setAttachment(depthIdx).setLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal);

    vk::SubpassDescription sub{};
    sub.setPipelineBindPoint(vk::PipelineBindPoint::eGraphics)
       .setColorAttachments(colorRef)
       .setPDepthStencilAttachment(&depthRef);
    if (msaa) sub.setResolveAttachments(resolveRef);

    vk::SubpassDependency dep{};
    dep.setSrcSubpass(VK_SUBPASS_EXTERNAL)
       .setDstSubpass(0)
       .setSrcStageMask(vk::PipelineStageFlagBits::eColorAttachmentOutput
                      | vk::PipelineStageFlagBits::eEarlyFragmentTests)
       .setDstStageMask(vk::PipelineStageFlagBits::eColorAttachmentOutput
                      | vk::PipelineStageFlagBits::eEarlyFragmentTests)
       .setSrcAccessMask(vk::AccessFlagBits::eNone)
       .setDstAccessMask(vk::AccessFlagBits::eColorAttachmentWrite
                       | vk::AccessFlagBits::eDepthStencilAttachmentWrite);

    std::vector<vk::AttachmentDescription> atts = { colorAtt };
    if (msaa) atts.push_back(resolveAtt);
    atts.push_back(depthAtt);

    vk::RenderPassCreateInfo ci{};
    ci.setAttachments(atts).setSubpasses(sub).setDependencies(dep);
    renderPass_ = ctx_.device.handle().createRenderPassUnique(ci);
}

void ScreenBackend::createFramebuffers() {
    framebuffers_.clear();
    bool msaa = samples_ != vk::SampleCountFlagBits::e1;

    // Depth image (recreated with swapchain).
    if (depthFormat_ != vk::Format::eUndefined) {
        core::ImageDesc ddesc{};
        ddesc.format = depthFormat_;
        ddesc.extent = extent_;
        ddesc.samples = samples_;
        ddesc.usage = vk::ImageUsageFlagBits::eDepthStencilAttachment;
        depthImage_ = core::Image(ctx_.allocator.handle(), ddesc);
        vk::ImageViewCreateInfo dvi{};
        dvi.setImage(depthImage_.handle())
           .setViewType(vk::ImageViewType::e2D)
           .setFormat(depthFormat_)
           .setSubresourceRange(vk::ImageSubresourceRange{}
               .setAspectMask(vk::ImageAspectFlagBits::eDepth)
               .setBaseMipLevel(0).setLevelCount(1)
               .setBaseArrayLayer(0).setLayerCount(1));
        depthView_ = ctx_.device.handle().createImageViewUnique(dvi);
    }

    for (auto& view : swapchainViews_) {
        std::vector<vk::ImageView> attachments;
        if (msaa) {
            attachments = { msaaView_.get(), view.get() };
        } else {
            attachments = { view.get() };
        }
        if (depthView_) attachments.push_back(depthView_.get());
        vk::FramebufferCreateInfo ci{};
        ci.setRenderPass(renderPass_.get())
           .setAttachments(attachments)
           .setWidth(extent_.width)
           .setHeight(extent_.height)
           .setLayers(1);
        framebuffers_.push_back(ctx_.device.handle().createFramebufferUnique(ci));
    }
}

void ScreenBackend::recreateSwapchain() {
    ctx_.device.waitIdle();

    // These objects refer to images from the old swapchain and must be gone
    // before that swapchain is replaced.
    framebuffers_.clear();
    swapchainViews_.clear();
    msaaView_.reset();
    msaaColor_ = {};
    depthView_.reset();
    depthImage_ = {};

    createSwapchain();
    createRenderPass();
    createFramebuffers();
    resized_ = false;
}
} // namespace volcano::backend

// volcano/backend/Backend.cpp — factory
#include "volcano/backend/Backend.hpp"

#include <algorithm>
#include <mutex>
#include <ranges>

#ifdef VOLCANO_HAS_SCREEN_BACKEND
#include "volcano/backend/ScreenBackend.hpp"
#endif
#ifdef VOLCANO_HAS_HEADLESS_BACKEND
#include "volcano/backend/HeadlessBackend.hpp"
#endif

namespace volcano::backend {

std::unique_ptr<IBackend> createScreenBackend(const BackendDesc& desc) {
#ifdef VOLCANO_HAS_SCREEN_BACKEND
    return std::make_unique<ScreenBackend>(desc);
#else
    (void)desc;
    return nullptr;
#endif
}

std::unique_ptr<IBackend> createHeadlessBackend(const BackendDesc& desc) {
#ifdef VOLCANO_HAS_HEADLESS_BACKEND
    return std::make_unique<HeadlessBackend>(desc);
#else
    (void)desc;
    return nullptr;
#endif
}

std::unique_ptr<IBackend> createHeadlessBackend(
    const BackendDesc& desc, std::shared_ptr<GpuContext> shared) {
#ifdef VOLCANO_HAS_HEADLESS_BACKEND
    if (!shared) return std::make_unique<HeadlessBackend>(desc);
    return std::make_unique<HeadlessBackend>(desc, std::move(shared));
#else
    (void)desc; (void)shared;
    return nullptr;
#endif
}

std::shared_ptr<GpuContext> sharedGpuContext() {
#ifdef VOLCANO_HAS_HEADLESS_BACKEND
    static std::mutex mu;
    static std::weak_ptr<GpuContext> weak;
    std::lock_guard lk(mu);
    if (auto s = weak.lock()) return s;
    auto c = std::make_shared<GpuContext>();
    core::InstanceDesc idesc{};
    idesc.applicationName = "VolcanoPlot Headless";
    c->instance = core::Instance(idesc);
    c->physical =
        core::PhysicalDevice(c->instance.handle(), nullptr);
    core::DeviceDesc ddesc{};
    ddesc.hasSurface = false;
    // fp64 compute (timestamps/searchsorted/reduce) when the device
    // supports it — harmless for render pipelines that don't use it.
    const bool fp64 = c->physical.handle().getFeatures().shaderFloat64;
    // fp64 SSBO atomics (compute bucketStats) via
    // VK_EXT_shader_atomic_float (+_float2 for min/max) — device
    // extensions, enabled only when present and supported.
    bool fp64Atomics = false;
    const auto exts = c->physical.supportedExtensions();
    const bool hasF1 = std::ranges::find(
        exts, VK_EXT_SHADER_ATOMIC_FLOAT_EXTENSION_NAME) != exts.end();
    const bool hasF2 = std::ranges::find(
        exts, VK_EXT_SHADER_ATOMIC_FLOAT_2_EXTENSION_NAME) != exts.end();
    vk::PhysicalDeviceShaderAtomicFloatFeaturesEXT af1{};
    vk::PhysicalDeviceShaderAtomicFloat2FeaturesEXT af2{};
    if (hasF1) {
        vk::PhysicalDeviceFeatures2 fq{};
        fq.setPNext(&af1);
        if (hasF2) af1.setPNext(&af2);
        c->physical.handle().getFeatures2(&fq);
        fp64Atomics = hasF1 && hasF2 && af1.shaderBufferFloat64Atomics &&
                      af1.shaderBufferFloat64AtomicAdd &&
                      af2.shaderBufferFloat64AtomicMinMax;
    }
    if (fp64Atomics) {
        // Feature structs may only appear in the pNext chain when their
        // device extension is enabled — chain them only in this branch.
        vk::PhysicalDeviceShaderAtomicFloatFeaturesEXT eaf1{};
        vk::PhysicalDeviceShaderAtomicFloat2FeaturesEXT eaf2{};
        eaf1.setShaderBufferFloat64Atomics(VK_TRUE);
        eaf1.setShaderBufferFloat64AtomicAdd(VK_TRUE);
        eaf2.setShaderBufferFloat64AtomicMinMax(VK_TRUE);
        eaf1.setPNext(&eaf2);
        ddesc.features.features.setWideLines(VK_TRUE);
        ddesc.features.features.setShaderFloat64(
            fp64 ? VK_TRUE : VK_FALSE);
        ddesc.features.setPNext(&eaf1);
        ddesc.pNextChain = &ddesc.features;
        ddesc.extensions.push_back(
            VK_EXT_SHADER_ATOMIC_FLOAT_EXTENSION_NAME);
        ddesc.extensions.push_back(
            VK_EXT_SHADER_ATOMIC_FLOAT_2_EXTENSION_NAME);
    } else {
        ddesc.features.features.wideLines = VK_TRUE;
        ddesc.features.features.shaderFloat64 = fp64 ? VK_TRUE : VK_FALSE;
    }
    c->device = core::Device(c->physical, ddesc);
    c->fp64Atomics = fp64Atomics;
    c->allocator = core::Allocator(c->instance.handle(),
                                 c->physical.handle(),
                                 c->device.handle());
    c->graphicsPool = core::CommandPool(
        c->device.handle(), c->device.graphicsFamily(),
        vk::CommandPoolCreateFlagBits::eResetCommandBuffer);
    c->computePool = core::CommandPool(
        c->device.handle(), c->device.computeFamily(),
        vk::CommandPoolCreateFlagBits::eResetCommandBuffer);
    // One VkPipelineCache per shared device: every headless backend's
    // renderers + compute contexts reuse it via share() copies, so
    // vkCreate*Pipelines hits the driver cache instead of rebuilding
    // pipeline objects per figure/backend.
    c->pipelineCache = std::make_shared<core::PipelineCache>(
        c->device.handle(), core::PipelineCache::defaultCacheFile());
    weak = c;
    return c;
#else
    return nullptr;
#endif
}

vk::Format findDepthFormat(vk::PhysicalDevice phys) {
    const vk::Format candidates[] = {
        vk::Format::eD32Sfloat,
        vk::Format::eD32SfloatS8Uint,
        vk::Format::eD24UnormS8Uint,
    };
    for (auto fmt : candidates) {
        auto props = phys.getFormatProperties(fmt);
        if (props.optimalTilingFeatures & vk::FormatFeatureFlagBits::eDepthStencilAttachment) {
            return fmt;
        }
    }
    return vk::Format::eUndefined;
}

} // namespace volcano::backend

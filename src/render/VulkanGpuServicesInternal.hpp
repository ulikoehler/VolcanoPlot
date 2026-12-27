// src/render/VulkanGpuServicesInternal.hpp — helpers shared across the
// VulkanGpuServices*.cpp translation units.
#pragma once

#include <volcano/core/ShaderModule.hpp>

#include <vulkan/vulkan.hpp>

#include <vector>

namespace volcano::render {

/// Lazily-built compute pipeline (layout+pipe+module, one per kind).
struct ComputePipe {
    vk::UniqueDescriptorSetLayout descLayout;
    vk::UniquePipelineLayout pipeLayout;
    vk::UniquePipeline pipe;
    bool tried = false;

    bool build(vk::Device device, const char* glsl, uint32_t nBindings,
               uint32_t pcBytes) {
        if (tried) return static_cast<bool>(pipe);
        tried = true;
        auto spv = core::ShaderModule::compileGlsl(glsl, "comp");
        if (spv.empty()) return false;
        core::ShaderModule shader(device, spv);
        if (!shader.handle()) return false;
        std::vector<vk::DescriptorSetLayoutBinding> b(nBindings);
        for (uint32_t i = 0; i < nBindings; ++i)
            b[i].setBinding(i)
               .setDescriptorType(vk::DescriptorType::eStorageBuffer)
               .setDescriptorCount(1)
               .setStageFlags(vk::ShaderStageFlagBits::eCompute);
        vk::DescriptorSetLayoutCreateInfo dlci{};
        dlci.setBindings(b);
        descLayout = device.createDescriptorSetLayoutUnique(dlci);
        vk::PushConstantRange pcr{};
        pcr.setStageFlags(vk::ShaderStageFlagBits::eCompute)
           .setOffset(0).setSize(pcBytes);
        vk::PipelineLayoutCreateInfo plci{};
        plci.setSetLayouts(descLayout.get()).setPushConstantRanges(pcr);
        pipeLayout = device.createPipelineLayoutUnique(plci);
        vk::ComputePipelineCreateInfo ci{};
        ci.stage.setStage(vk::ShaderStageFlagBits::eCompute)
            .setModule(shader.handle()).setPName("main");
        ci.setLayout(pipeLayout.get());
        auto res = device.createComputePipelineUnique(nullptr, ci);
        if (res.result != vk::Result::eSuccess) return false;
        pipe = std::move(res.value);
        return true;
    }
};

} // namespace volcano::render

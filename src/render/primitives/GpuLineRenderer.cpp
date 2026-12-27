// volcano/render/primitives/GpuLineRenderer.cpp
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

void GpuLineRendererVk::init() {
    if (inited_) return;
    const vk::Device device = svcs_->device();
    auto& descPool = svcs_->descPool();
    auto& cache = svcs_->pipelineCache();
    device_ = device;
    allocator_ = svcs_->allocator();
    descPool_ = &descPool;

    auto spv = core::ShaderModule::compileGlsl(kTessGlsl, "comp");
    core::ShaderModule shader(device, spv);

    vk::DescriptorSetLayoutBinding bindings[2];
    for (uint32_t b = 0; b < 2; ++b)
        bindings[b].setBinding(b)
            .setDescriptorType(vk::DescriptorType::eStorageBuffer)
            .setDescriptorCount(1)
            .setStageFlags(vk::ShaderStageFlagBits::eCompute);
    vk::DescriptorSetLayoutCreateInfo dlci{};
    dlci.setBindings(bindings);
    descLayout_ = device.createDescriptorSetLayoutUnique(dlci);

    vk::PushConstantRange pcr{};
    pcr.setStageFlags(vk::ShaderStageFlagBits::eCompute)
       .setOffset(0).setSize(48);
    vk::PipelineLayoutCreateInfo plci{};
    plci.setSetLayouts(descLayout_.get()).setPushConstantRanges(pcr);
    pipeLayout_ = device.createPipelineLayoutUnique(plci);

    vk::ComputePipelineCreateInfo ci{};
    ci.stage.setStage(vk::ShaderStageFlagBits::eCompute)
        .setModule(shader.handle()).setPName("main");
    ci.setLayout(pipeLayout_.get());
    // Shared pipeline cache requires external synchronization (the other
    // primitive renderers init in parallel in Renderer::prepare).
    std::lock_guard lock(core::pipelineCreationMutex());
    auto res = device.createComputePipelineUnique(cache.handle(), ci);
    if (res.result != vk::Result::eSuccess)
        throw std::runtime_error("GpuLineRenderer pipeline creation failed");
    pipe_ = std::move(res.value);

    dset_ = descPool.allocate(descLayout_.get());

    // Envelope reduce pipeline (3 storage buffers, 20B push constants).
    auto envSpv = core::ShaderModule::compileGlsl(kEnvelopeGlsl, "comp");
    core::ShaderModule envShader(device, envSpv);
    vk::DescriptorSetLayoutBinding envB[3];
    for (uint32_t b = 0; b < 3; ++b)
        envB[b].setBinding(b)
               .setDescriptorType(vk::DescriptorType::eStorageBuffer)
               .setDescriptorCount(1)
               .setStageFlags(vk::ShaderStageFlagBits::eCompute);
    vk::DescriptorSetLayoutCreateInfo edlci{};
    edlci.setBindings(envB);
    envDescLayout_ = device.createDescriptorSetLayoutUnique(edlci);
    vk::PushConstantRange epcr{};
    epcr.setStageFlags(vk::ShaderStageFlagBits::eCompute)
        .setOffset(0).setSize(20);
    vk::PipelineLayoutCreateInfo eplci{};
    eplci.setSetLayouts(envDescLayout_.get()).setPushConstantRanges(epcr);
    envPipeLayout_ = device.createPipelineLayoutUnique(eplci);
    vk::ComputePipelineCreateInfo eci{};
    eci.stage.setStage(vk::ShaderStageFlagBits::eCompute)
        .setModule(envShader.handle()).setPName("main");
    eci.setLayout(envPipeLayout_.get());
    {
        auto eres = device.createComputePipelineUnique(cache.handle(), eci);
        if (eres.result != vk::Result::eSuccess)
            throw std::runtime_error(
                "GpuLineRenderer envelope pipeline creation failed");
        envPipe_ = std::move(eres.value);
    }

    inited_ = true;
}

void GpuLineRendererVk::resetScratch() {
    inOff_ = 0;
    outOff_ = 0;
    retiredIn_.clear();
    retiredOut_.clear();
}

std::unique_ptr<GpuLineRenderer> makeGpuLineVk(VulkanGpuServices& svcs) {
    auto p = std::make_unique<GpuLineRendererVk>(svcs);
    p->init();
    return p;
}

} // namespace volcano::render::primitives

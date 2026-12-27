// src/render/VulkanGpuServicesRenderers.cpp — VulkanGpuServices shared renderers + factories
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
#include <volcano/render/primitives/ContourfEvalRenderer.hpp>
#include <volcano/render/Grid3DRenderer.hpp>

#include <volcano/core/ShaderModule.hpp>
#include <volcano/plot/Types.hpp>
#include <volcano/text/TextRenderer.hpp>
#include "shaders/QuadVertGlsl.hpp"
#include "shaders/ContourfEvalGlsl.hpp"
#include "shaders/TransformGlsl.hpp"

#include <algorithm>
#include <filesystem>
#include <cstring>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "VulkanGpuServicesInternal.hpp"

namespace volcano::render {

// ── Shared renderers ────────────────────────────────────────────────

void VulkanGpuServices::ensureGraphics() {
    if (graphicsReady_) return;
    spine_ = primitives::makeSpineVk(*this);
    instancedPath_ = primitives::makeInstancedPathVk(*this);
    gpuLine_ = primitives::makeGpuLineVk(*this);
    points_ = primitives::makePointVk(*this);
    reduce_ = primitives::makeReduceVk(*this);
    kdeEval_ = primitives::makeKdeEvalVk(*this);
    grid3D_ = makeGrid3DVk(*this);
    graphicsReady_ = true;
}

void VulkanGpuServices::ensureText() {
    if (!textInited_) {
        text_ = text::makeTextVk(*this);
        textInited_ = true;
        text_->prepareAtlasGpu();
        textReady_ = true;
    }
}

void VulkanGpuServices::syncTextAtlas() {
    if (text_) text_->syncAtlas();
}

primitives::SpineRenderer& VulkanGpuServices::spine() {
    ensureGraphics(); return *spine_;
}
primitives::PointRenderer& VulkanGpuServices::sharedPoints() {
    ensureGraphics(); return *points_;
}
primitives::InstancedPathRenderer& VulkanGpuServices::instancedPath() {
    ensureGraphics(); return *instancedPath_;
}
primitives::GpuLineRenderer& VulkanGpuServices::gpuLine() {
    ensureGraphics(); return *gpuLine_;
}
primitives::ReduceRenderer& VulkanGpuServices::reduce() {
    ensureGraphics(); return *reduce_;
}
primitives::KdeEvalRenderer& VulkanGpuServices::kdeEval() {
    ensureGraphics(); return *kdeEval_;
}
Grid3DRenderer& VulkanGpuServices::grid3D() {
    ensureGraphics(); return *grid3D_;
}
text::TextRenderer& VulkanGpuServices::text() {
    ensureText(); return *text_;
}

std::unique_ptr<primitives::PointRenderer>
VulkanGpuServices::createPointRenderer() {
    return primitives::makePointVk(*this);
}
std::unique_ptr<primitives::LineRenderer>
VulkanGpuServices::createLineRenderer() {
    return primitives::makeLineVk(*this);
}
std::unique_ptr<primitives::LineSegmentRenderer>
VulkanGpuServices::createLineSegmentRenderer() {
    return primitives::makeLineSegmentVk(*this);
}
std::unique_ptr<primitives::FillRenderer>
VulkanGpuServices::createFillRenderer() {
    return primitives::makeFillVk(*this);
}
std::unique_ptr<primitives::EnvelopeRenderer>
VulkanGpuServices::createEnvelopeRenderer() {
    return primitives::makeEnvelopeVk(*this);
}
std::unique_ptr<primitives::BarRenderer>
VulkanGpuServices::createBarRenderer() {
    return primitives::makeBarVk(*this);
}
std::unique_ptr<primitives::PieRenderer>
VulkanGpuServices::createPieRenderer() {
    return primitives::makePieVk(*this);
}
std::unique_ptr<primitives::HeatmapRenderer>
VulkanGpuServices::createHeatmapRenderer() {
    return primitives::makeHeatmapVk(*this);
}
std::unique_ptr<primitives::ContourfEvalRenderer>
VulkanGpuServices::createContourfEvalRenderer() {
    return primitives::makeContourfEvalVk(*this);
}
std::unique_ptr<primitives::SurfaceRenderer>
VulkanGpuServices::createSurfaceRenderer() {
    return primitives::makeSurfaceVk(*this);
}
std::unique_ptr<primitives::InstancedPathRenderer>
VulkanGpuServices::createInstancedPathRenderer() {
    return primitives::makeInstancedPathVk(*this);
}
std::unique_ptr<primitives::EvalRenderer>
VulkanGpuServices::createEvalRenderer() {
    return primitives::makeEvalVk(*this);
}

std::unique_ptr<primitives::SpineRenderer>
VulkanGpuServices::createSpineRenderer() {
    return primitives::makeSpineVk(*this);
}
std::unique_ptr<primitives::GpuLineRenderer>
VulkanGpuServices::createGpuLineRenderer() {
    return primitives::makeGpuLineVk(*this);
}
std::unique_ptr<text::TextRenderer>
VulkanGpuServices::createTextRenderer() {
    return text::makeTextVk(*this);
}

VulkanGpuServices::ContourfShared& VulkanGpuServices::contourfShared() {
    if (!contourfShared_) {
        ContourfShared s;
        const vk::Device device = this->device();
        auto vertSrc = std::string(shaders::kQuadVertHead) +
                       shaders::kScaleFn + shaders::kProjFn +
                       shaders::kQuadVertMain;
        auto fragSrc = std::string(shaders::kContourfFragHead) +
                       shaders::kScaleInvFn + shaders::kProjFn +
                       shaders::kProjInvFn + shaders::kContourfFragMain;
        s.vert = core::ShaderModule(
            device, core::ShaderModule::compileGlsl(vertSrc, "vert"));
        s.frag = core::ShaderModule(
            device, core::ShaderModule::compileGlsl(fragSrc, "frag"));

        vk::DescriptorSetLayoutBinding bindings[3];
        for (uint32_t i = 0; i < 3; ++i) {
            bindings[i].setBinding(i)
                .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
                .setDescriptorCount(1)
                .setStageFlags(vk::ShaderStageFlagBits::eFragment);
        }
        vk::DescriptorSetLayoutCreateInfo dslci;
        dslci.setBindings(bindings);
        s.descLayout = device.createDescriptorSetLayoutUnique(dslci);

        vk::PushConstantRange pc;
        pc.setStageFlags(vk::ShaderStageFlagBits::eVertex |
                         vk::ShaderStageFlagBits::eFragment)
            .setOffset(0).setSize(sizeof(float) * 26);
        vk::PipelineLayoutCreateInfo plci;
        plci.setSetLayouts(s.descLayout.get()).setPushConstantRanges(pc);
        s.pipelineLayout = device.createPipelineLayoutUnique(plci);

        vk::PipelineShaderStageCreateInfo stages[2];
        stages[0].setStage(vk::ShaderStageFlagBits::eVertex)
            .setModule(s.vert.handle()).setPName("main");
        stages[1].setStage(vk::ShaderStageFlagBits::eFragment)
            .setModule(s.frag.handle()).setPName("main");

        vk::VertexInputBindingDescription bind{
            0, sizeof(float) * 2, vk::VertexInputRate::eVertex};
        vk::VertexInputAttributeDescription attr{
            0, 0, vk::Format::eR32G32Sfloat, 0};
        vk::PipelineVertexInputStateCreateInfo visci;
        visci.setVertexBindingDescriptions(bind)
            .setVertexAttributeDescriptions(attr);

        vk::PipelineInputAssemblyStateCreateInfo iaci;
        iaci.setTopology(vk::PrimitiveTopology::eTriangleList);

        vk::PipelineViewportStateCreateInfo vsci;
        vsci.setViewportCount(1).setScissorCount(1);

        vk::PipelineRasterizationStateCreateInfo rsci{};
        rsci.setLineWidth(1.0f).setPolygonMode(vk::PolygonMode::eFill)
            .setCullMode(vk::CullModeFlagBits::eNone);

        vk::PipelineMultisampleStateCreateInfo msci;
        msci.setRasterizationSamples(samples_);

        vk::PipelineDepthStencilStateCreateInfo depthState{};
        depthState.setDepthTestEnable(false).setDepthWriteEnable(false);

        vk::PipelineColorBlendAttachmentState att;
        att.setBlendEnable(true)
            .setSrcColorBlendFactor(vk::BlendFactor::eSrcAlpha)
            .setDstColorBlendFactor(vk::BlendFactor::eOneMinusSrcAlpha)
            .setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
            .setDstAlphaBlendFactor(vk::BlendFactor::eOneMinusSrcAlpha)
            .setColorWriteMask(vk::ColorComponentFlagBits::eR |
                               vk::ColorComponentFlagBits::eG |
                               vk::ColorComponentFlagBits::eB |
                               vk::ColorComponentFlagBits::eA);
        vk::PipelineColorBlendStateCreateInfo cbsci;
        cbsci.setAttachments(att);

        std::vector<vk::DynamicState> dyn = {
            vk::DynamicState::eViewport, vk::DynamicState::eScissor};
        vk::PipelineDynamicStateCreateInfo dsci;
        dsci.setDynamicStates(dyn);

        vk::GraphicsPipelineCreateInfo gpci;
        gpci.setStages(stages).setPVertexInputState(&visci)
            .setPInputAssemblyState(&iaci).setPViewportState(&vsci)
            .setPRasterizationState(&rsci).setPMultisampleState(&msci)
            .setPDepthStencilState(&depthState).setPColorBlendState(&cbsci)
            .setPDynamicState(&dsci).setLayout(s.pipelineLayout.get())
            .setRenderPass(renderPass_).setSubpass(0);

        auto res = device.createGraphicsPipelineUnique(
            pipelineCache().handle(), gpci);
        if (res.result != vk::Result::eSuccess)
            throw std::runtime_error("ContourfEval pipeline failed");
        s.pipeline = std::move(res.value);

        vk::SamplerCreateInfo sci;
        sci.setMagFilter(vk::Filter::eNearest).setMinFilter(vk::Filter::eNearest)
            .setMipmapMode(vk::SamplerMipmapMode::eNearest)
            .setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
            .setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
            .setAddressModeW(vk::SamplerAddressMode::eClampToEdge);
        s.sampler = device.createSamplerUnique(sci);

        contourfShared_ = std::move(s);
    }
    return *contourfShared_;
}

} // namespace volcano::render

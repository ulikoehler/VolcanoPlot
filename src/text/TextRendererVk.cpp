// volcano/text/TextRenderer.cpp — glyb-based bitmap atlas text renderer
#include "volcano/text/TextRenderer.hpp"
#ifndef VOLCANO_WEB
#include "../render/VkFactory.hpp"
#include "../render/VulkanGpuServices.hpp"
#include <volcano/core/PipelineCache.hpp>
#include <volcano/core/DescriptorPool.hpp>
#include <volcano/core/Image.hpp>
#include <volcano/core/Buffer.hpp>
#include <volcano/core/ShaderModule.hpp>
#include <volcano/core/CommandBuffer.hpp>
#endif

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <format>
#include <string>
#include <vector>

#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb.h>

// glyb headers (must be included in dependency order — glyb headers
// don't include their own dependencies)
#include "binpack.h"
#include "utf8.h"
#include "image.h"
#include "draw.h"
#include "font.h"
#include "glyph.h"

#include "TextRendererInternal.hpp"

namespace volcano::text {

namespace {
constexpr const char* kVertGlsl = R"(
#version 460
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_color;
layout(push_constant) uniform PC {
    vec2 u_resolution;
} pc;
layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec4 v_color;
void main() {
    // Pixel coords (top-left origin, Y-down) → Vulkan NDC (Y-down).
    vec2 ndc = vec2(
        a_pos.x / pc.u_resolution.x * 2.0 - 1.0,
        a_pos.y / pc.u_resolution.y * 2.0 - 1.0
    );
    gl_Position = vec4(ndc, 0.0, 1.0);
    v_uv = a_uv;
    v_color = a_color;
}
)";

constexpr const char* kFragGlsl = R"(
#version 460
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color;
layout(location = 0) out vec4 outColor;
layout(binding = 0) uniform sampler2D u_atlas;
float median(vec3 v) {
    return max(min(v.r, v.g), min(max(v.r, v.g), v.b));
}
void main() {
    // MSDF atlas: signed distance is the median of the RGB channels.
    vec3 sd = texture(u_atlas, v_uv).rgb;
    float dist = median(sd) - 0.5;
    float w = fwidth(dist);
    float alpha = smoothstep(-w, w, dist);
    outColor = vec4(v_color.rgb, v_color.a * alpha);
}
)";
} // namespace

#ifndef VOLCANO_WEB
void TextRendererVk::init() {
    const vk::Device device = svcs_->device();
    const auto renderPass = svcs_->renderPass();
    const auto samples = svcs_->samples();
    device_ = device;
    allocator_ = svcs_->allocator();

    initFonts();

    // --- Vulkan pipeline for textured quads ---

    // Descriptor set layout: one combined image sampler (binding 0).
    vk::DescriptorSetLayoutBinding binding{};
    binding.setBinding(0)
           .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
           .setDescriptorCount(1)
           .setStageFlags(vk::ShaderStageFlagBits::eFragment);
    vk::DescriptorSetLayoutCreateInfo dslci{};
    dslci.setBindings(binding);
    descSetLayout_ = device.createDescriptorSetLayoutUnique(dslci);

    // Descriptor pool for the atlas texture.
    vk::DescriptorPoolSize poolSize{};
    poolSize.setType(vk::DescriptorType::eCombinedImageSampler)
            .setDescriptorCount(1);
    vk::DescriptorPoolCreateInfo dpci{};
    dpci.setPoolSizes(poolSize)
        .setMaxSets(1)
        .setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet);
    descPool_ = device.createDescriptorPoolUnique(dpci);

    // Allocate descriptor set.
    vk::DescriptorSetLayout layouts[] = { descSetLayout_.get() };
    vk::DescriptorSetAllocateInfo dsai{};
    dsai.setDescriptorPool(descPool_.get())
        .setSetLayouts(layouts);
    auto sets = device.allocateDescriptorSets(dsai);
    descSet_ = sets[0];

    // Sampler.
    vk::SamplerCreateInfo sci{};
    sci.setMagFilter(vk::Filter::eLinear)
       .setMinFilter(vk::Filter::eLinear)
       .setMipmapMode(vk::SamplerMipmapMode::eLinear)
       .setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
       .setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
       .setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
       .setBorderColor(vk::BorderColor::eFloatTransparentBlack)
       .setUnnormalizedCoordinates(VK_FALSE);
    sampler_ = device.createSamplerUnique(sci);

    // Pipeline layout.
    vk::PushConstantRange pc{};
    pc.setStageFlags(vk::ShaderStageFlagBits::eVertex)
       .setOffset(0).setSize(sizeof(float) * 2);
    vk::PipelineLayoutCreateInfo plci{};
    plci.setSetLayouts(descSetLayout_.get())
        .setPushConstantRanges(pc);
    pipelineLayout_ = device.createPipelineLayoutUnique(plci);

    // Shaders.
    auto vertSpv = core::ShaderModule::compileGlsl(kVertGlsl, "vert");
    auto fragSpv = core::ShaderModule::compileGlsl(kFragGlsl, "frag");
    core::ShaderModule vertMod(device, vertSpv);
    core::ShaderModule fragMod(device, fragSpv);

    vk::PipelineShaderStageCreateInfo stages[2];
    stages[0].setStage(vk::ShaderStageFlagBits::eVertex)
             .setModule(vertMod.handle()).setPName("main");
    stages[1].setStage(vk::ShaderStageFlagBits::eFragment)
             .setModule(fragMod.handle()).setPName("main");

    // Vertex input: pos(2f), uv(2f), color(4f) = 32 bytes
    vk::VertexInputBindingDescription vbind{};
    vbind.setBinding(0).setStride(sizeof(TextVertex))
         .setInputRate(vk::VertexInputRate::eVertex);
    vk::VertexInputAttributeDescription vattrs[3];
    vattrs[0].setLocation(0).setBinding(0)
             .setFormat(vk::Format::eR32G32Sfloat).setOffset(0);
    vattrs[1].setLocation(1).setBinding(0)
             .setFormat(vk::Format::eR32G32Sfloat)
             .setOffset(offsetof(TextVertex, u));
    vattrs[2].setLocation(2).setBinding(0)
             .setFormat(vk::Format::eR32G32B32A32Sfloat)
             .setOffset(offsetof(TextVertex, r));

    vk::PipelineVertexInputStateCreateInfo visci{};
    visci.setVertexBindingDescriptions(vbind)
         .setVertexAttributeDescriptions(vattrs);

    vk::PipelineInputAssemblyStateCreateInfo iaci{};
    iaci.setTopology(vk::PrimitiveTopology::eTriangleList);

    vk::PipelineViewportStateCreateInfo vsci{};
    vsci.setViewportCount(1).setScissorCount(1);

    vk::PipelineRasterizationStateCreateInfo rsci{};
    rsci.setLineWidth(1.0f).setPolygonMode(vk::PolygonMode::eFill)
        .setCullMode(vk::CullModeFlagBits::eNone);

    vk::PipelineMultisampleStateCreateInfo msci{};
    msci.setRasterizationSamples(samples);

    vk::PipelineDepthStencilStateCreateInfo depthState{};
    depthState.setDepthTestEnable(false).setDepthWriteEnable(false);

    vk::PipelineColorBlendAttachmentState att{};
    att.setBlendEnable(true)
       .setSrcColorBlendFactor(vk::BlendFactor::eSrcAlpha)
       .setDstColorBlendFactor(vk::BlendFactor::eOneMinusSrcAlpha)
       .setColorBlendOp(vk::BlendOp::eAdd)
       .setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
       .setDstAlphaBlendFactor(vk::BlendFactor::eOneMinusSrcAlpha)
       .setColorWriteMask(vk::ColorComponentFlagBits::eR
                        | vk::ColorComponentFlagBits::eG
                        | vk::ColorComponentFlagBits::eB
                        | vk::ColorComponentFlagBits::eA);
    vk::PipelineColorBlendStateCreateInfo cbsci{};
    cbsci.setAttachments(att);

    vk::DynamicState dynStates[] = { vk::DynamicState::eViewport,
                                     vk::DynamicState::eScissor };
    vk::PipelineDynamicStateCreateInfo dsci{};
    dsci.setDynamicStates(dynStates);

    vk::GraphicsPipelineCreateInfo gpci{};
    gpci.setStages(stages)
        .setPVertexInputState(&visci)
        .setPInputAssemblyState(&iaci)
        .setPViewportState(&vsci)
        .setPRasterizationState(&rsci)
        .setPMultisampleState(&msci)
        .setPDepthStencilState(&depthState)
        .setPColorBlendState(&cbsci)
        .setPDynamicState(&dsci)
        .setLayout(pipelineLayout_.get())
        .setRenderPass(renderPass);

    auto rv = device.createGraphicsPipelineUnique({}, gpci);
    pipeline_ = std::move(rv.value);
    inited_ = true;
}
void TextRendererVk::ensureScratch(size_t vertexBytes, size_t indexBytes) {
    // Ring-buffered: ensure total capacity is enough for the current frame.
    if (vertexBytes > vbCapacity_) {
        size_t newSize = std::max<size_t>(65536, vertexBytes * 2);
        core::BufferDesc bdesc{};
        bdesc.size = newSize;
        bdesc.usage = core::BufferUsage::Vertex;
        bdesc.hostVisible = true;
        scratchVB_ = core::Buffer(allocator_, bdesc);
        vbCapacity_ = newSize;
    }
    if (indexBytes > ibCapacity_) {
        size_t newSize = std::max<size_t>(65536, indexBytes * 2);
        core::BufferDesc bdesc{};
        bdesc.size = newSize;
        bdesc.usage = core::BufferUsage::Index;
        bdesc.hostVisible = true;
        scratchIB_ = core::Buffer(allocator_, bdesc);
        ibCapacity_ = newSize;
    }
}
void TextRendererVk::prepareAtlasGpu() {
    if (atlasUploaded_ || !fontFace_) return;
    auto* atlas = fontManager_->getCurrentAtlas(fontFace_);
    prepareAtlasGlyphs();
    // Persist freshly generated atlases so the next process skips
    // msdfgen entirely. Atlases restored from the on-disk cache aren't
    // re-saved (resized per-size entries share the template's bins and
    // don't need persisting).
    if (atlas && !atlas->loadedFromDisk)
        atlas->save(fontManager_.get(), fontFace_);
    uploadAtlas();
    atlasUploaded_ = true;
    atlasGlyphCount_ = fontManager_->glyph_map.size();
}
void TextRendererVk::syncAtlas() {
    if (!atlasDirty_ || !atlasUploaded_) return;
    uploadAtlas();
    atlasDirty_ = false;
    atlasGlyphCount_ = fontManager_->glyph_map.size();
}
void TextRendererVk::uploadAtlas() {
    const vk::Queue queue = svcs_->graphicsQueue();
    const vk::CommandPool pool = svcs_->graphicsPool();
    // Get the atlas (populated with glyphs).
    auto* atlas = fontManager_->getCurrentAtlas(fontFace_);
    if (!atlas || !atlas->pixels) return;

    atlasWidth_ = (int)atlas->width;
    atlasHeight_ = (int)atlas->height;

    if (!atlasUploaded_) {
        // Create the Vulkan image (RGBA8_UNORM for the MSDF atlas).
        core::ImageDesc idesc{};
        idesc.format = vk::Format::eR8G8B8A8Unorm;
        idesc.extent = vk::Extent2D{uint32_t(atlasWidth_), uint32_t(atlasHeight_)};
        idesc.usage = vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eSampled;
        idesc.tiling = vk::ImageTiling::eOptimal;
        atlasImage_ = core::Image(allocator_, idesc);

        // Create image view.
        vk::ImageViewCreateInfo ivci{};
        ivci.setImage(atlasImage_.handle())
            .setViewType(vk::ImageViewType::e2D)
            .setFormat(vk::Format::eR8G8B8A8Unorm)
            .setSubresourceRange(vk::ImageSubresourceRange{
                vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});
        atlasView_ = device_.createImageViewUnique(ivci);
    }

    // Create a staging buffer and copy atlas pixels.
    size_t pixelBytes = size_t(atlasWidth_) * size_t(atlasHeight_) * 4;
    core::BufferDesc sdesc{};
    sdesc.size = pixelBytes;
    sdesc.usage = core::BufferUsage::Staging;
    sdesc.hostVisible = true;
    core::Buffer staging(allocator_, sdesc);
    std::memcpy(staging.mappedData(), atlas->pixels, pixelBytes);

    // Use a one-time command buffer (OUTSIDE any render pass).
    vk::CommandBufferAllocateInfo cbai{};
    cbai.setCommandPool(pool)
        .setLevel(vk::CommandBufferLevel::ePrimary)
        .setCommandBufferCount(1);
    auto cmds = device_.allocateCommandBuffers(cbai);
    vk::CommandBuffer cmd = cmds[0];

    vk::CommandBufferBeginInfo cbbi{};
    cbbi.setFlags(vk::CommandBufferUsageFlagBits::eOneTimeSubmit);
    cmd.begin(cbbi);

    // Transition image to transfer dst (ShaderReadOnly on re-upload).
    core::Image::transitionLayout(cmd, atlasImage_.handle(),
        vk::Format::eR8G8B8A8Unorm,
        atlasUploaded_ ? vk::ImageLayout::eShaderReadOnlyOptimal
                       : vk::ImageLayout::eUndefined,
        vk::ImageLayout::eTransferDstOptimal);

    // Copy buffer to image.
    vk::BufferImageCopy region{};
    region.setBufferOffset(0)
          .setBufferRowLength(atlasWidth_)
          .setBufferImageHeight(atlasHeight_)
          .setImageSubresource(vk::ImageSubresourceLayers{
              vk::ImageAspectFlagBits::eColor, 0, 0, 1})
          .setImageOffset(vk::Offset3D{0, 0, 0})
          .setImageExtent(vk::Extent3D{uint32_t(atlasWidth_), uint32_t(atlasHeight_), 1});
    cmd.copyBufferToImage(staging.handle(), atlasImage_.handle(),
                          vk::ImageLayout::eTransferDstOptimal, region);

    // Transition image to shader read.
    core::Image::transitionLayout(cmd, atlasImage_.handle(),
        vk::Format::eR8G8B8A8Unorm,
        vk::ImageLayout::eTransferDstOptimal,
        vk::ImageLayout::eShaderReadOnlyOptimal);

    cmd.end();

    // Submit and wait.
    vk::SubmitInfo submitInfo{};
    submitInfo.setCommandBuffers(cmd);
    queue.submit(submitInfo);
    queue.waitIdle();

    // Free the command buffer.
    device_.freeCommandBuffers(pool, cmd);

    if (!atlasUploaded_) {
        // Update descriptor set (image/view are stable across re-uploads).
        vk::DescriptorImageInfo dii{};
        dii.setSampler(sampler_.get())
           .setImageView(atlasView_.get())
           .setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);
        vk::WriteDescriptorSet wds{};
        wds.setDstSet(descSet_)
           .setDstBinding(0)
           .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
           .setImageInfo(dii);
        device_.updateDescriptorSets(wds, {});
    }
}
std::unique_ptr<TextRenderer> makeTextVk(render::VulkanGpuServices& svcs) {
    auto p = std::make_unique<TextRendererVk>(svcs);
    p->init();
    return p;
}
#endif

} // namespace volcano::text

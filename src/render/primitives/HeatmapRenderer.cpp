// volcano/render/primitives/HeatmapRenderer.cpp
#include "volcano/render/primitives/HeatmapRenderer.hpp"
#include "../VkFactory.hpp"
#include "../VulkanGpuServices.hpp"
#include <volcano/core/PipelineCache.hpp>
#include <volcano/core/DescriptorPool.hpp>
#include <volcano/core/CommandBuffer.hpp>
#include <volcano/plot/Transform.hpp>
#include <volcano/plot/Colormap.hpp>
#include "../shaders/TransformGlsl.hpp"
#include "../shaders/QuadVertGlsl.hpp"
#include <array>
#include <format>
#include <stdexcept>
#include <string>
#include <volcano/core/ShaderModule.hpp>
#include <volcano/core/Image.hpp>

#include "HeatmapRendererInternal.hpp"

namespace volcano::render::primitives {

void HeatmapRendererVk::init() {
    const vk::Device device = svcs_->device();
    const auto renderPass = svcs_->renderPass();
    const auto samples = svcs_->samples();
    auto& cache = svcs_->pipelineCache();
    auto& descPool = svcs_->descPool();
    device_ = device;
    device_ = device;
    auto vertSrc = std::string(shaders::kQuadVertHead) + shaders::kScaleFn +
                   shaders::kProjFn + shaders::kQuadVertMain;
    auto fragSrc = std::string(kFragHead) + shaders::kScaleInvFn +
                   shaders::kProjFn + shaders::kProjInvFn + kFragMain;
    auto v = core::ShaderModule::compileGlsl(vertSrc, "vert");
    auto f = core::ShaderModule::compileGlsl(fragSrc, "frag");
    vert_ = core::ShaderModule(device, v);
    frag_ = core::ShaderModule(device, f);

    // Descriptor set layout: 2 combined image samplers.
    vk::DescriptorSetLayoutBinding bindings[2];
    bindings[0].setBinding(0).setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
               .setDescriptorCount(1).setStageFlags(vk::ShaderStageFlagBits::eFragment);
    bindings[1].setBinding(1).setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
               .setDescriptorCount(1).setStageFlags(vk::ShaderStageFlagBits::eFragment);
    vk::DescriptorSetLayoutCreateInfo dslci;
    dslci.setBindings(bindings);
    descLayout_ = device.createDescriptorSetLayoutUnique(dslci);

    vk::PushConstantRange pc;
    pc.setStageFlags(vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment)
       .setOffset(0).setSize(sizeof(float) * 26);
    vk::PipelineLayoutCreateInfo plci;
    plci.setSetLayouts(descLayout_.get()).setPushConstantRanges(pc);
    pipelineLayout_ = device.createPipelineLayoutUnique(plci);

    vk::PipelineShaderStageCreateInfo stages[2];
    stages[0].setStage(vk::ShaderStageFlagBits::eVertex).setModule(vert_.handle()).setPName("main");
    stages[1].setStage(vk::ShaderStageFlagBits::eFragment).setModule(frag_.handle()).setPName("main");

    vk::VertexInputBindingDescription bind{0, sizeof(float)*2, vk::VertexInputRate::eVertex};
    vk::VertexInputAttributeDescription attr{0, 0, vk::Format::eR32G32Sfloat, 0};
    vk::PipelineVertexInputStateCreateInfo visci;
    visci.setVertexBindingDescriptions(bind).setVertexAttributeDescriptions(attr);

    vk::PipelineInputAssemblyStateCreateInfo iaci;
    iaci.setTopology(vk::PrimitiveTopology::eTriangleList);

    vk::PipelineViewportStateCreateInfo vsci;
    vsci.setViewportCount(1).setScissorCount(1);

    vk::PipelineRasterizationStateCreateInfo rsci{};
    rsci.setLineWidth(1.0f).setPolygonMode(vk::PolygonMode::eFill).setCullMode(vk::CullModeFlagBits::eNone);

    vk::PipelineMultisampleStateCreateInfo msci;
    msci.setRasterizationSamples(samples);

    // Depth testing disabled (2D overlay).
    vk::PipelineDepthStencilStateCreateInfo depthState{};
    depthState.setDepthTestEnable(false).setDepthWriteEnable(false);

    vk::PipelineColorBlendAttachmentState att;
    att.setBlendEnable(true)
       .setSrcColorBlendFactor(vk::BlendFactor::eSrcAlpha)
       .setDstColorBlendFactor(vk::BlendFactor::eOneMinusSrcAlpha)
       .setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
       .setDstAlphaBlendFactor(vk::BlendFactor::eOneMinusSrcAlpha)
       .setColorWriteMask(vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                          vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA);
    vk::PipelineColorBlendStateCreateInfo cbsci;
    cbsci.setAttachments(att);

    std::vector<vk::DynamicState> dyn = { vk::DynamicState::eViewport, vk::DynamicState::eScissor };
    vk::PipelineDynamicStateCreateInfo dsci;
    dsci.setDynamicStates(dyn);

    vk::GraphicsPipelineCreateInfo gpci;
    gpci.setStages(stages).setPVertexInputState(&visci).setPInputAssemblyState(&iaci)
        .setPViewportState(&vsci).setPRasterizationState(&rsci).setPMultisampleState(&msci)
        .setPDepthStencilState(&depthState)
        .setPColorBlendState(&cbsci).setPDynamicState(&dsci)
        .setLayout(pipelineLayout_.get()).setRenderPass(renderPass).setSubpass(0);

    auto res = device.createGraphicsPipelineUnique(cache.handle(), gpci);
    if (res.result != vk::Result::eSuccess) throw std::runtime_error("Heatmap pipeline failed");
    pipeline_ = std::move(res.value);

    // Sampler
    vk::SamplerCreateInfo sci;
    sci.setMagFilter(vk::Filter::eLinear).setMinFilter(vk::Filter::eLinear)
       .setMipmapMode(vk::SamplerMipmapMode::eLinear)
       .setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
       .setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
       .setAddressModeW(vk::SamplerAddressMode::eClampToEdge);
    sampler_ = device.createSamplerUnique(sci);

    // Nearest sampler for the data grid (matplotlib imshow/pcolormesh
    // draw discrete cells, not interpolated values).
    sci.setMagFilter(vk::Filter::eNearest).setMinFilter(vk::Filter::eNearest)
       .setMipmapMode(vk::SamplerMipmapMode::eNearest);
    samplerNearest_ = device.createSamplerUnique(sci);

    // Allocate descriptor set
    descSet_ = descPool.allocate(descLayout_.get());

    // Upload fullscreen quad
    // (Stored in a static buffer — created at upload time with allocator.)
    inited_ = true;
}

void HeatmapRendererVk::upload(const plot::Grid2D& grid,
                             const plot::Colormap& cmap,
                             bool nanTransparent) {
    const vk::Device device = svcs_->device();
    const vk::Queue queue = svcs_->graphicsQueue();
    const vk::CommandPool pool = svcs_->graphicsPool();
    const VmaAllocator allocator = svcs_->allocator();
    nanTransparent_ = nanTransparent;
    rgbaMode_ = !grid.rgba.empty();
    const vk::Format gridFmt = rgbaMode_ ? vk::Format::eR8G8B8A8Unorm
                                         : vk::Format::eR32Sfloat;
    // Upload grid as R32_SFLOAT (scalar) or R8G8B8A8_UNORM (RGBA image).
    {
        core::ImageDesc idesc{};
        idesc.format = gridFmt;
        idesc.extent = vk::Extent2D{grid.width, grid.height};
        idesc.usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst;
        idesc.tiling = vk::ImageTiling::eOptimal;
        gridImage_ = core::Image(allocator, idesc);

        // Staging buffer + copy
        core::BufferDesc bdesc{};
        bdesc.size = rgbaMode_ ? grid.rgba.size() * sizeof(uint32_t)
                               : grid.values.size() * sizeof(float);
        bdesc.usage = core::BufferUsage::Staging;
        bdesc.hostVisible = true;
        core::Buffer staging(allocator, bdesc);
        std::memcpy(staging.mappedData(),
                    rgbaMode_ ? static_cast<const void*>(grid.rgba.data())
                              : static_cast<const void*>(grid.values.data()),
                    bdesc.size);

        core::OneTimeCommands cmd(device, pool, queue);
        vk::BufferImageCopy region{};
        region.setBufferOffset(0)
              .setBufferRowLength(grid.width)
              .setBufferImageHeight(grid.height)
              .setImageSubresource(vk::ImageSubresourceLayers{}
                  .setAspectMask(vk::ImageAspectFlagBits::eColor)
                  .setMipLevel(0).setBaseArrayLayer(0).setLayerCount(1))
              .setImageOffset({0,0,0})
              .setImageExtent({grid.width, grid.height, 1});
        // Transition to transfer dst
        core::Image::transitionLayout(cmd.handle(), gridImage_.handle(),
            gridFmt, vk::ImageLayout::eUndefined,
            vk::ImageLayout::eTransferDstOptimal);
        cmd.handle().copyBufferToImage(staging.handle(), gridImage_.handle(),
            vk::ImageLayout::eTransferDstOptimal, region);
        // Transition to shader read
        core::Image::transitionLayout(cmd.handle(), gridImage_.handle(),
            gridFmt, vk::ImageLayout::eTransferDstOptimal,
            vk::ImageLayout::eShaderReadOnlyOptimal);
    }
    {
        vk::ImageViewCreateInfo vci{};
        vci.setImage(gridImage_.handle()).setViewType(vk::ImageViewType::e2D)
           .setFormat(gridFmt)
           .setSubresourceRange(vk::ImageSubresourceRange{}
               .setAspectMask(vk::ImageAspectFlagBits::eColor)
               .setBaseMipLevel(0).setLevelCount(1)
               .setBaseArrayLayer(0).setLayerCount(1));
        gridView_ = device.createImageViewUnique(vci);
    }

    // Build colormap LUT as RGBA8 1D texture (256 entries).
    constexpr uint32_t kLutSize = 256;
    std::vector<uint8_t> lut(kLutSize * 4);
    for (uint32_t i = 0; i < kLutSize; ++i) {
        float t = float(i) / float(kLutSize - 1);
        auto c = cmap.sample(t);
        lut[i*4+0] = uint8_t(c.r * 255.0f);
        lut[i*4+1] = uint8_t(c.g * 255.0f);
        lut[i*4+2] = uint8_t(c.b * 255.0f);
        lut[i*4+3] = uint8_t(c.a * 255.0f);
    }
    {
        core::ImageDesc idesc{};
        idesc.format = vk::Format::eR8G8B8A8Unorm;
        idesc.extent = vk::Extent2D{kLutSize, 1};
        idesc.usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst;
        idesc.tiling = vk::ImageTiling::eOptimal;
        cmapImage_ = core::Image(allocator, idesc);

        core::BufferDesc bdesc{};
        bdesc.size = lut.size();
        bdesc.usage = core::BufferUsage::Staging;
        bdesc.hostVisible = true;
        core::Buffer staging(allocator, bdesc);
        std::memcpy(staging.mappedData(), lut.data(), lut.size());

        core::OneTimeCommands cmd(device, pool, queue);
        vk::BufferImageCopy region{};
        region.setBufferOffset(0)
              .setBufferRowLength(kLutSize)
              .setBufferImageHeight(1)
              .setImageSubresource(vk::ImageSubresourceLayers{}
                  .setAspectMask(vk::ImageAspectFlagBits::eColor)
                  .setMipLevel(0).setBaseArrayLayer(0).setLayerCount(1))
              .setImageOffset({0,0,0})
              .setImageExtent({kLutSize, 1, 1});
        core::Image::transitionLayout(cmd.handle(), cmapImage_.handle(),
            vk::Format::eR8G8B8A8Unorm, vk::ImageLayout::eUndefined,
            vk::ImageLayout::eTransferDstOptimal);
        cmd.handle().copyBufferToImage(staging.handle(), cmapImage_.handle(),
            vk::ImageLayout::eTransferDstOptimal, region);
        core::Image::transitionLayout(cmd.handle(), cmapImage_.handle(),
            vk::Format::eR8G8B8A8Unorm, vk::ImageLayout::eTransferDstOptimal,
            vk::ImageLayout::eShaderReadOnlyOptimal);
    }
    {
        vk::ImageViewCreateInfo vci{};
        vci.setImage(cmapImage_.handle()).setViewType(vk::ImageViewType::e2D)
           .setFormat(vk::Format::eR8G8B8A8Unorm)
           .setSubresourceRange(vk::ImageSubresourceRange{}
               .setAspectMask(vk::ImageAspectFlagBits::eColor)
               .setBaseMipLevel(0).setLevelCount(1)
               .setBaseArrayLayer(0).setLayerCount(1));
        cmapView_ = device.createImageViewUnique(vci);
    }

    // Upload fullscreen quad vertices
    {
        core::BufferDesc bdesc{};
        bdesc.size = sizeof(shaders::kQuadVerts);
        bdesc.usage = core::BufferUsage::Vertex;
        quadBuffer_ = core::Buffer(allocator, bdesc);
        quadBuffer_.upload(device, queue, pool,
                           std::as_bytes(std::span{shaders::kQuadVerts, 12}));
    }

    // mpl imshow interpolation: bilinear binds the linear sampler;
    // antialiased/auto are approximated by bilinear (mpl maps them to
    // its auto/hanning resampler); bicubic is done with texelFetch in
    // the shader so the sampler filter is irrelevant.
    if (grid.interpolation == "bilinear" || grid.interpolation == "antialiased" ||
        grid.interpolation == "hanning") {
        interpMode_ = 1;
    } else if (grid.interpolation == "bicubic") {
        interpMode_ = 2;
    } else if (grid.interpolation == "nearest" || grid.interpolation == "none" ||
               grid.interpolation.empty()) {
        interpMode_ = 0;
    } else {
        throw std::invalid_argument(
            std::format("HeatmapRenderer: unsupported interpolation '{}'",
                        grid.interpolation));
    }

    // Update descriptor set
    vk::DescriptorImageInfo gridInfo{};
    gridInfo.setSampler(interpMode_ == 1 ? sampler_.get()
                                         : samplerNearest_.get())
            .setImageView(gridView_.get())
            .setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);
    vk::DescriptorImageInfo cmapInfo{};
    cmapInfo.setSampler(sampler_.get())
            .setImageView(cmapView_.get())
            .setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);
    vk::WriteDescriptorSet writes[2];
    writes[0].setDstSet(descSet_).setDstBinding(0)
             .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
             .setImageInfo(gridInfo);
    writes[1].setDstSet(descSet_).setDstBinding(1)
             .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
             .setImageInfo(cmapInfo);
    device.updateDescriptorSets(writes, {});

    // Store value range for draw
    valueMin_ = grid.valueRange.min;
    valueMax_ = grid.valueRange.max;
    gridXRange_ = grid.xRange;
    gridYRange_ = grid.yRange;
    originLower_ = grid.origin == "lower";
}

std::unique_ptr<HeatmapRenderer> makeHeatmapVk(VulkanGpuServices& svcs) {
    auto p = std::make_unique<HeatmapRendererVk>(svcs);
    p->init();
    return p;
}

} // namespace volcano::render::primitives

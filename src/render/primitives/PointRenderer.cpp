// volcano/render/primitives/PointRenderer.cpp — Vulkan impl
#include "volcano/render/primitives/PointRenderer.hpp"
#include "../VkFactory.hpp"
#include "../VulkanGpuServices.hpp"
#include "volcano/core/Device.hpp"
#include "volcano/core/DescriptorPool.hpp"
#include "volcano/core/PipelineCache.hpp"

#include <volcano/plot/Transform.hpp>
#include "../shaders/TransformGlsl.hpp"

#include <array>
#include <cstring>
#include <stdexcept>
#include <string>
#include <volcano/core/ShaderModule.hpp>

#include "PointRendererInternal.hpp"

namespace volcano::render::primitives {

void PointRendererVk::init() {
    const vk::Device device = svcs_->device();
    const auto renderPass = svcs_->renderPass();
    const auto samples = svcs_->samples();
    auto& cache = svcs_->pipelineCache();
    device_ = device;
    auto vertSrc = std::string(kVertHead) + shaders::kScaleFn +
                   shaders::kProjFn + kVertMain;
    auto vertSpv = core::ShaderModule::compileGlsl(vertSrc, "vert");
    auto fragSpv = core::ShaderModule::compileGlsl(kFragGlsl, "frag");
    vert_ = core::ShaderModule(device, vertSpv);
    frag_ = core::ShaderModule(device, fragSpv);

    vk::PipelineLayoutCreateInfo plci{};
    vk::PushConstantRange pc{};
    pc.setStageFlags(vk::ShaderStageFlagBits::eVertex |
                     vk::ShaderStageFlagBits::eFragment)
       .setOffset(0).setSize(sizeof(float) * 24);
    plci.setPushConstantRanges(pc);
    pipelineLayout_ = device.createPipelineLayoutUnique(plci);

    vk::PipelineShaderStageCreateInfo stages[2];
    stages[0].setStage(vk::ShaderStageFlagBits::eVertex).setModule(vert_.handle()).setPName("main");
    stages[1].setStage(vk::ShaderStageFlagBits::eFragment).setModule(frag_.handle()).setPName("main");

    vk::VertexInputBindingDescription binding{};
    binding.setBinding(0).setStride(sizeof(plot::Point2D)).setInputRate(vk::VertexInputRate::eVertex);
    vk::VertexInputAttributeDescription attrs[3];
    attrs[0].setLocation(0).setBinding(0).setFormat(vk::Format::eR32G32Sfloat).setOffset(0);
    attrs[1].setLocation(1).setBinding(1).setFormat(vk::Format::eR32G32B32A32Sfloat).setOffset(0);
    attrs[2].setLocation(2).setBinding(2).setFormat(vk::Format::eR32Sfloat).setOffset(0);

    vk::VertexInputBindingDescription bindings[3] = {
        {0, sizeof(plot::Point2D), vk::VertexInputRate::eVertex},
        {1, sizeof(plot::Color),   vk::VertexInputRate::eVertex},
        {2, sizeof(float),         vk::VertexInputRate::eVertex},
    };

    vk::PipelineVertexInputStateCreateInfo visci{};
    visci.setVertexBindingDescriptions(bindings).setVertexAttributeDescriptions(attrs);

    vk::PipelineInputAssemblyStateCreateInfo iaci{};
    iaci.setTopology(vk::PrimitiveTopology::ePointList);

    vk::PipelineViewportStateCreateInfo vsci{};
    vsci.setViewportCount(1).setScissorCount(1);

    vk::PipelineRasterizationStateCreateInfo rsci{};
    rsci.setPolygonMode(vk::PolygonMode::eFill)
        .setLineWidth(1.0f)
        .setCullMode(vk::CullModeFlagBits::eNone)
        .setFrontFace(vk::FrontFace::eCounterClockwise);

    vk::PipelineMultisampleStateCreateInfo msci{};
    msci.setRasterizationSamples(samples)
        .setSampleShadingEnable(false);

    // Depth testing disabled (2D overlay).
    vk::PipelineDepthStencilStateCreateInfo depthState{};
    depthState.setDepthTestEnable(false).setDepthWriteEnable(false);

    vk::PipelineColorBlendAttachmentState att{};
    att.setBlendEnable(true)
       .setSrcColorBlendFactor(vk::BlendFactor::eSrcAlpha)
       .setDstColorBlendFactor(vk::BlendFactor::eOneMinusSrcAlpha)
       .setColorBlendOp(vk::BlendOp::eAdd)
       .setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
       .setDstAlphaBlendFactor(vk::BlendFactor::eOneMinusSrcAlpha)
       .setAlphaBlendOp(vk::BlendOp::eAdd)
       .setColorWriteMask(vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                          vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA);

    vk::PipelineColorBlendStateCreateInfo cbsci{};
    cbsci.setLogicOpEnable(false).setAttachments(att);

    std::vector<vk::DynamicState> dyn = { vk::DynamicState::eViewport, vk::DynamicState::eScissor };
    vk::PipelineDynamicStateCreateInfo dsci{};
    dsci.setDynamicStates(dyn);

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
        .setRenderPass(renderPass)
        .setSubpass(0);

    // Shared pipeline cache requires external synchronization.
    std::lock_guard lock(core::pipelineCreationMutex());
    auto res = device.createGraphicsPipelineUnique(cache.handle(), gpci);
    if (res.result != vk::Result::eSuccess) throw std::runtime_error("Failed to create point pipeline");
    pipeline_ = std::move(res.value);
    inited_ = true;
}

void PointRendererVk::upload(std::span<const plot::Point2D> points,
                           std::span<const plot::Color> colors,
                           std::span<const float> sizes) {
    const vk::Device device = svcs_->device();
    const vk::Queue queue = svcs_->graphicsQueue();
    const vk::CommandPool pool = svcs_->graphicsPool();
    const VmaAllocator allocator = svcs_->allocator();
    allocator_ = allocator;
    core::BufferDesc pdesc{};
    pdesc.size = points.size_bytes();
    pdesc.usage = core::BufferUsage::VertexStorage;
    pdesc.hostVisible = true;   // dynamic data — in-place memcpy updates
    pointBuffer_ = core::Buffer(allocator, pdesc);
    pointBuffer_.upload(device, queue, pool,
                        std::as_bytes(std::span{points.data(), points.size()}));
    count_ = static_cast<uint32_t>(points.size());
    capacity_ = count_;

    core::BufferDesc cdesc{};
    cdesc.size = colors.size_bytes();
    cdesc.usage = core::BufferUsage::Vertex;
    cdesc.hostVisible = true;
    colorBuffer_ = core::Buffer(allocator, cdesc);
    colorBuffer_.upload(device, queue, pool,
                        std::as_bytes(std::span{colors.data(), colors.size()}));

    core::BufferDesc sdesc{};
    sdesc.size = sizes.size_bytes();
    sdesc.usage = core::BufferUsage::Vertex;
    sdesc.hostVisible = true;
    sizeBuffer_ = core::Buffer(allocator, sdesc);
    sizeBuffer_.upload(device, queue, pool,
                        std::as_bytes(std::span{sizes.data(), sizes.size()}));
}

void PointRendererVk::updatePoints(std::span<const plot::Point2D> points,
                                 std::span<const plot::Color> colors,
                                 std::span<const float> sizes) {
    if (!pendingDraw_ && points.size() <= capacity_) {
        std::memcpy(pointBuffer_.mappedData(), points.data(),
                    points.size_bytes());
        std::memcpy(colorBuffer_.mappedData(), colors.data(),
                    colors.size_bytes());
        std::memcpy(sizeBuffer_.mappedData(), sizes.data(),
                    sizes.size_bytes());
        count_ = static_cast<uint32_t>(points.size());
        return;
    }
    auto reallocUpload = [&](core::Buffer& buf, core::BufferUsage usage,
                             std::span<const std::byte> bytes) {
        // Retire instead of destroying: draw commands recorded earlier in
        // this frame may still reference the old buffer.
        retired_.push_back(std::move(buf));
        core::BufferDesc d{};
        d.size = bytes.size();
        d.usage = usage;
        d.hostVisible = true;
        buf = core::Buffer(allocator_, d);
        std::memcpy(buf.mappedData(), bytes.data(), bytes.size());
    };
    reallocUpload(pointBuffer_, core::BufferUsage::VertexStorage,
                  std::as_bytes(points));
    reallocUpload(colorBuffer_, core::BufferUsage::Vertex,
                  std::as_bytes(colors));
    reallocUpload(sizeBuffer_, core::BufferUsage::Vertex,
                  std::as_bytes(sizes));
    count_ = static_cast<uint32_t>(points.size());
    capacity_ = count_;
}

void PointRendererVk::draw(Cmd& cmd, plot::Rect2D rect,
                         const plot::Transform2D& transform, uint32_t pointCount,
                         MarkerParams marker) const {
    draw(cmd, rect, rect, transform, pointCount, marker);
}

void PointRendererVk::draw(Cmd& cmdRef, plot::Rect2D rect,
                         plot::Rect2D scissor,
                         const plot::Transform2D& transform,
                         uint32_t pointCount, MarkerParams marker) const {
    const auto cmd = vkCmd(cmdRef);
    if (!inited_ || pointCount == 0) return;

    struct PC {
        float viewMinX, viewMinY, viewSpanX, viewSpanY;
        float rectX, rectY, rectW, rectH;
        float sxCode, sxP1, sxP2, sxPad;
        float syCode, syP1, syP2, syPad;
        float prCode, thetaOff, thetaDir, prPad;
        float mCode, mFill, mSides, mAngle;
    } pc;
    pc.viewMinX = transform.view.x.min;
    pc.viewMinY = transform.view.y.min;
    pc.viewSpanX = transform.view.x.span();
    pc.viewSpanY = transform.view.y.span();
    pc.rectX = static_cast<float>(rect.x);
    pc.rectY = static_cast<float>(rect.y);
    pc.rectW = static_cast<float>(rect.width);
    pc.rectH = static_cast<float>(rect.height);
    pc.sxCode = static_cast<float>(static_cast<int>(transform.codeX()));
    pc.sxP1 = transform.scaleX.param1;
    pc.sxP2 = transform.scaleX.param2;
    pc.sxPad = transform.scaleX.param3;
    pc.syCode = static_cast<float>(static_cast<int>(transform.codeY()));
    pc.syP1 = transform.scaleY.param1;
    pc.syP2 = transform.scaleY.param2;
    pc.syPad = transform.scaleY.param3;
    pc.prCode = static_cast<float>(static_cast<int>(transform.projection.kind));
    pc.thetaOff = transform.projection.thetaOffset;
    pc.thetaDir = transform.projection.thetaDir;
    pc.mCode = marker.code;
    pc.mFill = marker.fill;
    pc.mSides = marker.numsides;
    pc.mAngle = marker.angle;

    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline_.get());
    cmd.pushConstants(pipelineLayout_.get(),
                      vk::ShaderStageFlagBits::eVertex |
                      vk::ShaderStageFlagBits::eFragment,
                      0, sizeof(PC), &pc);

    vk::Viewport vp;
    vp.setX(static_cast<float>(rect.x))
       .setY(static_cast<float>(rect.y))
       .setWidth(static_cast<float>(rect.width))
       .setHeight(static_cast<float>(rect.height))
       .setMinDepth(0.0f).setMaxDepth(1.0f);
    cmd.setViewport(0, vp);
    cmd.setScissor(0, vkScissor(scissor));

    std::array<vk::Buffer, 3> buffers = { pointBuffer_.handle(), colorBuffer_.handle(), sizeBuffer_.handle() };
    std::array<vk::DeviceSize, 3> offsets = {0,0,0};
    cmd.bindVertexBuffers(0, buffers, offsets);
    cmd.draw(pointCount, 1, 0, 0);
    pendingDraw_ = true;
}

std::unique_ptr<PointRenderer> makePointVk(VulkanGpuServices& svcs) {
    auto p = std::make_unique<PointRendererVk>(svcs);
    p->init();
    return p;
}

} // namespace volcano::render::primitives

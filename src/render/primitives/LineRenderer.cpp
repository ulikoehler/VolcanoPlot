// volcano/render/primitives/LineRenderer.cpp
#include "volcano/render/primitives/LineRenderer.hpp"
#include "../VkFactory.hpp"
#include "../VulkanGpuServices.hpp"
#include <volcano/core/PipelineCache.hpp>
#include <volcano/plot/Transform.hpp>
#include "../shaders/TransformGlsl.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <volcano/core/ShaderModule.hpp>

namespace volcano::render::primitives {

namespace {

constexpr const char* kVertHead = R"(
#version 460
layout(location = 0) in vec2 a_pos;
layout(push_constant) uniform PC {
    vec4 u_viewMinSpan;
    vec4 u_rect;
    vec4 u_color;
    vec4 u_scaleX;
    vec4 u_scaleY;
    vec4 u_proj;
    float u_width;
} pc;
layout(location = 0) out vec4 v_color;
)";

constexpr const char* kVertMain = R"(
void main() {
    vec2 p = projFwd(vec2(scaleFwd(a_pos.x, pc.u_scaleX),
                          scaleFwd(a_pos.y, pc.u_scaleY)),
                     pc.u_proj.xyz);
    // Map data coords to NDC [-1,1] — viewport handles pixel mapping.
    vec2 ndc = (p - pc.u_viewMinSpan.xy) / pc.u_viewMinSpan.zw * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    v_color = pc.u_color;
}
)";

constexpr const char* kFragGlsl = R"(
#version 460
layout(location = 0) in vec4 v_color;
layout(location = 0) out vec4 outColor;
void main() { outColor = v_color; }
)";

} // namespace

[[nodiscard]] inline vk::Rect2D vkScissor(plot::Rect2D r) noexcept {
    return {vk::Offset2D{r.x, r.y}, vk::Extent2D{r.width, r.height}};
}

class LineRendererVk final : public LineRenderer {
public:
    explicit LineRendererVk(VulkanGpuServices& svcs) : svcs_(&svcs) {}

    void init();
    void upload(std::span<const plot::Point2D> points,
                plot::Color color, float width) override;
    void draw(Cmd& cmd, plot::Rect2D rect,
              const plot::Transform2D& transform,
              uint32_t pointCount) const override;
    [[nodiscard]] GpuBuf pointBuffer() const noexcept override {
        return externalBuf_ ? externalBuf_ : GpuBuf(VkBuffer(pointBuffer_.handle()));
    }
    [[nodiscard]] uint32_t pointCount() const noexcept override { return count_; }
    void updatePoints(std::span<const plot::Point2D> points) override;
    void setStyle(plot::Color color, float width) override {
        color_ = color; width_ = width;
    }
    void bindExternalBuffer(GpuBuf buf, uint32_t count) override {
        externalBuf_ = buf;
        count_ = count;
        extOwner_.reset();
        hashValid_ = false;   // content unknown — never skip updates
    }

private:
    VulkanGpuServices* svcs_;
    vk::Device device_;
    core::ShaderModule vert_;
    core::ShaderModule frag_;
    vk::UniquePipelineLayout pipelineLayout_;
    vk::UniquePipeline pipeline_;
    core::Buffer pointBuffer_;
    GpuBuf externalBuf_ = 0;
    /// Keeps a shared-cache VkBuffer alive while externalBuf_ refers to
    /// it (nullptr for private pointBuffer_ / bindExternalBuffer users).
    std::shared_ptr<void> extOwner_;
    /// Content hash of the resident point data — updatePoints() skips
    /// the memcpy entirely when the series is unchanged (#9).
    uint64_t boundH1_ = 0, boundH2_ = 0;
    bool hashValid_ = false;
    VmaAllocator allocator_ = nullptr;
    plot::Color color_;
    float width_ = 1.0f;
    uint32_t count_ = 0;
    uint32_t capacity_ = 0;      ///< allocated point capacity
    bool inited_ = false;
};

void LineRendererVk::init() {
    const vk::Device device = svcs_->device();
    const auto renderPass = svcs_->renderPass();
    const auto samples = svcs_->samples();
    auto& cache = svcs_->pipelineCache();
    device_ = device;
    auto vertSrc = std::string(kVertHead) + shaders::kScaleFn +
                   shaders::kProjFn + kVertMain;
    auto v = core::ShaderModule::compileGlsl(vertSrc, "vert");
    auto f = core::ShaderModule::compileGlsl(kFragGlsl, "frag");
    vert_ = core::ShaderModule(device, v);
    frag_ = core::ShaderModule(device, f);

    vk::PushConstantRange pc;
    pc.setStageFlags(vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment)
       .setOffset(0).setSize(sizeof(float) * 25);
    vk::PipelineLayoutCreateInfo plci;
    plci.setPushConstantRanges(pc);
    pipelineLayout_ = device.createPipelineLayoutUnique(plci);

    vk::PipelineShaderStageCreateInfo stages[2];
    stages[0].setStage(vk::ShaderStageFlagBits::eVertex).setModule(vert_.handle()).setPName("main");
    stages[1].setStage(vk::ShaderStageFlagBits::eFragment).setModule(frag_.handle()).setPName("main");

    vk::VertexInputBindingDescription bind{0, sizeof(plot::Point2D), vk::VertexInputRate::eVertex};
    vk::VertexInputAttributeDescription attr{0, 0, vk::Format::eR32G32Sfloat, 0};
    vk::PipelineVertexInputStateCreateInfo visci;
    visci.setVertexBindingDescriptions(bind).setVertexAttributeDescriptions(attr);

    vk::PipelineInputAssemblyStateCreateInfo iaci;
    iaci.setTopology(vk::PrimitiveTopology::eLineStrip);

    vk::PipelineViewportStateCreateInfo vsci;
    vsci.setViewportCount(1).setScissorCount(1);

    vk::PipelineRasterizationStateCreateInfo rsci{};
    rsci.lineWidth = 1.0f; rsci.polygonMode = vk::PolygonMode::eFill;
    rsci.cullMode = vk::CullModeFlagBits::eNone;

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

    std::vector<vk::DynamicState> dyn = {
        vk::DynamicState::eViewport, vk::DynamicState::eScissor,
        vk::DynamicState::eLineWidth,
    };
    vk::PipelineDynamicStateCreateInfo dsci;
    dsci.setDynamicStates(dyn);

    vk::GraphicsPipelineCreateInfo gpci;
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

    auto res = device.createGraphicsPipelineUnique(cache.handle(), gpci);
    if (res.result != vk::Result::eSuccess) throw std::runtime_error("Line pipeline creation failed");
    pipeline_ = std::move(res.value);
    inited_ = true;
}

void LineRendererVk::upload(std::span<const plot::Point2D> points,
                          plot::Color color, float width) {
    allocator_ = svcs_->allocator();
    // Shared-series cache (#9): identical data across plots/figures
    // (e.g. per-language variants) uploads once. The renderer keeps the
    // buffer alive via extOwner_; updatePoints() detaches on change.
    uint64_t h1, h2;
    VulkanGpuServices::hashPointSeries(points, h1, h2);
    auto sh = svcs_->sharedPointSeries(points, h1, h2);
    externalBuf_ = sh.buf;
    extOwner_ = std::move(sh.owner);
    count_ = sh.count;
    capacity_ = 0;          // no private buffer while shared
    boundH1_ = sh.hash1; boundH2_ = sh.hash2; hashValid_ = true;
    color_ = color;
    width_ = width;
}

void LineRendererVk::updatePoints(std::span<const plot::Point2D> points) {
    uint64_t h1, h2;
    VulkanGpuServices::hashPointSeries(points, h1, h2);
    // Unchanged series: the resident buffer already holds these exact
    // bytes — skip the per-prepare memcpy entirely.
    if (hashValid_ && h1 == boundH1_ && h2 == boundH2_) {
        count_ = static_cast<uint32_t>(points.size());
        return;
    }
    // Changed data on a shared binding: keep it simple and correct —
    // detach to a private buffer rather than consulting the cache
    // again (streaming updates rarely repeat).
    if (extOwner_) {
        extOwner_.reset();
        externalBuf_ = 0;
        capacity_ = 0;
    }
    if (points.size() <= capacity_) {
        std::memcpy(pointBuffer_.mappedData(), points.data(),
                    points.size_bytes());
        count_ = static_cast<uint32_t>(points.size());
        boundH1_ = h1; boundH2_ = h2; hashValid_ = true;
        return;
    }
    core::BufferDesc d;
    d.size = points.size_bytes();
    d.usage = core::BufferUsage::VertexStorage;
    d.hostVisible = true;
    pointBuffer_ = core::Buffer(allocator_, d);
    std::memcpy(pointBuffer_.mappedData(), points.data(),
                points.size_bytes());
    count_ = static_cast<uint32_t>(points.size());
    capacity_ = count_;
    boundH1_ = h1; boundH2_ = h2; hashValid_ = true;
}

void LineRendererVk::draw(Cmd& cmdRef, plot::Rect2D rect,
                        const plot::Transform2D& transform, uint32_t pointCount) const {
    const auto cmd = vkCmd(cmdRef);
    if (!inited_ || pointCount < 2) return;
    struct PC {
        float viewMinX, viewMinY, viewSpanX, viewSpanY;  // u_viewMinSpan
        float rectX, rectY, rectW, rectH;                // u_rect
        float r, g, b, a;                                 // u_color
        float sxCode, sxP1, sxP2, sxPad;                  // u_scaleX
        float syCode, syP1, syP2, syPad;                  // u_scaleY
        float prCode, thetaOff, thetaDir, prPad;          // u_proj
        float width;                                      // u_width
    } pc{};
    pc.viewMinX = transform.view.x.min;
    pc.viewMinY = transform.view.y.min;
    pc.viewSpanX = transform.view.x.span();
    pc.viewSpanY = transform.view.y.span();
    pc.rectX = static_cast<float>(rect.x);
    pc.rectY = static_cast<float>(rect.y);
    pc.rectW = static_cast<float>(rect.width);
    pc.rectH = static_cast<float>(rect.height);
    pc.r = color_.r; pc.g = color_.g; pc.b = color_.b; pc.a = color_.a;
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
    pc.width = width_;

    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline_.get());
    cmd.setLineWidth(
        std::clamp(width_, 1.0f, svcs_->maxLineWidth()));
    cmd.pushConstants(pipelineLayout_.get(),
                      vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment,
                      0, sizeof(PC), &pc);
    vk::Viewport vp;
    vp.setX(static_cast<float>(rect.x))
       .setY(static_cast<float>(rect.y))
       .setWidth(static_cast<float>(rect.width))
       .setHeight(static_cast<float>(rect.height))
       .setMinDepth(0.0f).setMaxDepth(1.0f);
    cmd.setViewport(0, vp);
    cmd.setScissor(0, vkScissor(rect));

    std::array<vk::Buffer, 1> buf = { svcs_->vkBufferOf(
        externalBuf_ ? externalBuf_
                     : GpuBuf(VkBuffer(pointBuffer_.handle()))) };
    std::array<vk::DeviceSize, 1> off = {0};
    cmd.bindVertexBuffers(0, buf, off);
    cmd.draw(pointCount, 1, 0, 0);
}

std::unique_ptr<LineRenderer> makeLineVk(VulkanGpuServices& svcs) {
    auto p = std::make_unique<LineRendererVk>(svcs);
    p->init();
    return p;
}

} // namespace volcano::render::primitives

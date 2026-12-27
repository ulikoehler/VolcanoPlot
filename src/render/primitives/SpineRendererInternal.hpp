// src/render/primitives/SpineRendererInternal.hpp — GLSL sources, the
// Vk implementation class, and helpers shared across the
// SpineRenderer*.cpp translation units.
#pragma once

#include "volcano/render/primitives/SpineRenderer.hpp"
#include "volcano/plot/Path.hpp"
#include "../VkFactory.hpp"
#include "../VulkanGpuServices.hpp"
#include <volcano/core/PipelineCache.hpp>
#include <volcano/core/DescriptorPool.hpp>
#include <volcano/core/ShaderModule.hpp>

#include <vulkan/vulkan.hpp>
#include <vk_mem_alloc.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace volcano::render::primitives {

namespace {

struct LineVertex {
    float x, y;      // pixel position (top-left origin, Y-down)
    float r, g, b, a; // color
};

constexpr const char* kVertGlsl = R"(
#version 460
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec4 a_color;
layout(push_constant) uniform PC {
    vec2 u_resolution;
    float u_lineWidth;
} pc;
layout(location = 0) out vec4 v_color;
void main() {
    vec2 ndc = vec2(
        a_pos.x / pc.u_resolution.x * 2.0 - 1.0,
        a_pos.y / pc.u_resolution.y * 2.0 - 1.0
    );
    gl_Position = vec4(ndc, 0.0, 1.0);
    v_color = a_color;
}
)";

constexpr const char* kFragGlsl = R"(
#version 460
layout(location = 0) in vec4 v_color;
layout(location = 0) out vec4 outColor;
void main() {
    outColor = v_color;
}
)";

} // namespace

/// Convert the backend-neutral scissor to a vk::Rect2D (same top-left
/// convention — no Y-flip in scissor space).
[[nodiscard]] inline vk::Rect2D vkScissor(plot::Rect2D r) noexcept {
    return {vk::Offset2D{r.x, r.y}, vk::Extent2D{r.width, r.height}};
}

class SpineRendererVk final : public SpineRenderer {
public:
    explicit SpineRendererVk(VulkanGpuServices& svcs) : svcs_(&svcs) {}

    void init();

    void drawRect(Cmd& cmd, plot::Rect2D clip,
                  plot::Extent2D resolution,
                  plot::Rect2D rect, plot::Color color,
                  float lineWidth) override;
    void drawFilledRect(Cmd& cmd, plot::Rect2D clip,
                        plot::Extent2D resolution,
                        plot::Rect2D rect, plot::Color color) override;
    void resetScratch() override {
        scratchOffset_ = 0;
        retiredScratch_.clear();
    }
    void drawTicks(Cmd& cmd, plot::Rect2D clip,
                   plot::Extent2D resolution,
                   plot::Rect2D rect,
                   std::span<const float> positions,
                   plot::Color color, float tickLength,
                   bool yAxis, float dataMin, float dataMax,
                   float inFrac = 0.0f, bool farSide = false,
                   float tickWidth = 2.0f) override;
    void drawLineStrip(Cmd& cmd, plot::Rect2D clip,
                       plot::Extent2D resolution,
                       std::span<const plot::Point2D> points,
                       plot::Color color, float width) override;
    void drawTriangles(Cmd& cmd, plot::Rect2D clip,
                       plot::Extent2D resolution,
                       std::span<const plot::Point2D> triVerts,
                       plot::Color color) override;
    void drawTrianglesVC(Cmd& cmd, plot::Rect2D clip,
                         plot::Extent2D resolution,
                         std::span<const plot::Point2D> triVerts,
                         std::span<const plot::Color> colors) override;
    void drawTrianglesGpu(Cmd& cmd, plot::Rect2D clip,
                          plot::Extent2D resolution,
                          GpuBuf buffer, uint64_t byteOffset,
                          uint32_t vertexCount) override;

private:
    VulkanGpuServices* svcs_;
    vk::Device device_;
    VmaAllocator allocator_ = VK_NULL_HANDLE;
    core::ShaderModule vert_;
    core::ShaderModule frag_;
    vk::UniquePipelineLayout pipelineLayout_;
    vk::UniquePipeline pipeline_;        // line strip pipeline
    vk::UniquePipeline fillPipeline_;    // triangle list pipeline (filled rects)
    bool inited_ = false;

    /// Scratch vertex buffer (host-visible, ring-buffered).
    core::Buffer scratchVB_;
    /// Scratch buffers retired by ensureScratch growth this frame; kept
    /// alive because recorded draw commands still reference them.
    std::vector<core::Buffer> retiredScratch_;
    size_t scratchCapacity_ = 0;
    size_t scratchOffset_ = 0;

    void ensureScratch(size_t byteCount);
};
} // namespace volcano::render::primitives

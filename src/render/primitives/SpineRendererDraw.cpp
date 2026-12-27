// volcano/render/primitives/SpineRendererDraw.cpp — triangle/tick draws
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

#include "SpineRendererInternal.hpp"

namespace volcano::render::primitives {

void SpineRendererVk::drawTriangles(Cmd& cmdRef, plot::Rect2D clip,
                                  plot::Extent2D resolution,
                                  std::span<const plot::Point2D> triVerts,
                                  plot::Color color) {
    const auto cmd = vkCmd(cmdRef);
    if (!inited_ || triVerts.empty()) return;

    size_t count = triVerts.size();
    size_t byteSize = count * sizeof(LineVertex);
    ensureScratch(byteSize);

    auto* verts = reinterpret_cast<LineVertex*>(
        static_cast<char*>(scratchVB_.mappedData()) + scratchOffset_);
    for (size_t i = 0; i < count; ++i) {
        verts[i].x = triVerts[i].x;
        verts[i].y = triVerts[i].y;
        verts[i].r = color.r; verts[i].g = color.g;
        verts[i].b = color.b; verts[i].a = color.a;
    }

    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, fillPipeline_.get());

    struct PC { float w, h, lw; } pc{
        float(resolution.width), float(resolution.height), 1.0f};
    cmd.pushConstants(pipelineLayout_.get(), vk::ShaderStageFlagBits::eVertex,
                      0, sizeof(PC), &pc);

    vk::DeviceSize offsets[] = { scratchOffset_ };
    cmd.bindVertexBuffers(0, scratchVB_.handle(), offsets);

    vk::Viewport viewport{0, 0, float(resolution.width),
                          float(resolution.height), 0, 1};
    cmd.setViewport(0, viewport);
    cmd.setScissor(0, vkScissor(clip));

    cmd.draw(static_cast<uint32_t>(count), 1, 0, 0);

    scratchOffset_ += (byteSize + 15) & ~size_t(15);
}

void SpineRendererVk::drawTrianglesVC(
    Cmd& cmdRef, plot::Rect2D clip, plot::Extent2D resolution,
    std::span<const plot::Point2D> triVerts,
    std::span<const plot::Color> colors) {
    const auto cmd = vkCmd(cmdRef);
    if (!inited_ || triVerts.empty()) return;
    size_t count = triVerts.size();
    if (colors.size() < count) return;

    size_t byteSize = count * sizeof(LineVertex);
    ensureScratch(byteSize);

    auto* verts = reinterpret_cast<LineVertex*>(
        static_cast<char*>(scratchVB_.mappedData()) + scratchOffset_);
    for (size_t i = 0; i < count; ++i) {
        verts[i].x = triVerts[i].x;
        verts[i].y = triVerts[i].y;
        verts[i].r = colors[i].r; verts[i].g = colors[i].g;
        verts[i].b = colors[i].b; verts[i].a = colors[i].a;
    }

    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, fillPipeline_.get());

    struct PC { float w, h, lw; } pc{
        float(resolution.width), float(resolution.height), 1.0f};
    cmd.pushConstants(pipelineLayout_.get(), vk::ShaderStageFlagBits::eVertex,
                      0, sizeof(PC), &pc);

    vk::DeviceSize offsets[] = { scratchOffset_ };
    cmd.bindVertexBuffers(0, scratchVB_.handle(), offsets);

    vk::Viewport viewport{0, 0, float(resolution.width),
                          float(resolution.height), 0, 1};
    cmd.setViewport(0, viewport);
    cmd.setScissor(0, vkScissor(clip));

    cmd.draw(static_cast<uint32_t>(count), 1, 0, 0);

    scratchOffset_ += (byteSize + 15) & ~size_t(15);
}

void SpineRendererVk::drawTrianglesGpu(Cmd& cmdRef, plot::Rect2D clip,
                                     plot::Extent2D resolution,
                                     GpuBuf buffer,
                                     uint64_t byteOffset,
                                     uint32_t vertexCount) {
    const auto cmd = vkCmd(cmdRef);
    const auto buf = svcs_->vkBufferOf(buffer);
    if (!inited_ || vertexCount == 0 || !buf) return;

    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, fillPipeline_.get());

    struct PC { float w, h, lw; } pc{
        float(resolution.width), float(resolution.height), 1.0f};
    cmd.pushConstants(pipelineLayout_.get(), vk::ShaderStageFlagBits::eVertex,
                      0, sizeof(PC), &pc);

    cmd.bindVertexBuffers(0, buf, {vk::DeviceSize(byteOffset)});

    vk::Viewport viewport{0, 0, float(resolution.width),
                          float(resolution.height), 0, 1};
    cmd.setViewport(0, viewport);
    cmd.setScissor(0, vkScissor(clip));

    cmd.draw(vertexCount, 1, 0, 0);
}

void SpineRendererVk::drawTicks(Cmd& cmd, plot::Rect2D clip,
                              plot::Extent2D resolution,
                              plot::Rect2D rect, std::span<const float> positions,
                              plot::Color color, float tickLength,
                              bool yAxis, float dataMin, float dataMax,
                              float inFrac, bool farSide, float tickWidth) {
    if (!inited_ || positions.empty() || tickLength <= 0.0f) return;

    float range = dataMax - dataMin;
    if (range <= 0) return;

    std::vector<plot::Point2D> points;
    points.reserve(positions.size() * 2);

    // Tick segment: inner end at edge - d*len*inFrac (into the axes),
    // outer end at edge + d*len*(1-inFrac) (outward). d = outward sign.
    if (!yAxis) {
        // X-axis ticks at the bottom edge (or top edge when farSide).
        float edge = farSide ? rect.y : rect.y + rect.height;
        float d = farSide ? -1.0f : 1.0f; // outward direction
        for (float pos : positions) {
            float px = rect.x + (pos - dataMin) / range * rect.width;
            if (px < rect.x || px > rect.x + rect.width) continue;
            points.push_back({px, edge - d * tickLength * inFrac});
            points.push_back({px, edge + d * tickLength * (1.0f - inFrac)});
        }
    } else {
        // Y-axis ticks at the left edge (or right edge when farSide).
        float edge = farSide ? rect.x + rect.width : rect.x;
        float d = farSide ? 1.0f : -1.0f;
        for (float pos : positions) {
            float py = rect.y + rect.height - (pos - dataMin) / range * rect.height;
            if (py < rect.y || py > rect.y + rect.height) continue;
            points.push_back({edge - d * tickLength * inFrac, py});
            points.push_back({edge + d * tickLength * (1.0f - inFrac), py});
        }
    }

    if (points.empty()) return;

    for (size_t i = 0; i < points.size(); i += 2) {
        std::span<const plot::Point2D> seg(&points[i], 2);
        drawLineStrip(cmd, clip, resolution, seg, color, tickWidth);
    }
}

std::unique_ptr<SpineRenderer> makeSpineVk(VulkanGpuServices& svcs) {
    auto p = std::make_unique<SpineRendererVk>(svcs);
    p->init();
    return p;
}
} // namespace volcano::render::primitives

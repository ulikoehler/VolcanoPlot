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

#ifndef VOLCANO_WEB
void TextRendererVk::draw(render::Cmd& cmdRef, plot::Rect2D rect,
                        std::string_view text, float x, float y,
                        plot::Color color, float scale, float rotation,
                        plot::HAlign lineAlign, font_face* face) {
    const vk::CommandBuffer cmd = render::vkCmd(cmdRef);
    font_face* primary = face ? face : fontFace_;
    if (!inited_ || !primary || text.empty()) return;

    uint32_t rgba = (uint32_t(color.r * 255) << 24) |
                    (uint32_t(color.g * 255) << 16) |
                    (uint32_t(color.b * 255) << 8)  |
                    (uint32_t(color.a * 255));
    if (!shapeText(text, x, y, rgba, lineAlign, face)) return;

    auto* batch = static_cast<draw_list*>(batch_);

    // Atlas must have been uploaded via prepareAtlas() before any draw calls.
    if (!atlasUploaded_) return;

    // Convert glyb draw_vertex to our TextVertex.
    // glyb vertex: pos[3], uv[2], color(u32), shape(f32)
    // Our vertex: x, y, u, v, r, g, b, a
    size_t vertCount = batch->vertices.size();
    size_t idxCount = batch->indices.size();
    size_t vertBytes = vertCount * sizeof(TextVertex);
    size_t idxBytes = idxCount * sizeof(uint32_t);

    // Ring-buffer the scratch VB/IB so that multiple text draw calls in the
    // same frame don't overwrite each other (GPU reads the data later).
    if (vbOffset_ + vertBytes > vbCapacity_ ||
        ibOffset_ + idxBytes > ibCapacity_) {
        // Not enough room — grow the buffers (reallocates, losing prior frame
        // data, but we're mid-frame so that's a bug; for now just skip).
        // In practice the capacity is large enough for a full frame of text.
        ensureScratch(vbOffset_ + vertBytes, ibOffset_ + idxBytes);
    }

    // Convert vertices, applying scale and rotation around the text
    // origin (x, y). Glyph bitmaps are the fixed 16px reference size;
    // `scale` stretches the quads (GPU-side upsampling).
    // mpl rotation semantics: positive angles rotate counterclockwise
    // visually. Screen space is y-down, so visual CCW maps an offset
    // (dx, dy) to (dx·cosθ + dy·sinθ, −dx·sinθ + dy·cosθ).
    auto* dstVerts = static_cast<TextVertex*>(scratchVB_.mappedData()) + vbOffset_ / sizeof(TextVertex);
    float cosR = std::cos(rotation) * scale;
    float sinR = std::sin(rotation) * scale;
    for (size_t i = 0; i < vertCount; ++i) {
        const auto& sv = batch->vertices[i];
        float px = sv.pos[0];
        float py = sv.pos[1];
        // Scale + rotate (px, py) around origin (x, y).
        float dx = px - x;
        float dy = py - y;
        dstVerts[i].x = x + dx * cosR + dy * sinR;
        dstVerts[i].y = y - dx * sinR + dy * cosR;
        dstVerts[i].u = sv.uv[0];
        dstVerts[i].v = sv.uv[1];
        // glyb color is RGBA8 packed as uint32.
        uint32_t c = sv.color;
        dstVerts[i].r = ((c >> 24) & 0xff) / 255.0f;
        dstVerts[i].g = ((c >> 16) & 0xff) / 255.0f;
        dstVerts[i].b = ((c >> 8) & 0xff) / 255.0f;
        dstVerts[i].a = (c & 0xff) / 255.0f;
    }

    // Copy indices. No adjustment needed — the VB is bound at this draw's
    // vertex offset, so 0-based indices from glyb are correct.
    auto* dstIdx = static_cast<uint32_t*>(scratchIB_.mappedData()) + ibOffset_ / sizeof(uint32_t);
    std::memcpy(dstIdx, batch->indices.data(), idxBytes);

    // Advance ring buffer offsets.
    vbOffset_ += vertBytes;
    ibOffset_ += idxBytes;

    // Bind pipeline and descriptor set.
    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline_.get());
    cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
                           pipelineLayout_.get(), 0, descSet_, {});

    // Push constant: framebuffer resolution.
    struct PC { float w, h; } pc{float(rect.width), float(rect.height)};
    cmd.pushConstants(pipelineLayout_.get(), vk::ShaderStageFlagBits::eVertex,
                      0, sizeof(PC), &pc);

    // Bind vertex and index buffers with the correct offsets.
    cmd.bindVertexBuffers(0, scratchVB_.handle(), vk::DeviceSize(vbOffset_ - vertBytes));
    cmd.bindIndexBuffer(scratchIB_.handle(), vk::DeviceSize(ibOffset_ - idxBytes), vk::IndexType::eUint32);

    // Set viewport + scissor.
    vk::Viewport viewport{0, 0, float(rect.width), float(rect.height), 0, 1};
    cmd.setViewport(0, viewport);
    cmd.setScissor(0, vkScissor(rect));

    // Draw this text's indices only.
    cmd.drawIndexed(uint32_t(idxCount), 1, 0, 0, 0);
}
#endif

} // namespace volcano::text

// src/text/TextRendererInternal.hpp — internals shared by the
// TextRenderer*.cpp translation units (split from TextRenderer.cpp).
#pragma once

#include "volcano/text/TextRenderer.hpp"

#ifndef VOLCANO_WEB
#include "../render/VulkanGpuServices.hpp"
#include <volcano/core/Image.hpp>
#endif

namespace volcano::text {

#ifndef VOLCANO_WEB

// glyb draw_vertex layout: pos[3], uv[2], color(u32), shape(f32) = 28 bytes
// But we use a simplified vertex for our Vulkan pipeline.
struct TextVertex {
    float x, y;        // pixel position (screen-space, Y-down)
    float u, v;        // atlas UV
    float r, g, b, a;  // color
};

class TextRendererVk final : public TextRenderer {
public:
    explicit TextRendererVk(render::VulkanGpuServices& svcs)
        : svcs_(&svcs) {}

    void init();
    void prepareAtlasGpu() override;
    void resetScratch() override {
        vbOffset_ = 0;
        ibOffset_ = 0;
    }
    void draw(render::Cmd& cmd, plot::Rect2D rect,
              std::string_view text, float x, float y,
              plot::Color color, float scale = 1.0f,
              float rotation = 0.0f,
              plot::HAlign lineAlign = plot::HAlign::Left,
              font_face* face = nullptr) override;
    void syncAtlas() override;

private:
    void ensureScratch(size_t vertexBytes, size_t indexBytes);
    void uploadAtlas();

    render::VulkanGpuServices* svcs_ = nullptr;
    vk::Device device_ = VK_NULL_HANDLE;
    VmaAllocator allocator_ = VK_NULL_HANDLE;
    vk::UniquePipelineLayout pipelineLayout_;
    vk::UniquePipeline pipeline_;
    vk::UniqueDescriptorSetLayout descSetLayout_;
    vk::UniqueDescriptorPool descPool_;
    vk::DescriptorSet descSet_;
    vk::UniqueSampler sampler_;
    bool inited_ = false;

    core::Image atlasImage_;
    vk::UniqueImageView atlasView_;
    bool atlasUploaded_ = false;
    size_t atlasGlyphCount_ = 0;

    core::Buffer scratchVB_;
    core::Buffer scratchIB_;
    size_t vbCapacity_ = 0;
    size_t ibCapacity_ = 0;
    size_t vbOffset_ = 0;
    size_t ibOffset_ = 0;
};

[[nodiscard]] inline vk::Rect2D vkScissor(plot::Rect2D r) noexcept {
    return vk::Rect2D{
        vk::Offset2D{static_cast<int32_t>(r.x), static_cast<int32_t>(r.y)},
        vk::Extent2D{r.width, r.height}};
}

#endif // VOLCANO_WEB

} // namespace volcano::text

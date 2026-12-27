// src/render/primitives/HeatmapRendererInternal.hpp — GLSL sources, the
// Vk implementation class, and helpers shared across the
// HeatmapRenderer*.cpp translation units.
#pragma once

#include "volcano/render/primitives/HeatmapRenderer.hpp"
#include "../VkFactory.hpp"
#include "../VulkanGpuServices.hpp"
#include <volcano/core/PipelineCache.hpp>
#include <volcano/core/DescriptorPool.hpp>
#include <volcano/core/CommandBuffer.hpp>
#include <volcano/plot/Transform.hpp>
#include <volcano/plot/Colormap.hpp>
#include "../shaders/TransformGlsl.hpp"
#include <array>
#include <format>
#include <stdexcept>
#include <string>
#include <volcano/core/ShaderModule.hpp>
#include <volcano/core/Image.hpp>

namespace volcano::render::primitives {

namespace {

constexpr const char* kFragHead = R"(
#version 460
layout(set = 0, binding = 0) uniform sampler2D u_grid;
layout(set = 0, binding = 1) uniform sampler2D u_cmap;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_ndc;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PC {
    vec4 u_viewMinSpan;
    vec4 u_gridRange;
    vec4 u_scaleX;
    vec4 u_scaleY;
    vec4 u_proj;
    vec2 u_valueRange;
    float u_interp;  // 0 = nearest, 1 = bilinear, 2 = bicubic
    float u_rgba;    // 1 = grid texture is RGBA8 (sampled directly)
    float u_nanSkip; // 1 = NaN grid values render transparent
} pc;

// Catmull-Rom bicubic weights for fractional offset f (taps at -1..2).
vec4 crWeights(float f) {
    float f2 = f * f;
    float f3 = f2 * f;
    return vec4(-0.5 * f3 + f2 - 0.5 * f,
                 1.5 * f3 - 2.5 * f2 + 1.0,
                -1.5 * f3 + 2.0 * f2 + 0.5 * f,
                 0.5 * f3 - 0.5 * f2);
}

float bicubicSample(vec2 uv) {
    ivec2 sz = textureSize(u_grid, 0);
    vec2 tc = uv * vec2(sz) - 0.5;
    vec2 f = fract(tc);
    ivec2 base = ivec2(floor(tc));
    vec4 wx = crWeights(f.x);
    vec4 wy = crWeights(f.y);
    float acc = 0.0;
    for (int j = 0; j < 4; ++j) {
        int ty = clamp(base.y + j - 1, 0, sz.y - 1);
        for (int i = 0; i < 4; ++i) {
            int tx = clamp(base.x + i - 1, 0, sz.x - 1);
            acc += wx[i] * wy[j] * texelFetch(u_grid, ivec2(tx, ty), 0).r;
        }
    }
    return acc;
}

vec4 bicubicSample4(vec2 uv) {
    ivec2 sz = textureSize(u_grid, 0);
    vec2 tc = uv * vec2(sz) - 0.5;
    vec2 f = fract(tc);
    ivec2 base = ivec2(floor(tc));
    vec4 wx = crWeights(f.x);
    vec4 wy = crWeights(f.y);
    vec4 acc = vec4(0.0);
    for (int j = 0; j < 4; ++j) {
        int ty = clamp(base.y + j - 1, 0, sz.y - 1);
        for (int i = 0; i < 4; ++i) {
            int tx = clamp(base.x + i - 1, 0, sz.x - 1);
            acc += wx[i] * wy[j] * texelFetch(u_grid, ivec2(tx, ty), 0);
        }
    }
    return acc;
}
)";

constexpr const char* kFragMain = R"(
void main() {
    vec2 uv = v_uv;
    if (int(pc.u_proj.x + 0.5) != 0) {
        // Non-affine: recover the display-space point for this fragment
        // (v_ndc is the raw quad pos; the vertex y-flip is undone here),
        // invert the projection + scales to data coords, then to grid UV.
        vec2 disp = vec2((v_ndc.x + 1.0) * 0.5 * pc.u_viewMinSpan.z + pc.u_viewMinSpan.x,
                         (-v_ndc.y + 1.0) * 0.5 * pc.u_viewMinSpan.w + pc.u_viewMinSpan.y);
        vec2 pre = projInv(disp, pc.u_proj.xyz);
        vec2 data = vec2(scaleInv(pre.x, pc.u_scaleX),
                         scaleInv(pre.y, pc.u_scaleY));
        // mpl polar wraps theta mod 2pi so negative atan2 angles land in
        // the image's theta range instead of clipping to a half-disk.
        if (int(pc.u_proj.x + 0.5) == 1) {
            float dx = data.x - pc.u_gridRange.x;
            data.x = pc.u_gridRange.x + dx - floor(dx / 6.283185307179586) * 6.283185307179586;
        }
        uv.x = (data.x - pc.u_gridRange.x) / (pc.u_gridRange.y - pc.u_gridRange.x);
        float fy = (data.y - pc.u_gridRange.z) / (pc.u_gridRange.w - pc.u_gridRange.z);
        uv.y = pc.u_proj.w > 0.5 ? fy : 1.0 - fy;
        if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
            outColor = vec4(0.0);
            return;
        }
    }
    // mpl RGB(A) imshow: the texture holds color data directly.
    if (pc.u_rgba > 0.5) {
        outColor = pc.u_interp > 1.5 ? bicubicSample4(uv)
                                   : texture(u_grid, uv);
        return;
    }
    // nearest/bilinear differ only by the bound sampler's filter mode;
    // bicubic fetches texels explicitly.
    float v = pc.u_interp > 1.5 ? bicubicSample(uv)
                                : texture(u_grid, uv).r;
    if (pc.u_nanSkip > 0.5 && isnan(v)) {
        outColor = vec4(0.0);
        return;
    }
    float t = (v - pc.u_valueRange.x) / max(pc.u_valueRange.y - pc.u_valueRange.x, 1e-30);
    t = clamp(t, 0.0, 1.0);
    outColor = texture(u_cmap, vec2(t, 0.5));
}
)";



} // namespace

[[nodiscard]] inline vk::Rect2D vkScissor(plot::Rect2D r) noexcept {
    return {vk::Offset2D{r.x, r.y}, vk::Extent2D{r.width, r.height}};
}

class HeatmapRendererVk final : public HeatmapRenderer {
public:
    explicit HeatmapRendererVk(VulkanGpuServices& svcs) : svcs_(&svcs) {}

    void init();
    void upload(const plot::Grid2D& grid, const plot::Colormap& cmap,
                bool nanTransparent = false) override;
    void draw(Cmd& cmd, plot::Rect2D rect,
              const plot::Transform2D& transform) const override;

private:
    VulkanGpuServices* svcs_;
    vk::Device device_;
    core::ShaderModule vert_;
    core::ShaderModule frag_;
    vk::UniqueDescriptorSetLayout descLayout_;
    vk::UniquePipelineLayout pipelineLayout_;
    vk::UniquePipeline pipeline_;
    core::Image gridImage_;
    core::Image cmapImage_; // 1D colormap LUT
    vk::UniqueImageView gridView_;
    vk::UniqueImageView cmapView_;
    vk::UniqueSampler sampler_;
    vk::UniqueSampler samplerNearest_;
    vk::DescriptorSet descSet_;
    core::Buffer quadBuffer_;
    float valueMin_ = 0, valueMax_ = 1;
    plot::Range gridXRange_{0,1}, gridYRange_{0,1};
    bool originLower_ = false;
    /// mpl imshow interpolation: 0 = nearest, 1 = bilinear, 2 = bicubic.
    int interpMode_ = 0;
    /// RGB(A) imshow: the grid texture holds RGBA8 texels and is
    /// sampled directly (no colormap LUT).
    bool rgbaMode_ = false;
    /// pcolormesh-style NaN cells: sample as transparent instead of
    /// clamping to a LUT edge color.
    bool nanTransparent_ = false;
    bool inited_ = false;
};
} // namespace volcano::render::primitives

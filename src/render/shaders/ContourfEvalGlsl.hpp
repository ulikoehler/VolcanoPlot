// src/render/shaders/ContourfEvalGlsl.hpp — fragment shader for the
// per-pixel contourf band evaluator (ContourfEvalRenderer).
// Shared between the renderer and the VulkanGpuServices pipeline cache.
#pragma once

namespace volcano::render::shaders {

constexpr const char* kContourfFragHead = R"(
#version 460
layout(set = 0, binding = 0) uniform sampler2D u_grid;    // R32F field
layout(set = 0, binding = 1) uniform sampler2D u_bands;   // RGBA8 band LUT
layout(set = 0, binding = 2) uniform sampler2D u_levels;  // R32F boundaries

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
    float u_interp;    // unused (kept for PC layout parity)
    float u_rgba;      // unused
    float u_numLevels; // levels.size()
    float u_numBands;  // levels.size() - 1
} pc;
)";

constexpr const char* kContourfFragMain = R"(
// Manual bilinear on the data-index lattice: uv ∈ [0,1] maps to grid
// indices [0, w-1]×[0, h-1]; texelFetch avoids relying on optional
// linear filtering of R32F and matches the CPU path's edge-linear
// interpolation exactly.
float sampleField(vec2 uv) {
    ivec2 sz = textureSize(u_grid, 0);
    vec2 p = uv * vec2(float(sz.x - 1), float(sz.y - 1));
    vec2 f = floor(p);
    vec2 t = p - f;
    ivec2 i0 = ivec2(f);
    ivec2 i1 = min(i0 + ivec2(1), sz - ivec2(1));
    float v00 = texelFetch(u_grid, ivec2(i0.x, i0.y), 0).r;
    float v10 = texelFetch(u_grid, ivec2(i1.x, i0.y), 0).r;
    float v01 = texelFetch(u_grid, ivec2(i0.x, i1.y), 0).r;
    float v11 = texelFetch(u_grid, ivec2(i1.x, i1.y), 0).r;
    return mix(mix(v00, v10, t.x), mix(v01, v11, t.x), t.y);
}

void main() {
    vec2 uv = v_uv;
    if (int(pc.u_proj.x + 0.5) != 0) {
        // Non-affine: recover the display-space point for this fragment
        // and inverse-map to grid UV (same math as HeatmapRenderer).
        vec2 disp = vec2((v_ndc.x + 1.0) * 0.5 * pc.u_viewMinSpan.z + pc.u_viewMinSpan.x,
                         (-v_ndc.y + 1.0) * 0.5 * pc.u_viewMinSpan.w + pc.u_viewMinSpan.y);
        vec2 pre = projInv(disp, pc.u_proj.xyz);
        vec2 data = vec2(scaleInv(pre.x, pc.u_scaleX),
                         scaleInv(pre.y, pc.u_scaleY));
        if (int(pc.u_proj.x + 0.5) == 1) {
            float dx = data.x - pc.u_gridRange.x;
            data.x = pc.u_gridRange.x + dx - floor(dx / 6.283185307179586) * 6.283185307179586;
        }
        uv.x = (data.x - pc.u_gridRange.x) / (pc.u_gridRange.y - pc.u_gridRange.x);
        float fy = (data.y - pc.u_gridRange.z) / (pc.u_gridRange.w - pc.u_gridRange.z);
        uv.y = pc.u_proj.w > 0.5 ? fy : 1.0 - fy;
        if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
            discard;
        }
    }
    float v = sampleField(uv);
    if (isnan(v)) discard;
    // Band index = number of boundaries <= v. The CPU band mapping uses
    // levels[0..numLevels-2] as boundaries (the last level only feeds
    // colour normalisation), so loop to numLevels-1 and clamp to
    // numBands = numLevels-1.
    int band = 0;
    int nb = int(pc.u_numLevels) - 1;
    for (int i = 0; i < nb; ++i) {
        if (v >= texelFetch(u_levels, ivec2(i, 0), 0).r) ++band;
    }
    band = min(band, int(pc.u_numBands));
    outColor = texelFetch(u_bands, ivec2(band, 0), 0);
}
)";

} // namespace volcano::render::shaders

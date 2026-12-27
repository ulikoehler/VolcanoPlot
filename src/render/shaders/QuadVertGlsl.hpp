// src/render/shaders/QuadVertGlsl.hpp — shared fullscreen-quad vertex shader
//
// Maps the NDC quad onto the grid's data extent through the display
// transform: affine projections position the quad directly; non-affine
// projections (log/symlog/polar) fill the view and let the fragment
// shader inverse-map each pixel. Shared by HeatmapRenderer and
// ContourfEvalRenderer — both push the same 26-float PC block.
#pragma once

namespace volcano::render::shaders {

inline constexpr const char* kQuadVertHead = R"(
#version 460
layout(location = 0) in vec2 a_pos;  // fullscreen quad [-1,1]

layout(push_constant) uniform PC {
    vec4 u_viewMinSpan;  // xy = min, zw = span (display space)
    vec4 u_gridRange;    // xy = xRange, zw = yRange (data coords of grid)
    vec4 u_scaleX;
    vec4 u_scaleY;
    vec4 u_proj;
    vec2 u_valueRange;   // min, max of scalar values
} pc;

layout(location = 0) out vec2 v_uv;   // texture coords [0,1]
layout(location = 1) out vec2 v_ndc;  // raw quad pos (non-affine path)
)";

inline constexpr const char* kQuadVertMain = R"(
void main() {
    v_ndc = a_pos;
    // Non-affine projection: fill the axes rect; the fragment shader
    // inverse-maps each pixel to data space so the image curves.
    if (int(pc.u_proj.x + 0.5) != 0) {
        gl_Position = vec4(a_pos, 0.0, 1.0);
        v_uv = vec2(0.0);
        return;
    }
    // u_gridRange = (xMin, xMax, yMin, yMax)
    // Map NDC quad position to data coords within the grid range.
    vec2 data = vec2(pc.u_gridRange.x, pc.u_gridRange.z) +
                (a_pos * 0.5 + 0.5) * vec2(pc.u_gridRange.y - pc.u_gridRange.x,
                                           pc.u_gridRange.w - pc.u_gridRange.z);
    // Apply scales + projection, then map display coords to NDC.
    vec2 p = projFwd(vec2(scaleFwd(data.x, pc.u_scaleX),
                          scaleFwd(data.y, pc.u_scaleY)),
                     pc.u_proj.xyz);
    vec2 ndc = (p - pc.u_viewMinSpan.xy) / pc.u_viewMinSpan.zw * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    // UV into grid texture: flip Y for Vulkan texture origin.
    // u_proj.w > 0.5 → origin='lower' (row 0 at the bottom).
    v_uv = vec2(a_pos.x * 0.5 + 0.5,
                pc.u_proj.w > 0.5 ? a_pos.y * 0.5 + 0.5
                                  : 0.5 - a_pos.y * 0.5);
}
)";

/// Fullscreen quad vertex data (two triangles, [-1,1] NDC).
inline constexpr float kQuadVerts[] = {
    -1,-1,  1,-1,  -1, 1,
    -1, 1,  1,-1,   1, 1,
};

} // namespace volcano::render::shaders

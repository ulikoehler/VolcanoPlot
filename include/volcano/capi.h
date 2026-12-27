// volcano/capi.h — stable C ABI for VolcanoPlot headless rendering.
//
// This is the FFI surface intended for non-C++ consumers (Rust via
// manual extern declarations or cxx, C, Go, …). It wraps the same C++
// implementation as the pybind11 Python module — no behavior is
// duplicated.
//
// THREADING / LIFETIME
//   - A vp_context owns one headless Vulkan device + renderer. Create
//     one context per thread that renders; do not share a context
//     across threads without external synchronization.
//   - Multiple processes may create contexts concurrently; each
//     allocates its own device and framebuffers (VRAM permitting).
//   - vp_figure objects belong to their context; destroy figures
//     before the context. vp_last_error() is valid until the next
//     fallible call on the same context.
//   - All pointers/strings passed in must remain valid for the call
//     duration only; the library copies what it keeps.
//
// COMPUTE KERNELS
//   The GPU compute-kernel layer (median/mask/reduction/scan/…) is a
//   separate workstream (see GitHub issue #10); it is not exposed here
//   yet. This ABI currently covers headless rendering only.
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VP_API_VERSION_MAJOR 0
#define VP_API_VERSION_MINOR 1

typedef struct vp_context vp_context;
typedef struct vp_figure vp_figure;

typedef enum vp_result {
    VP_OK = 0,
    VP_ERR_INVALID_ARG = -1,   // null pointer, bad size, parse failure
    VP_ERR_BACKEND = -2,       // device/surface creation failed
    VP_ERR_RENDER = -3,        // render/readback failed
    VP_ERR_ENCODE = -4,        // image encode/write failed
    VP_ERR_NOMEM = -5,
} vp_result;

/// ABI version — check before relying on newer entry points.
vp_result vp_api_version(uint32_t* major, uint32_t* minor);

/// Create a headless rendering context at `width`x`height` pixels.
/// Returns VP_ERR_BACKEND when no Vulkan device is available.
vp_result vp_context_create(vp_context** out,
                            uint32_t width, uint32_t height);
void vp_context_destroy(vp_context* ctx);

/// Last error message for the context ("" when none). Points into
/// context-owned storage — do not free; valid until the next call.
const char* vp_last_error(const vp_context* ctx);

/// New figure with one axes covering the full canvas.
/// Returns NULL on failure (see vp_last_error).
vp_figure* vp_figure_create(vp_context* ctx);
void vp_figure_destroy(vp_context* ctx, vp_figure* fig);

/// Add a line plot. `xs`/`ys` are `n` float pairs; `color` is a
/// matplotlib-style string ("#RRGGBB", "C0".."C9", or a CSS color
/// name) or NULL for the axes cycle color.
vp_result vp_plot_line(vp_figure* fig,
                       const float* xs, const float* ys, size_t n,
                       const char* color);

/// Add a scatter plot. `size` is the marker diameter in points
/// (matplotlib `s`-equivalent; <= 0 selects the default).
vp_result vp_plot_scatter(vp_figure* fig,
                          const float* xs, const float* ys, size_t n,
                          const char* color, float size);

/// Axes annotations. NULL clears to empty.
vp_result vp_set_title(vp_figure* fig, const char* text);
vp_result vp_set_xlabel(vp_figure* fig, const char* text);
vp_result vp_set_ylabel(vp_figure* fig, const char* text);
vp_result vp_set_grid(vp_figure* fig, int on);

/// Render the figure and write a PNG to `path`.
vp_result vp_savefig_png(vp_figure* fig, const char* path);

/// Render the figure and return RGBA8 pixels in a malloc'd buffer
/// (`*out` must be released with vp_free_buffer). `*w`/`*h` receive
/// the pixel dimensions.
vp_result vp_render_rgba(vp_figure* fig,
                         uint8_t** out, size_t out_size,
                         uint32_t* w, uint32_t* h);
void vp_free_buffer(uint8_t* buf);

#ifdef __cplusplus
}
#endif

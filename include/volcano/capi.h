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
//   Data-parallel column transforms (median-5 despike, range
//   blank/clamp, non-NaN reductions, mask+compact, inclusive scan,
//   searchsorted/nearest on sorted f64 keys, CRC-64). Two layers:
//     * vp_compute_* span ops take host pointers, run on the GPU when
//       available, and fall back to the CPU per the offload policy
//       (vp_compute_set_backend: 0=auto, 1=gpu-only, 2=cpu-only;
//       default from $VOLCANO_COMPUTE).
//     * vp_cbuf_* + vp_cop_* device ops keep columns resident on the
//       GPU across calls — the fast path for multi-kernel pipelines.
//   Element counts must be < 2^32. NaN is the missing-value marker
//   (see docs/COMPUTE.md for exact semantics).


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
typedef struct vp_cbuf vp_cbuf;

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

/// Add a line plot from f64 pairs. The data model is f32, so x is
/// stored as `float(x - x0)` — pass an epoch/period origin as `x0`
/// (e.g. the first timestamp) to keep sub-second precision over long
/// spans; the axis then shows values relative to x0. `color`/`label`
/// may be NULL; labeled plots appear in the legend once enabled via
/// vp_set_legend.
vp_result vp_plot_line_d(vp_figure* fig,
                         const double* xs, const double* ys, size_t n,
                         const char* color, const char* label,
                         double x0);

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
/// Show/hide the axes legend (entries come from labeled plots).
vp_result vp_set_legend(vp_figure* fig, int on);
/// Legend location ("best", "upper right", "lower left", ...).
/// NULL keeps the current value.
vp_result vp_set_legend_loc(vp_figure* fig, const char* loc);
/// Manual axis limits (data units, float precision). Call after all
/// vp_plot_* calls; disables autoscale on that axis.
vp_result vp_set_xlim(vp_figure* fig, float lo, float hi);
vp_result vp_set_ylim(vp_figure* fig, float lo, float hi);

/// Render the figure and write a PNG to `path`.
vp_result vp_savefig_png(vp_figure* fig, const char* path);

/// Render the figure and return RGBA8 pixels in a malloc'd buffer
/// (`*out` must be released with vp_free_buffer). `*w`/`*h` receive
/// the pixel dimensions.
vp_result vp_render_rgba(vp_figure* fig,
                         uint8_t** out, size_t out_size,
                         uint32_t* w, uint32_t* h);
void vp_free_buffer(uint8_t* buf);

/// GPU compute usable on this context's device? (*out = 0/1)
vp_result vp_compute_available(vp_context* ctx, int* out);
/// Offload policy: backend 0=auto 1=gpu 2=cpu. Returns previous.
vp_result vp_compute_set_backend(vp_context* ctx, int backend, int* prev);
vp_result vp_compute_backend(vp_context* ctx, int* out);

/// Device buffer (opaque). `device_local`=1 keeps it in VRAM
/// (fastest for repeated kernels); 0 stages through host-visible
/// memory (bounded VRAM). Buffers belong to the context.
vp_result vp_cbuf_create(vp_context* ctx, size_t bytes, int device_local,
                         vp_cbuf** out);
vp_result vp_cbuf_write(vp_context* ctx, vp_cbuf* buf, size_t offset,
                        const void* src, size_t bytes);
vp_result vp_cbuf_read(vp_context* ctx, vp_cbuf* buf, size_t offset,
                       void* dst, size_t bytes);
void vp_cbuf_destroy(vp_context* ctx, vp_cbuf* buf);

/// ── Span ops (host arrays; CPU fallback per policy) ──────────────
/// in/out must have n elements. Return VP_ERR_INVALID_ARG on bad args.
vp_result vp_compute_median5(vp_context* ctx,
                             const float* in, float* out, size_t n);
/// mode: 0=blank (out-of-range→NaN), 1=clamp to [lo,hi].
vp_result vp_compute_range(vp_context* ctx,
                           const float* in, float* out, size_t n,
                           float lo, float hi, int mode);
/// Non-NaN count/sum/min/max. min=+inf, max=-inf when count==0.
vp_result vp_compute_reduce_f32(vp_context* ctx, const float* in,
                                size_t n, double* count, double* sum,
                                double* min, double* max);
vp_result vp_compute_reduce_f64(vp_context* ctx, const double* in,
                                size_t n, double* count, double* sum,
                                double* min, double* max);
/// Inclusive prefix scan.
vp_result vp_compute_scan_u32(vp_context* ctx, const uint32_t* in,
                              uint32_t* out, size_t n);
vp_result vp_compute_scan_f64(vp_context* ctx, const double* in,
                              double* out, size_t n);
/// Compact SoA columns: mask nonzero = keep row. cols_in/cols_out are
/// arrays of ncols pointers; each out column must hold ≥ n elements,
/// only the first *kept are written.
vp_result vp_compute_compact_f32(vp_context* ctx, const uint32_t* mask,
                                 size_t n, size_t ncols,
                                 const float* const* cols_in,
                                 float* const* cols_out, size_t* kept);
vp_result vp_compute_compact_f64(vp_context* ctx, const uint32_t* mask,
                                 size_t n, size_t ncols,
                                 const double* const* cols_in,
                                 double* const* cols_out, size_t* kept);
/// xs must be sorted ascending, n elements; qs has m queries.
/// side: 0=left (first idx xs>=q), 1=right (first idx xs>q).
vp_result vp_compute_searchsorted_f64(vp_context* ctx,
                                      const double* xs, size_t n,
                                      const double* qs, size_t m,
                                      int side, int32_t* out_idx);
/// Nearest index to each query; exact ties pick the even index.
/// Empty xs → all out_idx = -1.
vp_result vp_compute_nearest_f64(vp_context* ctx,
                                 const double* xs, size_t n,
                                 const double* qs, size_t m,
                                 int32_t* out_idx);
/// CRC-64/XZ over raw bytes (host-side). Chaining not exposed.
uint64_t vp_crc64(const void* data, size_t bytes);

/// ── Device-buffer ops (vp_cbuf resident) ─────────────────────────
/// Same semantics as the span ops but read/write GPU buffers.
/// Buffers must be created with enough bytes (n*sizeof(T)).
vp_result vp_cop_median5(vp_context* ctx, vp_cbuf* src, vp_cbuf* dst,
                         size_t n);
vp_result vp_cop_range(vp_context* ctx, vp_cbuf* src, vp_cbuf* dst,
                       size_t n, float lo, float hi, int mode);
vp_result vp_cop_reduce_f32(vp_context* ctx, vp_cbuf* src, size_t n,
                            double* count, double* sum,
                            double* min, double* max);
vp_result vp_cop_reduce_f64(vp_context* ctx, vp_cbuf* src, size_t n,
                            double* count, double* sum,
                            double* min, double* max);
vp_result vp_cop_scan_u32(vp_context* ctx, vp_cbuf* src, vp_cbuf* dst,
                          size_t n);
vp_result vp_cop_scan_f64(vp_context* ctx, vp_cbuf* src, vp_cbuf* dst,
                          size_t n);
/// Phase 1 of compaction: writes (n+1) u32 exclusive offsets into
/// offsets_out (a vp_cbuf* you own; allocated on success).
vp_result vp_cop_compact_offsets(vp_context* ctx, vp_cbuf* mask,
                                 size_t n, vp_cbuf** offsets_out);
/// Phase 2: scatter one column into dst (≥ kept*elem bytes written).
vp_result vp_cop_compact_apply_f32(vp_context* ctx, vp_cbuf* src,
                                   vp_cbuf* dst, vp_cbuf* mask,
                                   vp_cbuf* offsets, size_t n);
vp_result vp_cop_compact_apply_f64(vp_context* ctx, vp_cbuf* src,
                                   vp_cbuf* dst, vp_cbuf* mask,
                                   vp_cbuf* offsets, size_t n);
vp_result vp_cop_searchsorted_f64(vp_context* ctx, vp_cbuf* xs,
                                  size_t n, vp_cbuf* qs, size_t m,
                                  int side, vp_cbuf* out_idx);
vp_result vp_cop_nearest_f64(vp_context* ctx, vp_cbuf* xs, size_t n,
                             vp_cbuf* qs, size_t m, vp_cbuf* out_idx);
/// In-place stable LSD radix sort of (f64 key, u32 payload) pairs.
/// keys must hold n doubles, payloads n uint32s; both ≥ n*elem bytes.
vp_result vp_cop_radix_sort_f64(vp_context* ctx, vp_cbuf* keys,
                                vp_cbuf* payloads, size_t n);
/// Keep-last dedup on radix-sorted keys: keep_mask[i]=1 marks the last
/// element of each equal-key run (the row with the max u32 payload).
/// Writes n u32 into keep_mask (≥ n*4 bytes). Pair with
/// vp_cop_compact_offsets/apply to gather surviving columns.
vp_result vp_cop_dedup_keep_last(vp_context* ctx, vp_cbuf* keys,
                                 vp_cbuf* payloads, size_t n,
                                 vp_cbuf* keep_mask);

/// ── Batched LM curve fit ─────────────────────────────────────────
/// Model registry (params padded to 5 slots per curve):
///   0 anchored_stretched_exp        p=[tau,beta]
///   1 anchored_stretched_exp_biexp  p=[tau,beta,amp,tau_fast,tau_gap]
///   2 anchored_stretched_exp_ring   p=[tau,beta,amp,tau_ring]
///   3 exp_offset        p=[offset,amp,tau]
///   4 biexp_offset      p=[offset,a1,t1,a2,t2]
///   5 stretched_offset  p=[offset,amp,tau,beta]
///   6 gaussian_bump     p=[offset,amp,mu,sigma]
///   7 linear            p=[offset,slope]
/// Models 0-2 are endpoint-anchored (y0/yend/T from curve endpoints);
/// 3-7 predict y directly from raw x. See docs/COMPUTE.md.
///
/// Span variant: xs/ys/ws are npts doubles; pt_off is nc+1 u32 prefix
/// offsets; model is nc u32; p0/lo/hi are nc*5 doubles; params_out is
/// nc*5 and cost_out nc. CPU fallback per offload policy (requires
/// fp64 for the GPU path).
vp_result vp_compute_lm_fit(vp_context* ctx,
                            const double* xs, size_t npts,
                            const double* ys, const double* ws,
                            const uint32_t* pt_off, size_t nc,
                            const uint32_t* model,
                            const double* p0, const double* lo,
                            const double* hi, uint32_t max_iter,
                            double* params_out, double* cost_out);
/// Device-buffer variant: all arrays are vp_cbufs (sizes as above;
/// params_out ≥ nc*40 bytes, cost_out ≥ nc*8). GPU-only.
vp_result vp_cop_lm_fit(vp_context* ctx,
                        vp_cbuf* xs, size_t npts, vp_cbuf* ys,
                        vp_cbuf* ws, vp_cbuf* pt_off, vp_cbuf* model,
                        vp_cbuf* p0, vp_cbuf* lo, vp_cbuf* hi,
                        size_t nc, uint32_t max_iter,
                        vp_cbuf* params_out, vp_cbuf* cost_out);

/// ── Bucketed statistics ──────────────────────────────────────────
/// Per-bucket (count,sum,min,max) of (x,v) pairs. edges has m+1
/// ascending doubles; bucket i covers [edges[i], edges[i+1]). NaN
/// x/v and out-of-range x are skipped. stats_out gets m*4 doubles in
/// AoS order {count,sum,min,max}; empty buckets report
/// count=0, min=+inf, max=-inf. Requires fp64 atomics on GPU.
vp_result vp_compute_bucket_stats_f64(vp_context* ctx,
                                      const double* xs, size_t n,
                                      const double* vals,
                                      const double* edges, size_t m,
                                      double* stats_out);
/// Device-buffer variant; stats_out is a vp_cbuf of ≥ m*32 bytes.
vp_result vp_cop_bucket_stats_f64(vp_context* ctx, vp_cbuf* xs,
                                  size_t n, vp_cbuf* vals,
                                  vp_cbuf* edges, size_t m,
                                  vp_cbuf* stats_out);

#ifdef __cplusplus
}
#endif

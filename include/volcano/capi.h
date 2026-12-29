// volcano/capi.h — stable C ABI for VolcanoPlot headless rendering and export.
//
// This is the FFI surface intended for non-C++ consumers (Rust via the
// rust/volcanoplot crate or manual extern declarations, C, Go, …). It wraps
// the same C++ implementation as the pybind11 Python module — no behavior is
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
#define VP_API_VERSION_MINOR 4

typedef struct vp_context vp_context;
typedef struct vp_figure vp_figure;
typedef struct vp_axes vp_axes;
typedef struct vp_cbuf vp_cbuf;
typedef struct vp_artist vp_artist;

typedef enum vp_result {
    VP_OK = 0,
    VP_ERR_INVALID_ARG = -1,   // null pointer, bad size, parse failure
    VP_ERR_BACKEND = -2,       // device/surface creation failed
    VP_ERR_RENDER = -3,        // render/readback failed
    VP_ERR_ENCODE = -4,        // image encode/write failed
    VP_ERR_NOMEM = -5,
} vp_result;

typedef struct vp_error_info {
    /// Must be sizeof(vp_error_info).
    size_t struct_size;
    vp_result code;
    const char* message;
    const char* artist_kind;
    size_t artist_index;
} vp_error_info;

typedef void (*vp_tick_formatter_fn)(double value, void* user_data,
                                     char* buf, size_t buf_len);

typedef struct vp_tick_params {
    /// Must be sizeof(vp_tick_params).
    size_t struct_size;
    /// 1=x, 2=y, 3=both.
    int32_t axis_mask;
    const char* direction; // "in", "out", "inout"; NULL keeps current
    float major_size;
    float major_width;
    float major_pad;
    float minor_size;
    float minor_width;
    float minor_pad;
    float label_size;
    float label_color[4];
    float tick_color[4];
    int32_t has_label_color;
    int32_t has_tick_color;
} vp_tick_params;

/* ── Style and artist ABI (issues 39–63) ─────────────────────────── */
typedef struct vp_line_style {
    size_t struct_size;
    const char* color;
    const char* label;
    float linewidth;
    float alpha;
    const char* linestyle; /* "-", "--", "-.", ":" */
    const char* marker;
    /* v2 fields — present when struct_size == sizeof(vp_line_style);
       callers built against v1 pass the smaller size and get defaults. */
    float markersize;   /* mpl markersize (points); <=0 keeps default */
    int32_t clip_on;    /* mpl clip_on; <0 keeps default (on) */
} vp_line_style;

typedef struct vp_scatter_style {
    size_t struct_size;
    const char* color;
    const char* facecolor;
    const char* edgecolor;
    const char* label;
    float size;
    float edgewidth;
    float alpha;
    const char* marker;
    /* v2: per-point explicit colors (mpl c=<list of colors>) — array of
       n NUL-terminated color strings, parsed like `color`. NULL keeps
       the uniform series color. */
    const char* const* point_colors;
    int32_t clip_on;    /* mpl clip_on; <0 keeps default (on) */
} vp_scatter_style;

typedef struct vp_legend_options {
    size_t struct_size;
    int32_t visible;
    const char* location;
    const char* title;
    int32_t ncols;
    float framealpha;
    float fontsize;
    const char* facecolor;
    const char* edgecolor;
    int32_t frameon;
    int32_t reverse;
    /* v2 fields — present when struct_size == sizeof(vp_legend_options). */
    float anchor_x;     /* bbox_to_anchor x; <0 keeps unset */
    float anchor_y;     /* bbox_to_anchor y; <0 keeps unset */
    float anchor_w;     /* 4-tuple width; <0 → full anchor extent */
    float anchor_h;     /* 4-tuple height; <0 → full anchor extent */
    float borderaxespad;/* mpl borderaxespad (font-size units); <0 keeps */
} vp_legend_options;

typedef struct vp_text_style {
    size_t struct_size;
    float fontsize;
    const char* color;
    float rotation;
    const char* ha;
    const char* va;
    int32_t clip_on;
    /* v2 fields — present when struct_size == sizeof(vp_text_style). */
    const char* fontfamily;      /* mpl fontfamily; NULL keeps default */
    int32_t has_bbox;            /* mpl bbox=dict(...) present */
    const char* bbox_facecolor;  /* NULL/empty → mpl 'facecolor' default */
    const char* bbox_edgecolor;  /* "none"/NULL → no edge */
    float bbox_linewidth;        /* mpl bbox lw (px); <=0 default */
    float bbox_padding;          /* mpl bbox pad; <0 → mpl default */
    const char* bbox_boxstyle;   /* mpl boxstyle name ("round", ...); NULL → square */
} vp_text_style;

typedef struct vp_patch_style {
    size_t struct_size;
    const char* facecolor;
    const char* edgecolor;
    float linewidth;
    float alpha;
    const char* hatch;
} vp_patch_style;

typedef struct vp_errorbar_style {
    size_t struct_size;
    const char* color;
    const char* ecolor;
    const char* label;
    float linewidth;
    float capsize;
    float marker_size;
    int32_t draw_line;
    int32_t draw_marker;
} vp_errorbar_style;

typedef struct vp_bar_style {
    size_t struct_size;
    const char* color;
    const char* edgecolor;
    const char* label;
    float width;
    float linewidth;
    float alpha;
    int32_t horizontal;
} vp_bar_style;

typedef struct vp_hist_style {
    size_t struct_size;
    const char* color;
    const char* edgecolor;
    const char* label;
    int32_t bins;
    const char* density;
    const char* histtype;
    int32_t cumulative;
    int32_t horizontal;
} vp_hist_style;

typedef struct vp_stem_style {
    size_t struct_size;
    const char* linecolor;
    const char* markercolor;
    const char* baselinecolor;
    const char* label;
    float linewidth;
    float marker_size;
    float baseline;
    int32_t draw_markers;
    int32_t draw_baseline;
} vp_stem_style;

typedef struct vp_table_style {
    size_t struct_size;
    const char* loc;
    const char* textcolor;
    const char* edgecolor;
    float fontsize_scale;
    float scale_x;
    float scale_y;
} vp_table_style;

typedef struct vp_colorbar_style {
    size_t struct_size;
    const char* colormap;
    const char* orientation;
    const char* label;
    float fraction;
    float pad;
    float shrink;
    const char* extend;
} vp_colorbar_style;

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
vp_result vp_last_error_ex(const vp_context* ctx, vp_error_info* out);

/* ── Per-axes foundation ─────────────────────────────────────────── */
vp_axes* vp_figure_default_axes(vp_figure* fig);
vp_axes* vp_axes_create(vp_figure* fig);
void vp_axes_destroy(vp_figure* fig, vp_axes* ax);
vp_result vp_axes_share_x(vp_axes* a, vp_axes* b);
vp_result vp_axes_share_y(vp_axes* a, vp_axes* b);
vp_result vp_axes_share_z(vp_axes* a, vp_axes* b);
vp_axes* vp_axes_create_fraction(vp_figure* fig, float left, float bottom,
                                  float width, float height);
vp_axes* vp_axes_create_subplot(vp_figure* fig, uint32_t row, uint32_t col,
                                uint32_t rows, uint32_t cols);
vp_result vp_subplots_create(vp_figure* fig, uint32_t rows, uint32_t cols,
                             int sharex, int sharey,
                             vp_axes*** out_axes, size_t* count);
void vp_axes_array_destroy(vp_axes** axes);

vp_axes* vp_twinx(vp_figure* fig, vp_axes* parent);
vp_axes* vp_twiny(vp_figure* fig, vp_axes* parent);
vp_result vp_axes_secondary_x_linear(vp_axes* ax, float scale, float offset);
vp_result vp_axes_secondary_y_linear(vp_axes* ax, float scale, float offset);
vp_axes* vp_inset_axes(vp_figure* fig, vp_axes* parent,
                       float x, float y, float w, float h);
vp_result vp_indicate_inset_zoom(vp_axes* parent, vp_axes* inset);
vp_result vp_indicate_inset(vp_axes* parent, float x0, float y0,
                            float x1, float y1, vp_axes* inset_or_null);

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

/// Format date x tick labels by rotating and aligning them. This mirrors
/// matplotlib Figure.autofmt_xdate and may adjust subplot bottom margins.
vp_result vp_autofmt_xdate(vp_figure* fig, float bottom, float rotation,
                           const char* halign);

/// Read the currently located major tick positions in data coordinates.
/// Pass capacity=0 to query the required count in `*count_out`.
vp_result vp_get_xticks(vp_figure* fig, double* out, size_t capacity,
                        size_t* count_out);
vp_result vp_get_yticks(vp_figure* fig, double* out, size_t capacity,
                        size_t* count_out);

/// Set fixed major tick positions. `positions` may be NULL with `count=0`
/// to restore automatic locating.
vp_result vp_set_xticks(vp_figure* fig, const double* positions, size_t count);
vp_result vp_set_yticks(vp_figure* fig, const double* positions, size_t count);

/* Per-axis plot/annotation variants. Existing vp_* calls delegate to
   vp_figure_default_axes(fig). */
vp_result vp_axes_plot_line(vp_axes* ax,
                            const float* xs, const float* ys, size_t n,
                            const char* color);
vp_result vp_axes_plot_line_d(vp_axes* ax,
                              const double* xs, const double* ys, size_t n,
                              const char* color, const char* label,
                              double x0);
vp_result vp_axes_plot_scatter(vp_axes* ax,
                               const float* xs, const float* ys, size_t n,
                               const char* color, float size);
vp_result vp_axes_set_title(vp_axes* ax, const char* text);
vp_result vp_axes_set_xlabel(vp_axes* ax, const char* text);
vp_result vp_axes_set_ylabel(vp_axes* ax, const char* text);
vp_result vp_axes_set_grid(vp_axes* ax, int axis_mask,
                           const char* which, int on);
vp_result vp_axes_set_grid_style(vp_axes* ax, const char* which,
                                 const char* color, float width,
                                 const char* linestyle);
vp_result vp_axes_set_legend(vp_axes* ax, int on);
vp_result vp_axes_set_legend_loc(vp_axes* ax, const char* loc);

/* f64 limits, bounds and scales */
vp_result vp_axes_set_xlim(vp_axes* ax, float lo, float hi);
vp_result vp_axes_set_ylim(vp_axes* ax, float lo, float hi);
vp_result vp_axes_set_xlim_d(vp_axes* ax, double lo, double hi);
vp_result vp_axes_set_ylim_d(vp_axes* ax, double lo, double hi);
vp_result vp_axes_set_xbound(vp_axes* ax, int has_lo, double lo,
                             int has_hi, double hi);
vp_result vp_axes_set_ybound(vp_axes* ax, int has_lo, double lo,
                             int has_hi, double hi);
vp_result vp_axes_set_xscale(vp_axes* ax, const char* scale);
vp_result vp_axes_set_yscale(vp_axes* ax, const char* scale);
vp_result vp_axes_set_zscale(vp_axes* ax, const char* scale);
vp_result vp_axes_set_logx(vp_axes* ax, int on);
vp_result vp_axes_set_logy(vp_axes* ax, int on);
vp_result vp_axes_invert_x(vp_axes* ax);
vp_result vp_axes_invert_y(vp_axes* ax);
vp_result vp_axes_set_margins(vp_axes* ax, float x, float y);
vp_result vp_axes_set_zlim(vp_axes* ax, double lo, double hi);
vp_result vp_axes_set_zmargin(vp_axes* ax, float margin);
vp_result vp_axes_set_pane_color(vp_axes* ax, int axis,
                                  const char* color);
vp_result vp_axes_mouse_init(vp_axes* ax, int rotate);

/* Datetime axes and date formatters */
vp_result vp_axes_date(vp_axes* ax, int axis);
vp_result vp_axes_set_datetime_converter(vp_axes* ax, int axis,
                                         double epoch_offset_days);
vp_result vp_axes_set_date_epoch(vp_axes* ax, int axis,
                                 const char* iso8601);
vp_result vp_axes_set_date_formatter(vp_axes* ax, int axis,
                                     const char* fmt);
vp_result vp_axes_set_auto_date_formatter(vp_axes* ax, int axis);
vp_result vp_axes_set_concise_date_formatter(vp_axes* ax, int axis);

/* Tick formatters, labels and locators */
vp_result vp_axes_set_tick_formatter(vp_axes* ax, int axis, int which,
                                     vp_tick_formatter_fn fn,
                                     void* user_data);
vp_result vp_axes_clear_tick_formatter(vp_axes* ax, int axis, int which);
vp_result vp_axes_set_tick_label_rotation(vp_axes* ax, int axis,
                                          float degrees,
                                          const char* halign);
vp_result vp_axes_set_tick_label_format(vp_axes* ax, int axis,
                                        const char* fmt);
vp_result vp_axes_set_eng_formatter(vp_axes* ax, int axis,
                                    const char* unit_suffix, int precision);
vp_result vp_axes_set_ticks(vp_axes* ax, int axis,
                            const double* positions, size_t n,
                            const char** labels, int nbins);
vp_result vp_axes_get_ticks(vp_axes* ax, int axis,
                            double* out, size_t capacity,
                            size_t* count);
vp_result vp_axes_locator_params(vp_axes* ax, int axis, int nbins);
vp_result vp_axes_tick_params(vp_axes* ax, const vp_tick_params* params);
vp_result vp_axes_minorticks(vp_axes* ax, int axis, int on);
vp_result vp_figure_autofmt_xdate(vp_figure* fig, float rotation,
                                  const char* halign);

/* Tick/furniture/spine and frame placement */
vp_result vp_axes_set_xlabel_position(vp_axes* ax, const char* pos);
vp_result vp_axes_set_ylabel_position(vp_axes* ax, const char* pos);
vp_result vp_axes_set_ticks_position(vp_axes* ax, int axis,
                                     const char* pos);
vp_result vp_axes_set_spine_visible(vp_axes* ax, const char* side, int on);
vp_result vp_axes_set_axis_on(vp_axes* ax, int on);
vp_result vp_axes_set_frame_on(vp_axes* ax, int on);
vp_result vp_axes_set_aspect(vp_axes* ax, const char* mode);
vp_result vp_axes_set_box_aspect(vp_axes* ax, float ratio);
vp_result vp_axes_set_adjustable(vp_axes* ax, const char* adj);

/* ── Styled plots and artists (issues 39–58) ─────────────────────── */
vp_result vp_axes_plot_line_styled(vp_axes* ax,
                                   const float* xs, const float* ys, size_t n,
                                   const vp_line_style* style);
vp_result vp_axes_plot_scatter_styled(vp_axes* ax,
                                      const float* xs, const float* ys, size_t n,
                                      const vp_scatter_style* style);
vp_artist* vp_axes_plot_line_handle(vp_axes* ax,
                                    const float* xs, const float* ys, size_t n,
                                    const vp_line_style* style);
vp_artist* vp_axes_plot_scatter_handle(vp_axes* ax,
                                       const float* xs, const float* ys, size_t n,
                                       const vp_scatter_style* style);

vp_result vp_axes_fill_between(vp_axes* ax,
                               const float* x, const float* y1,
                               const float* y2, size_t n,
                               const char* color, const char* label);
vp_result vp_axes_fill_betweenx(vp_axes* ax,
                                const float* y, const float* x1,
                                const float* x2, size_t n,
                                const char* color, const char* label);
vp_result vp_axes_step(vp_axes* ax,
                       const float* xs, const float* ys, size_t n,
                       const char* where, const char* color,
                       float linewidth, const char* label);
vp_result vp_axes_stairs(vp_axes* ax,
                         const float* values, size_t nv,
                         const float* edges, size_t ne,
                         const char* color, float linewidth,
                         int fill, const char* fillcolor,
                         const char* label);

vp_result vp_axes_axhline(vp_axes* ax, float y, const char* color,
                          float linewidth, const char* label);
vp_result vp_axes_axvline(vp_axes* ax, float x, const char* color,
                          float linewidth, const char* label);
vp_result vp_axes_axhspan(vp_axes* ax, float y1, float y2,
                          const char* color, const char* label);
vp_result vp_axes_axvspan(vp_axes* ax, float x1, float x2,
                          const char* color, const char* label);

vp_result vp_axes_eventplot(vp_axes* ax,
                            const float* const* rows,
                            const size_t* row_lengths,
                            size_t nrows, const char* orientation,
                            const char* color, float linewidth,
                            const char* label);
vp_result vp_axes_text(vp_axes* ax, float x, float y,
                       const char* text, const char* coord,
                       const vp_text_style* style);
vp_result vp_axes_annotate(vp_axes* ax,
                           float xy_x, float xy_y,
                           float text_x, float text_y,
                           const char* text, const char* coord,
                           const vp_text_style* style);

vp_result vp_axes_add_polygon(vp_axes* ax,
                              const float* xs, const float* ys, size_t n,
                              const vp_patch_style* style);
vp_result vp_axes_add_rectangle(vp_axes* ax,
                                float x, float y, float w, float h,
                                const vp_patch_style* style);

vp_result vp_axes_set_legend_options(vp_axes* ax,
                                     const vp_legend_options* options);
vp_result vp_axes_legend_handles(vp_axes* ax,
                                 vp_artist* const* handles,
                                 const char* const* labels,
                                 size_t count,
                                 const vp_legend_options* options);

vp_result vp_axes_errorbar(vp_axes* ax,
                           const float* xs, const float* ys, size_t n,
                           const float* xerr, const float* yerr,
                           const vp_errorbar_style* style);
vp_result vp_axes_bar(vp_axes* ax,
                      const float* positions, const float* heights,
                      size_t n, const vp_bar_style* style);
vp_result vp_axes_barh(vp_axes* ax,
                       const float* positions, const float* widths,
                       size_t n, const vp_bar_style* style);
vp_result vp_axes_hist(vp_axes* ax,
                       const float* samples, size_t n,
                       const vp_hist_style* style);
vp_result vp_axes_stem(vp_axes* ax,
                       const float* xs, const float* ys, size_t n,
                       const vp_stem_style* style);
vp_result vp_axes_table(vp_axes* ax,
                        const char* const* cells, size_t rows, size_t cols,
                        const vp_table_style* style);

vp_result vp_axes_colorbar(vp_axes* ax,
                           const vp_colorbar_style* style);

/* ── Colormap registry and face/edge colors ─────────────────────── */
vp_result vp_colormap_register(const char* name,
                               const float* rgba, size_t stops,
                               int32_t discrete,
                               int32_t override_builtin);
vp_result vp_colormap_names(char** out, size_t capacity, size_t* count);
void vp_colormap_names_free(char** names, size_t count);
vp_result vp_colormap_sample(const char* name, float t,
                             float rgba_out[4]);

vp_result vp_axes_set_facecolor(vp_axes* ax, const char* color);
vp_result vp_axes_set_edgecolor(vp_axes* ax, const char* color);
vp_result vp_figure_set_facecolor(vp_figure* fig, const char* color);
vp_result vp_figure_set_edgecolor(vp_figure* fig, const char* color);

/* ── Figure/layout/style/category/projection ABI ───────────────── */
vp_result vp_figure_set_size(vp_figure* fig, float width_inches,
                             float height_inches, float dpi);
vp_result vp_figure_set_dpi(vp_figure* fig, float dpi);
vp_result vp_figure_subplots_adjust(vp_figure* fig,
                                    float left, float right,
                                    float bottom, float top,
                                    float wspace, float hspace);
vp_result vp_figure_set_tight_layout(vp_figure* fig, int on);
vp_result vp_figure_set_constrained_layout(vp_figure* fig, int on);
vp_result vp_figure_suptitle(vp_figure* fig, const char* text,
                             float fontsize, const char* color);
vp_result vp_figure_supxlabel(vp_figure* fig, const char* text);
vp_result vp_figure_supylabel(vp_figure* fig, const char* text);
vp_result vp_axes_set_projection(vp_axes* ax, const char* projection);
vp_result vp_axes_set_polar(vp_axes* ax);
vp_result vp_axes_set_geographic(vp_axes* ax);
vp_result vp_axes_set_rgrids(vp_axes* ax, const float* radii, size_t n);
vp_result vp_axes_set_thetagrids(vp_axes* ax, const float* degrees, size_t n);
vp_result vp_axes_set_categories(vp_axes* ax, int axis,
                                 const char* const* labels, size_t n);

vp_result vp_style_use(vp_axes* ax, const char* preset);
vp_result vp_axes_set_prop_cycle(vp_axes* ax,
                                 const char* const* colors, size_t n);
vp_result vp_axes_reset_prop_cycle(vp_axes* ax);
void vp_artist_destroy(vp_artist* artist);

/// Validate ABI struct_size. Returns VP_OK if size matches this ABI.
vp_result vp_struct_validate(size_t supplied_size, size_t type_id);

/// Render the figure and write a PNG to `path`.
vp_result vp_savefig_png(vp_figure* fig, const char* path);

/// Render the figure and return RGBA8 pixels in a malloc'd buffer
/// (`*out` must be released with vp_free_buffer). `*w`/`*h` receive
/// the pixel dimensions.
vp_result vp_render_rgba(vp_figure* fig,
                         uint8_t** out, size_t out_size,
                         uint32_t* w, uint32_t* h);
void vp_free_buffer(uint8_t* buf);

// ── Image export ───────────────────────────────────────────────────
//
// The save options/variant structs are versioned by `struct_size`. For the
// current ABI pass `sizeof(vp_save_options)` / `sizeof(vp_save_variant)` after
// zero-initializing the struct. Numeric "optional" fields use the documented
// sentinel values below; do not rely on uninitialized padding.

typedef struct vp_string_pair {
    /// UTF-8 metadata key. Must be non-NULL and non-empty.
    const char* key;
    /// UTF-8 metadata value. Must be non-NULL; may be empty.
    const char* value;
} vp_string_pair;

typedef enum vp_image_format {
    VP_IMAGE_FORMAT_AUTO = 0,  ///< infer from path or SaveOptions.format
    VP_IMAGE_FORMAT_PNG = 1,
    VP_IMAGE_FORMAT_WEBP = 2,
    VP_IMAGE_FORMAT_BMP = 3,
    VP_IMAGE_FORMAT_RAW = 4,
    VP_IMAGE_FORMAT_JPEG = 5,
    VP_IMAGE_FORMAT_TIFF = 6,
    VP_IMAGE_FORMAT_PDF = 7,
    VP_IMAGE_FORMAT_SVG = 8,
    VP_IMAGE_FORMAT_EPS = 9,
    VP_IMAGE_FORMAT_PGF = 10,
} vp_image_format;

typedef enum vp_resize_filter {
    VP_RESIZE_FILTER_BILINEAR = 0,  ///< default
    VP_RESIZE_FILTER_NEAREST = 1,
    VP_RESIZE_FILTER_BOX = 2,
    VP_RESIZE_FILTER_HAMMING = 3,
    VP_RESIZE_FILTER_BICUBIC = 4,
    VP_RESIZE_FILTER_LANCZOS = 5,
} vp_resize_filter;

typedef enum vp_variant_backend {
    VP_VARIANT_BACKEND_AUTO = 0,  ///< GPU when available/beneficial, else CPU
    VP_VARIANT_BACKEND_CPU = 1,
    VP_VARIANT_BACKEND_GPU = 2,
} vp_variant_backend;

typedef struct vp_save_options {
    /// Must be `sizeof(vp_save_options)` for this ABI version.
    size_t struct_size;
    /// Output DPI. `<= 0` keeps the figure DPI (the usual default).
    float dpi;
    /// Nonzero requests a transparent background.
    int32_t transparent;
    /// Nonzero requests bbox_inches="tight" cropping.
    int32_t tight;
    /// Padding around a tight bbox in inches. Negative selects the default.
    float pad_inches;
    /// Lossy quality 0..100; use -1 to inherit the library default.
    int32_t quality;
    /// PNG zlib level -1..9; -1 selects the library default.
    int32_t compression_level;
    /// Explicit output format; VP_IMAGE_FORMAT_AUTO infers from the path.
    int32_t format;
    /// Shared metadata key/value pairs (may be NULL when count is zero).
    const vp_string_pair* metadata;
    /// Number of entries in `metadata`.
    size_t metadata_count;
    /// Nonzero enables `facecolor`.
    int32_t has_facecolor;
    /// RGBA facecolor components in [0, 1].
    float facecolor[4];
    /// Nonzero enables `edgecolor` (stored for API parity).
    int32_t has_edgecolor;
    /// RGBA edgecolor components in [0, 1].
    float edgecolor[4];
} vp_save_options;

typedef struct vp_save_variant {
    /// Must be `sizeof(vp_save_variant)` for this ABI version.
    size_t struct_size;
    /// Output path. Required for vp_savefig_variants; optional label for
    /// vp_savefig_variants_memory.
    const char* path;
    /// Explicit format; AUTO infers from path/base options.
    int32_t format;
    /// Relative scale to the prepared master image. `<= 0` means 1.0.
    float scale;
    /// Explicit output width; zero means derive from `height`/scale.
    uint32_t width;
    /// Explicit output height; zero means derive from `width`/scale.
    uint32_t height;
    /// Resize filter used when output size differs from the master.
    int32_t filter;
    /// Per-variant quality 0..100; use -1 to inherit SaveOptions/base.
    int32_t quality;
    /// Per-variant compression level -1..9; -1 inherits SaveOptions/base.
    int32_t compression_level;
    /// CPU/GPU encoder and resize backend selection.
    int32_t backend;
    /// Per-variant metadata; empty inherits SaveOptions metadata.
    const vp_string_pair* metadata;
    /// Number of entries in `metadata`.
    size_t metadata_count;
} vp_save_variant;

typedef struct vp_variant_result {
    /// Nonzero when this variant was encoded/written successfully.
    int32_t success;
    /// Output width in pixels.
    uint32_t width;
    /// Output height in pixels.
    uint32_t height;
    /// Encoded byte count (also the length of `data` for memory variants).
    size_t bytes;
    /// Nonzero when the GPU variant path was used.
    int32_t used_gpu;
    /// Output path as UTF-8. Library-allocated; do not free directly.
    char* path;
    /// Per-variant error message, or NULL on success. Library-allocated.
    char* error;
    /// Encoded bytes for vp_savefig_variants_memory; NULL for file variants.
    /// Library-allocated; released by vp_variant_results_destroy.
    uint8_t* data;
} vp_variant_result;

/// Render the figure and write one image to `path`.
///
/// This is the generic counterpart of vp_savefig_png: the format is inferred
/// from the path extension unless `options->format` overrides it. Vector
/// formats use the native vector pipeline; raster formats use the normal
/// savefig/dpi/tight/transparent pipeline. `options` may be NULL.
vp_result vp_savefig(vp_figure* fig, const char* path,
                     const vp_save_options* options);

/// Render once and export every variant to its file path.
///
/// This is the raster variant pipeline shared with the Python API.
/// PDF/SVG/EPS selectors produce raster-backed documents; PGF has no variant
/// encoder. Use vp_savefig for the native vector pipeline.
///
/// `variants` must contain `nvariants > 0` entries and `results_out` /
/// `results_count_out` must be non-NULL. On success the function returns
/// VP_OK and allocates a `nvariants`-element result array even when individual
/// variants fail; inspect each `vp_variant_result::success`. Release the array
/// with vp_variant_results_destroy.
vp_result vp_savefig_variants(vp_figure* fig,
                              const vp_save_options* options,
                              const vp_save_variant* variants,
                              size_t nvariants,
                              vp_variant_result** results_out,
                              size_t* results_count_out);

/// Same raster single-render variant pipeline as vp_savefig_variants, but encoded
/// bytes are returned in `vp_variant_result::data` and nothing is written to
/// disk. Variant paths act only as result labels and may be NULL/empty.
vp_result vp_savefig_variants_memory(vp_figure* fig,
                                     const vp_save_options* options,
                                     const vp_save_variant* variants,
                                     size_t nvariants,
                                     vp_variant_result** results_out,
                                     size_t* results_count_out);

/// Free a result array returned by vp_savefig_variants[_memory]. Frees every
/// result's path/error/data allocation and the array itself. NULL is allowed.
void vp_variant_results_destroy(vp_variant_result* results, size_t count);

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

//! Raw FFI declarations for `libvolcanocapi`.
//!
//! This module intentionally mirrors [`include/volcano/capi.h`][header] one
//! to one. Most users should use the safe wrappers at the crate root instead.
//! The raw module is public so downstream projects can still implement small
//! specialized abstractions without waiting for this crate to expose a new
//! helper.
//!
//! # ABI notes
//!
//! - `vp_context`, `vp_figure`, and `vp_cbuf` are opaque handle types owned by
//!   the C++ library.
//! - `vp_result` is represented as `c_int`, matching the platform ABI used by
//!   the C implementation.
//! - All input pointers are borrowed only for the duration of the call; the
//!   library copies data it retains.
//! - `vp_render_rgba` returns memory allocated by the C library. It must be
//!   released with [`vp_free_buffer`].
//! - `vp_savefig_variants` and `vp_savefig_variants_memory` return result
//!   arrays allocated by the C library. Release them with
//!   [`vp_variant_results_destroy`].
//! - Contexts are thread-confined by the C++ API contract. Creating one
//!   context per rendering thread is the supported concurrency model.
//!
//! [header]: ../../include/volcano/capi.h

#![allow(missing_docs)]

use std::os::raw::{c_char, c_int, c_uchar, c_void};

/// Successful C ABI return code.
pub const VP_OK: c_int = 0;
/// Invalid argument, null pointer, bad size, or parse failure.
pub const VP_ERR_INVALID_ARG: c_int = -1;
/// Device, backend, or surface creation/operation failure.
pub const VP_ERR_BACKEND: c_int = -2;
/// Render or framebuffer readback failure.
pub const VP_ERR_RENDER: c_int = -3;
/// Image encoding or file-write failure.
pub const VP_ERR_ENCODE: c_int = -4;
/// Allocation failure.
pub const VP_ERR_NOMEM: c_int = -5;

/// Compile-time major version of the C ABI.
pub const VP_API_VERSION_MAJOR: u32 = 0;
/// Compile-time minor version of the C ABI.
pub const VP_API_VERSION_MINOR: u32 = 4;

/// Opaque rendering context handle.
///
/// The concrete type is defined in `src/capi/Capi.cpp`. It owns a headless
/// Vulkan backend, a renderer, and the context-local error string.
#[repr(C)]
pub struct vp_context {
    _private: [u8; 0],
}

/// Opaque figure handle.
///
/// A figure belongs to the context it was created from and must be destroyed
/// before that context.
#[repr(C)]
pub struct vp_figure {
    _private: [u8; 0],
}

/// Opaque device-buffer handle.
///
/// Device buffers belong to a context and must be destroyed before it.
#[repr(C)]
pub struct vp_cbuf {
    _private: [u8; 0],
}

/// Opaque one-subplot handle belonging to a figure.
#[repr(C)]
pub struct vp_axes {
    _private: [u8; 0],
}

/// Callback used by custom tick formatters.
#[allow(non_camel_case_types)]
pub type vp_tick_formatter_fn =
    unsafe extern "C" fn(f64, *mut c_void, *mut c_char, usize);
/// Upper-camel-case alias for idiomatic Rust use.
pub type VpTickFormatterFn = vp_tick_formatter_fn;

/// Versioned tick and label parameters.
#[repr(C)]
pub struct vp_tick_params {
    pub struct_size: usize,
    pub axis_mask: i32,
    pub direction: *const c_char,
    pub major_size: f32,
    pub major_width: f32,
    pub major_pad: f32,
    pub minor_size: f32,
    pub minor_width: f32,
    pub minor_pad: f32,
    pub label_size: f32,
    pub label_color: [f32; 4],
    pub tick_color: [f32; 4],
    pub has_label_color: i32,
    pub has_tick_color: i32,
}

/// UTF-8 metadata key/value pair used by the image-export structs.
#[repr(C)]
pub struct vp_string_pair {
    /// NUL-terminated metadata key. Must be non-null and non-empty.
    pub key: *const c_char,
    /// NUL-terminated metadata value. Must be non-null; may be empty.
    pub value: *const c_char,
}

/// Infer the output format from the path or base save options.
pub const VP_IMAGE_FORMAT_AUTO: i32 = 0;
/// PNG image format.
pub const VP_IMAGE_FORMAT_PNG: i32 = 1;
/// WebP image format.
pub const VP_IMAGE_FORMAT_WEBP: i32 = 2;
/// BMP image format.
pub const VP_IMAGE_FORMAT_BMP: i32 = 3;
/// Raw RGBA byte format.
pub const VP_IMAGE_FORMAT_RAW: i32 = 4;
/// JPEG image format.
pub const VP_IMAGE_FORMAT_JPEG: i32 = 5;
/// TIFF image format.
pub const VP_IMAGE_FORMAT_TIFF: i32 = 6;
/// PDF document format.
pub const VP_IMAGE_FORMAT_PDF: i32 = 7;
/// SVG document format.
pub const VP_IMAGE_FORMAT_SVG: i32 = 8;
/// Encapsulated PostScript format.
pub const VP_IMAGE_FORMAT_EPS: i32 = 9;
/// PGF output format.
pub const VP_IMAGE_FORMAT_PGF: i32 = 10;

/// Pillow-compatible bilinear resize filter; this is the default.
pub const VP_RESIZE_FILTER_BILINEAR: i32 = 0;
/// Nearest-neighbor resize filter.
pub const VP_RESIZE_FILTER_NEAREST: i32 = 1;
/// Pillow-compatible box resize filter.
pub const VP_RESIZE_FILTER_BOX: i32 = 2;
/// Pillow-compatible Hamming resize filter.
pub const VP_RESIZE_FILTER_HAMMING: i32 = 3;
/// Pillow-compatible bicubic resize filter.
pub const VP_RESIZE_FILTER_BICUBIC: i32 = 4;
/// Pillow-compatible Lanczos resize filter.
pub const VP_RESIZE_FILTER_LANCZOS: i32 = 5;

/// Prefer the GPU path when available and beneficial.
pub const VP_VARIANT_BACKEND_AUTO: i32 = 0;
/// Force CPU resize/encoding.
pub const VP_VARIANT_BACKEND_CPU: i32 = 1;
/// Prefer GPU resize/encoding; native implementation may fall back to CPU.
pub const VP_VARIANT_BACKEND_GPU: i32 = 2;

/// Shared savefig options.
#[repr(C)]
pub struct vp_save_options {
    /// Must be `size_of::<vp_save_options>()` for this ABI version.
    pub struct_size: usize,
    /// Output DPI; `<= 0` keeps the figure DPI.
    pub dpi: f32,
    /// Nonzero requests a transparent background.
    pub transparent: i32,
    /// Nonzero requests tight-bounds cropping.
    pub tight: i32,
    /// Tight-crop padding in inches; negative selects the default.
    pub pad_inches: f32,
    /// Lossy quality 0..=100; -1 inherits the library default.
    pub quality: i32,
    /// PNG zlib level -1..=9; -1 selects the library default.
    pub compression_level: i32,
    /// Explicit format; `VP_IMAGE_FORMAT_AUTO` infers from the path.
    pub format: i32,
    /// Shared metadata pairs, or null when `metadata_count` is zero.
    pub metadata: *const vp_string_pair,
    /// Number of entries in `metadata`.
    pub metadata_count: usize,
    /// Nonzero enables `facecolor`.
    pub has_facecolor: i32,
    /// RGBA facecolor components in `[0.0, 1.0]`.
    pub facecolor: [f32; 4],
    /// Nonzero enables `edgecolor`.
    pub has_edgecolor: i32,
    /// RGBA edgecolor components in `[0.0, 1.0]`.
    pub edgecolor: [f32; 4],
}

/// One output variant in a single-render export.
#[repr(C)]
pub struct vp_save_variant {
    /// Must be `size_of::<vp_save_variant>()` for this ABI version.
    pub struct_size: usize,
    /// Output path for file variants; optional label for memory variants.
    pub path: *const c_char,
    /// Explicit format; `VP_IMAGE_FORMAT_AUTO` infers from path/options.
    pub format: i32,
    /// Relative scale; non-positive values select 1.0.
    pub scale: f32,
    /// Explicit output width; zero derives it from height/scale.
    pub width: u32,
    /// Explicit output height; zero derives it from width/scale.
    pub height: u32,
    /// Resize filter used when output size differs from the master.
    pub filter: i32,
    /// Per-variant quality 0..=100; -1 inherits save options.
    pub quality: i32,
    /// Per-variant compression level -1..=9; -1 inherits save options.
    pub compression_level: i32,
    /// CPU/GPU resize/encoder backend selector.
    pub backend: i32,
    /// Per-variant metadata pairs, or null when count is zero.
    pub metadata: *const vp_string_pair,
    /// Number of entries in `metadata`.
    pub metadata_count: usize,
}

/// Per-variant result allocated by the native library.
#[repr(C)]
pub struct vp_variant_result {
    /// Nonzero when this variant succeeded.
    pub success: i32,
    /// Output width in pixels.
    pub width: u32,
    /// Output height in pixels.
    pub height: u32,
    /// Encoded byte count.
    pub bytes: usize,
    /// Nonzero when the GPU variant path was used.
    pub used_gpu: i32,
    /// Library-owned UTF-8 result path/label.
    pub path: *mut c_char,
    /// Library-owned UTF-8 error string, or null on success.
    pub error: *mut c_char,
    /// Library-owned encoded bytes for memory variants.
    pub data: *mut c_uchar,
}

unsafe extern "C" {
    /// Query the runtime ABI version.
    pub fn vp_api_version(major: *mut u32, minor: *mut u32) -> c_int;

    /// Create a headless rendering context at `width` x `height` pixels.
    pub fn vp_context_create(out: *mut *mut vp_context, width: u32, height: u32) -> c_int;
    /// Destroy a rendering context.
    pub fn vp_context_destroy(ctx: *mut vp_context);
    /// Context-owned last-error string. Do not free the returned pointer.
    pub fn vp_last_error(ctx: *const vp_context) -> *const c_char;

    /// Create a figure with one full-canvas axes.
    pub fn vp_figure_create(ctx: *mut vp_context) -> *mut vp_figure;
    /// Destroy a figure.
    pub fn vp_figure_destroy(ctx: *mut vp_context, fig: *mut vp_figure);

    /// Get the figure's default axes.
    pub fn vp_figure_default_axes(fig: *mut vp_figure) -> *mut vp_axes;
    /// Create an additional axes.
    pub fn vp_axes_create(fig: *mut vp_figure) -> *mut vp_axes;
    /// Destroy an explicitly-created axes wrapper.
    pub fn vp_axes_destroy(fig: *mut vp_figure, ax: *mut vp_axes);
    pub fn vp_axes_share_x(a: *mut vp_axes, b: *mut vp_axes) -> c_int;
    pub fn vp_axes_share_y(a: *mut vp_axes, b: *mut vp_axes) -> c_int;
    pub fn vp_axes_share_z(a: *mut vp_axes, b: *mut vp_axes) -> c_int;
    pub fn vp_axes_create_fraction(
        fig: *mut vp_figure,
        left: f32,
        bottom: f32,
        width: f32,
        height: f32,
    ) -> *mut vp_axes;
    pub fn vp_axes_create_subplot(
        fig: *mut vp_figure,
        row: u32,
        col: u32,
        rows: u32,
        cols: u32,
    ) -> *mut vp_axes;
    pub fn vp_subplots_create(
        fig: *mut vp_figure,
        rows: u32,
        cols: u32,
        sharex: c_int,
        sharey: c_int,
        out_axes: *mut *mut *mut vp_axes,
        count: *mut usize,
    ) -> c_int;
    pub fn vp_axes_array_destroy(axes: *mut *mut vp_axes);
    pub fn vp_twinx(fig: *mut vp_figure, parent: *mut vp_axes) -> *mut vp_axes;
    pub fn vp_twiny(fig: *mut vp_figure, parent: *mut vp_axes) -> *mut vp_axes;
    pub fn vp_axes_secondary_x_linear(ax: *mut vp_axes, scale: f32, offset: f32) -> c_int;
    pub fn vp_axes_secondary_y_linear(ax: *mut vp_axes, scale: f32, offset: f32) -> c_int;
    pub fn vp_inset_axes(
        fig: *mut vp_figure,
        parent: *mut vp_axes,
        x: f32,
        y: f32,
        w: f32,
        h: f32,
    ) -> *mut vp_axes;
    pub fn vp_indicate_inset_zoom(parent: *mut vp_axes, inset: *mut vp_axes) -> c_int;
    pub fn vp_indicate_inset(
        parent: *mut vp_axes,
        x0: f32,
        y0: f32,
        x1: f32,
        y1: f32,
        inset_or_null: *mut vp_axes,
    ) -> c_int;

    /// Add an f32 line series.
    pub fn vp_plot_line(
        fig: *mut vp_figure,
        xs: *const f32,
        ys: *const f32,
        n: usize,
        color: *const c_char,
    ) -> c_int;

    /// Add an f64 line series. X values are stored as `float(x - x0)` by the C++ side.
    pub fn vp_plot_line_d(
        fig: *mut vp_figure,
        xs: *const f64,
        ys: *const f64,
        n: usize,
        color: *const c_char,
        label: *const c_char,
        x0: f64,
    ) -> c_int;

    /// Add an f32 scatter series.
    pub fn vp_plot_scatter(
        fig: *mut vp_figure,
        xs: *const f32,
        ys: *const f32,
        n: usize,
        color: *const c_char,
        size: f32,
    ) -> c_int;

    /// Set or clear the axes title.
    pub fn vp_set_title(fig: *mut vp_figure, text: *const c_char) -> c_int;
    /// Set or clear the x-axis label.
    pub fn vp_set_xlabel(fig: *mut vp_figure, text: *const c_char) -> c_int;
    /// Set or clear the y-axis label.
    pub fn vp_set_ylabel(fig: *mut vp_figure, text: *const c_char) -> c_int;
    /// Enable or disable the axes grid.
    pub fn vp_set_grid(fig: *mut vp_figure, on: c_int) -> c_int;
    /// Show or hide the legend.
    pub fn vp_set_legend(fig: *mut vp_figure, on: c_int) -> c_int;
    /// Set the legend location string.
    pub fn vp_set_legend_loc(fig: *mut vp_figure, loc: *const c_char) -> c_int;
    /// Set manual x-axis limits.
    pub fn vp_set_xlim(fig: *mut vp_figure, lo: f32, hi: f32) -> c_int;
    /// Set manual y-axis limits.
    pub fn vp_set_ylim(fig: *mut vp_figure, lo: f32, hi: f32) -> c_int;
    /// Rotate and align date x tick labels.
    pub fn vp_autofmt_xdate(
        fig: *mut vp_figure,
        bottom: f32,
        rotation: f32,
        halign: *const c_char,
    ) -> c_int;
    /// Read currently located x tick positions.
    pub fn vp_get_xticks(
        fig: *mut vp_figure,
        out: *mut f64,
        capacity: usize,
        count_out: *mut usize,
    ) -> c_int;
    /// Read currently located y tick positions.
    pub fn vp_get_yticks(
        fig: *mut vp_figure,
        out: *mut f64,
        capacity: usize,
        count_out: *mut usize,
    ) -> c_int;
    /// Set fixed x tick positions.
    pub fn vp_set_xticks(
        fig: *mut vp_figure,
        positions: *const f64,
        count: usize,
    ) -> c_int;
    /// Set fixed y tick positions.
    pub fn vp_set_yticks(
        fig: *mut vp_figure,
        positions: *const f64,
        count: usize,
    ) -> c_int;

    pub fn vp_axes_plot_line(
        ax: *mut vp_axes,
        xs: *const f32,
        ys: *const f32,
        n: usize,
        color: *const c_char,
    ) -> c_int;
    pub fn vp_axes_plot_line_d(
        ax: *mut vp_axes,
        xs: *const f64,
        ys: *const f64,
        n: usize,
        color: *const c_char,
        label: *const c_char,
        x0: f64,
    ) -> c_int;
    pub fn vp_axes_plot_scatter(
        ax: *mut vp_axes,
        xs: *const f32,
        ys: *const f32,
        n: usize,
        color: *const c_char,
        size: f32,
    ) -> c_int;
    pub fn vp_axes_set_title(ax: *mut vp_axes, text: *const c_char) -> c_int;
    pub fn vp_axes_set_xlabel(ax: *mut vp_axes, text: *const c_char) -> c_int;
    pub fn vp_axes_set_ylabel(ax: *mut vp_axes, text: *const c_char) -> c_int;
    pub fn vp_axes_set_grid(
        ax: *mut vp_axes,
        axis_mask: c_int,
        which: *const c_char,
        on: c_int,
    ) -> c_int;
    pub fn vp_axes_set_grid_style(
        ax: *mut vp_axes,
        which: *const c_char,
        color: *const c_char,
        width: f32,
        linestyle: *const c_char,
    ) -> c_int;
    pub fn vp_axes_set_legend(ax: *mut vp_axes, on: c_int) -> c_int;
    pub fn vp_axes_set_legend_loc(ax: *mut vp_axes, loc: *const c_char) -> c_int;
    pub fn vp_axes_set_xlim(ax: *mut vp_axes, lo: f32, hi: f32) -> c_int;
    pub fn vp_axes_set_ylim(ax: *mut vp_axes, lo: f32, hi: f32) -> c_int;
    pub fn vp_axes_set_xlim_d(ax: *mut vp_axes, lo: f64, hi: f64) -> c_int;
    pub fn vp_axes_set_ylim_d(ax: *mut vp_axes, lo: f64, hi: f64) -> c_int;
    pub fn vp_axes_set_xbound(
        ax: *mut vp_axes,
        has_lo: c_int,
        lo: f64,
        has_hi: c_int,
        hi: f64,
    ) -> c_int;
    pub fn vp_axes_set_ybound(
        ax: *mut vp_axes,
        has_lo: c_int,
        lo: f64,
        has_hi: c_int,
        hi: f64,
    ) -> c_int;
    pub fn vp_axes_set_xscale(ax: *mut vp_axes, scale: *const c_char) -> c_int;
    pub fn vp_axes_set_yscale(ax: *mut vp_axes, scale: *const c_char) -> c_int;
    pub fn vp_axes_set_zscale(ax: *mut vp_axes, scale: *const c_char) -> c_int;
    pub fn vp_axes_set_logx(ax: *mut vp_axes, on: c_int) -> c_int;
    pub fn vp_axes_set_logy(ax: *mut vp_axes, on: c_int) -> c_int;
    pub fn vp_axes_invert_x(ax: *mut vp_axes) -> c_int;
    pub fn vp_axes_invert_y(ax: *mut vp_axes) -> c_int;
    pub fn vp_axes_set_margins(ax: *mut vp_axes, x: f32, y: f32) -> c_int;
    pub fn vp_axes_set_zlim(ax: *mut vp_axes, lo: f64, hi: f64) -> c_int;
    pub fn vp_axes_set_zmargin(ax: *mut vp_axes, margin: f32) -> c_int;
    pub fn vp_axes_set_pane_color(ax: *mut vp_axes, axis: c_int, color: *const c_char) -> c_int;
    pub fn vp_axes_mouse_init(ax: *mut vp_axes, rotate: c_int) -> c_int;
    pub fn vp_axes_date(ax: *mut vp_axes, axis: c_int) -> c_int;
    pub fn vp_axes_set_datetime_converter(
        ax: *mut vp_axes,
        axis: c_int,
        epoch_offset_days: f64,
    ) -> c_int;
    pub fn vp_axes_set_date_epoch(
        ax: *mut vp_axes,
        axis: c_int,
        iso8601: *const c_char,
    ) -> c_int;
    pub fn vp_axes_set_date_formatter(
        ax: *mut vp_axes,
        axis: c_int,
        fmt: *const c_char,
    ) -> c_int;
    pub fn vp_axes_set_auto_date_formatter(ax: *mut vp_axes, axis: c_int) -> c_int;
    pub fn vp_axes_set_concise_date_formatter(ax: *mut vp_axes, axis: c_int) -> c_int;
    pub fn vp_axes_set_tick_formatter(
        ax: *mut vp_axes,
        axis: c_int,
        which: c_int,
        fn_: vp_tick_formatter_fn,
        user_data: *mut c_void,
    ) -> c_int;
    pub fn vp_axes_clear_tick_formatter(ax: *mut vp_axes, axis: c_int, which: c_int) -> c_int;
    pub fn vp_axes_set_tick_label_rotation(
        ax: *mut vp_axes,
        axis: c_int,
        degrees: f32,
        halign: *const c_char,
    ) -> c_int;
    pub fn vp_axes_set_tick_label_format(
        ax: *mut vp_axes,
        axis: c_int,
        fmt: *const c_char,
    ) -> c_int;
    pub fn vp_axes_set_eng_formatter(
        ax: *mut vp_axes,
        axis: c_int,
        unit_suffix: *const c_char,
        precision: c_int,
    ) -> c_int;
    pub fn vp_axes_set_ticks(
        ax: *mut vp_axes,
        axis: c_int,
        positions: *const f64,
        n: usize,
        labels: *const *const c_char,
        nbins: c_int,
    ) -> c_int;
    pub fn vp_axes_get_ticks(
        ax: *mut vp_axes,
        axis: c_int,
        out: *mut f64,
        capacity: usize,
        count: *mut usize,
    ) -> c_int;
    pub fn vp_axes_locator_params(ax: *mut vp_axes, axis: c_int, nbins: c_int) -> c_int;
    pub fn vp_axes_tick_params(ax: *mut vp_axes, params: *const vp_tick_params) -> c_int;
    pub fn vp_axes_minorticks(ax: *mut vp_axes, axis: c_int, on: c_int) -> c_int;
    pub fn vp_figure_autofmt_xdate(
        fig: *mut vp_figure,
        rotation: f32,
        halign: *const c_char,
    ) -> c_int;
    pub fn vp_axes_set_xlabel_position(ax: *mut vp_axes, pos: *const c_char) -> c_int;
    pub fn vp_axes_set_ylabel_position(ax: *mut vp_axes, pos: *const c_char) -> c_int;
    pub fn vp_axes_set_ticks_position(
        ax: *mut vp_axes,
        axis: c_int,
        pos: *const c_char,
    ) -> c_int;
    pub fn vp_axes_set_spine_visible(
        ax: *mut vp_axes,
        side: *const c_char,
        on: c_int,
    ) -> c_int;
    pub fn vp_axes_set_axis_on(ax: *mut vp_axes, on: c_int) -> c_int;
    pub fn vp_axes_set_frame_on(ax: *mut vp_axes, on: c_int) -> c_int;
    pub fn vp_axes_set_aspect(ax: *mut vp_axes, mode: *const c_char) -> c_int;
    pub fn vp_axes_set_box_aspect(ax: *mut vp_axes, ratio: f32) -> c_int;
    pub fn vp_axes_set_adjustable(ax: *mut vp_axes, adj: *const c_char) -> c_int;

    /// Render the figure and encode it as a PNG file.
    pub fn vp_savefig_png(fig: *mut vp_figure, path: *const c_char) -> c_int;
    /// Render the figure and return a malloc'd RGBA8 buffer.
    pub fn vp_render_rgba(
        fig: *mut vp_figure,
        out: *mut *mut c_uchar,
        out_size: usize,
        width: *mut u32,
        height: *mut u32,
    ) -> c_int;
    /// Free a buffer returned by [`vp_render_rgba`].
    pub fn vp_free_buffer(buf: *mut c_uchar);

    /// Generic savefig with format inference and full save options.
    pub fn vp_savefig(
        fig: *mut vp_figure,
        path: *const c_char,
        options: *const vp_save_options,
    ) -> c_int;
    /// Single-render export of all file variants.
    pub fn vp_savefig_variants(
        fig: *mut vp_figure,
        options: *const vp_save_options,
        variants: *const vp_save_variant,
        nvariants: usize,
        results_out: *mut *mut vp_variant_result,
        results_count_out: *mut usize,
    ) -> c_int;
    /// Single-render export returning encoded bytes in memory.
    pub fn vp_savefig_variants_memory(
        fig: *mut vp_figure,
        options: *const vp_save_options,
        variants: *const vp_save_variant,
        nvariants: usize,
        results_out: *mut *mut vp_variant_result,
        results_count_out: *mut usize,
    ) -> c_int;
    /// Free a result array returned by the variant export functions.
    pub fn vp_variant_results_destroy(results: *mut vp_variant_result, count: usize);

    /// Query whether GPU compute is usable on this context.
    pub fn vp_compute_available(ctx: *mut vp_context, out: *mut c_int) -> c_int;
    /// Set the compute offload backend and optionally return the previous one.
    pub fn vp_compute_set_backend(ctx: *mut vp_context, backend: c_int, prev: *mut c_int) -> c_int;
    /// Query the compute offload backend.
    pub fn vp_compute_backend(ctx: *mut vp_context, out: *mut c_int) -> c_int;

    /// Create a device buffer.
    pub fn vp_cbuf_create(
        ctx: *mut vp_context,
        bytes: usize,
        device_local: c_int,
        out: *mut *mut vp_cbuf,
    ) -> c_int;
    /// Write host bytes into a device buffer.
    pub fn vp_cbuf_write(
        ctx: *mut vp_context,
        buf: *mut vp_cbuf,
        offset: usize,
        src: *const c_void,
        bytes: usize,
    ) -> c_int;
    /// Read bytes from a device buffer into host memory.
    pub fn vp_cbuf_read(
        ctx: *mut vp_context,
        buf: *mut vp_cbuf,
        offset: usize,
        dst: *mut c_void,
        bytes: usize,
    ) -> c_int;
    /// Destroy a device buffer.
    pub fn vp_cbuf_destroy(ctx: *mut vp_context, buf: *mut vp_cbuf);

    /// Host-array median-of-five filter.
    pub fn vp_compute_median5(
        ctx: *mut vp_context,
        input: *const f32,
        output: *mut f32,
        n: usize,
    ) -> c_int;
    /// Host-array range blank/clamp transform.
    pub fn vp_compute_range(
        ctx: *mut vp_context,
        input: *const f32,
        output: *mut f32,
        n: usize,
        lo: f32,
        hi: f32,
        mode: c_int,
    ) -> c_int;
    /// Host-array non-NaN reduction for f32.
    pub fn vp_compute_reduce_f32(
        ctx: *mut vp_context,
        input: *const f32,
        n: usize,
        count: *mut f64,
        sum: *mut f64,
        min: *mut f64,
        max: *mut f64,
    ) -> c_int;
    /// Host-array non-NaN reduction for f64.
    pub fn vp_compute_reduce_f64(
        ctx: *mut vp_context,
        input: *const f64,
        n: usize,
        count: *mut f64,
        sum: *mut f64,
        min: *mut f64,
        max: *mut f64,
    ) -> c_int;
    /// Host-array inclusive scan for u32.
    pub fn vp_compute_scan_u32(
        ctx: *mut vp_context,
        input: *const u32,
        output: *mut u32,
        n: usize,
    ) -> c_int;
    /// Host-array inclusive scan for f64.
    pub fn vp_compute_scan_f64(
        ctx: *mut vp_context,
        input: *const f64,
        output: *mut f64,
        n: usize,
    ) -> c_int;
    /// Host-array mask compaction for f32 columns.
    pub fn vp_compute_compact_f32(
        ctx: *mut vp_context,
        mask: *const u32,
        n: usize,
        ncols: usize,
        cols_in: *const *const f32,
        cols_out: *const *mut f32,
        kept: *mut usize,
    ) -> c_int;
    /// Host-array mask compaction for f64 columns.
    pub fn vp_compute_compact_f64(
        ctx: *mut vp_context,
        mask: *const u32,
        n: usize,
        ncols: usize,
        cols_in: *const *const f64,
        cols_out: *const *mut f64,
        kept: *mut usize,
    ) -> c_int;
    /// Search sorted f64 keys for multiple queries.
    pub fn vp_compute_searchsorted_f64(
        ctx: *mut vp_context,
        xs: *const f64,
        n: usize,
        qs: *const f64,
        m: usize,
        side: c_int,
        out_idx: *mut i32,
    ) -> c_int;
    /// Nearest sorted f64 key for multiple queries.
    pub fn vp_compute_nearest_f64(
        ctx: *mut vp_context,
        xs: *const f64,
        n: usize,
        qs: *const f64,
        m: usize,
        out_idx: *mut i32,
    ) -> c_int;
    /// CRC-64/XZ checksum over host memory.
    pub fn vp_crc64(data: *const c_void, bytes: usize) -> u64;

    /// Device-buffer median-of-five filter.
    pub fn vp_cop_median5(
        ctx: *mut vp_context,
        src: *mut vp_cbuf,
        dst: *mut vp_cbuf,
        n: usize,
    ) -> c_int;
    /// Device-buffer range blank/clamp transform.
    pub fn vp_cop_range(
        ctx: *mut vp_context,
        src: *mut vp_cbuf,
        dst: *mut vp_cbuf,
        n: usize,
        lo: f32,
        hi: f32,
        mode: c_int,
    ) -> c_int;
    /// Device-buffer non-NaN reduction for f32.
    pub fn vp_cop_reduce_f32(
        ctx: *mut vp_context,
        src: *mut vp_cbuf,
        n: usize,
        count: *mut f64,
        sum: *mut f64,
        min: *mut f64,
        max: *mut f64,
    ) -> c_int;
    /// Device-buffer non-NaN reduction for f64.
    pub fn vp_cop_reduce_f64(
        ctx: *mut vp_context,
        src: *mut vp_cbuf,
        n: usize,
        count: *mut f64,
        sum: *mut f64,
        min: *mut f64,
        max: *mut f64,
    ) -> c_int;
    /// Device-buffer inclusive scan for u32.
    pub fn vp_cop_scan_u32(
        ctx: *mut vp_context,
        src: *mut vp_cbuf,
        dst: *mut vp_cbuf,
        n: usize,
    ) -> c_int;
    /// Device-buffer inclusive scan for f64.
    pub fn vp_cop_scan_f64(
        ctx: *mut vp_context,
        src: *mut vp_cbuf,
        dst: *mut vp_cbuf,
        n: usize,
    ) -> c_int;
    /// Device compaction phase one: allocate and fill output offsets.
    pub fn vp_cop_compact_offsets(
        ctx: *mut vp_context,
        mask: *mut vp_cbuf,
        n: usize,
        offsets_out: *mut *mut vp_cbuf,
    ) -> c_int;
    /// Device compaction phase two for one f32 column.
    pub fn vp_cop_compact_apply_f32(
        ctx: *mut vp_context,
        src: *mut vp_cbuf,
        dst: *mut vp_cbuf,
        mask: *mut vp_cbuf,
        offsets: *mut vp_cbuf,
        n: usize,
    ) -> c_int;
    /// Device compaction phase two for one f64 column.
    pub fn vp_cop_compact_apply_f64(
        ctx: *mut vp_context,
        src: *mut vp_cbuf,
        dst: *mut vp_cbuf,
        mask: *mut vp_cbuf,
        offsets: *mut vp_cbuf,
        n: usize,
    ) -> c_int;
    /// Device-buffer sorted search.
    pub fn vp_cop_searchsorted_f64(
        ctx: *mut vp_context,
        xs: *mut vp_cbuf,
        n: usize,
        qs: *mut vp_cbuf,
        m: usize,
        side: c_int,
        out_idx: *mut vp_cbuf,
    ) -> c_int;
    /// Device-buffer nearest search.
    pub fn vp_cop_nearest_f64(
        ctx: *mut vp_context,
        xs: *mut vp_cbuf,
        n: usize,
        qs: *mut vp_cbuf,
        m: usize,
        out_idx: *mut vp_cbuf,
    ) -> c_int;
    /// Device-buffer radix sort of f64 keys with u32 payloads.
    pub fn vp_cop_radix_sort_f64(
        ctx: *mut vp_context,
        keys: *mut vp_cbuf,
        payloads: *mut vp_cbuf,
        n: usize,
    ) -> c_int;
    /// Device-buffer keep-last deduplication after radix sorting.
    pub fn vp_cop_dedup_keep_last(
        ctx: *mut vp_context,
        keys: *mut vp_cbuf,
        payloads: *mut vp_cbuf,
        n: usize,
        keep_mask: *mut vp_cbuf,
    ) -> c_int;

    /// Batched Levenberg-Marquardt curve fit over host arrays.
    pub fn vp_compute_lm_fit(
        ctx: *mut vp_context,
        xs: *const f64,
        npts: usize,
        ys: *const f64,
        ws: *const f64,
        pt_off: *const u32,
        nc: usize,
        model: *const u32,
        p0: *const f64,
        lo: *const f64,
        hi: *const f64,
        max_iter: u32,
        params_out: *mut f64,
        cost_out: *mut f64,
    ) -> c_int;
    /// Batched Levenberg-Marquardt curve fit over device buffers.
    pub fn vp_cop_lm_fit(
        ctx: *mut vp_context,
        xs: *mut vp_cbuf,
        npts: usize,
        ys: *mut vp_cbuf,
        ws: *mut vp_cbuf,
        pt_off: *mut vp_cbuf,
        model: *mut vp_cbuf,
        p0: *mut vp_cbuf,
        lo: *mut vp_cbuf,
        hi: *mut vp_cbuf,
        nc: usize,
        max_iter: u32,
        params_out: *mut vp_cbuf,
        cost_out: *mut vp_cbuf,
    ) -> c_int;

    /// Host-array per-bucket count/sum/min/max statistics.
    pub fn vp_compute_bucket_stats_f64(
        ctx: *mut vp_context,
        xs: *const f64,
        n: usize,
        vals: *const f64,
        edges: *const f64,
        m: usize,
        stats_out: *mut f64,
    ) -> c_int;
    /// Device-buffer per-bucket count/sum/min/max statistics.
    pub fn vp_cop_bucket_stats_f64(
        ctx: *mut vp_context,
        xs: *mut vp_cbuf,
        n: usize,
        vals: *mut vp_cbuf,
        edges: *mut vp_cbuf,
        m: usize,
        stats_out: *mut vp_cbuf,
    ) -> c_int;
}

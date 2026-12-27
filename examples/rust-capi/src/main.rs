//! Minimal Rust consumer of the VolcanoPlot C ABI.
//!
//! Build the C++ side first:
//!   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j4
//! Then:
//!   VOLCANO_BUILD_DIR=$PWD/build/src/capi cargo run --release
//! (adjust VOLCANO_BUILD_DIR to wherever libvolcanocapi.so landed)

use std::ffi::CString;
use std::os::raw::{c_char, c_float, c_int, c_uint, c_uchar};

#[repr(C)]
struct vp_context { _private: [u8; 0] }
#[repr(C)]
struct vp_figure { _private: [u8; 0] }

#[repr(C)]
#[derive(Debug, PartialEq)]
enum vp_result { Ok = 0, InvalidArg = -1, Backend = -2, Render = -3, Encode = -4, NoMem = -5 }

extern "C" {
    fn vp_api_version(major: *mut c_uint, minor: *mut c_uint) -> vp_result;
    fn vp_context_create(out: *mut *mut vp_context, w: c_uint, h: c_uint) -> vp_result;
    fn vp_context_destroy(ctx: *mut vp_context);
    fn vp_last_error(ctx: *const vp_context) -> *const c_char;
    fn vp_figure_create(ctx: *mut vp_context) -> *mut vp_figure;
    fn vp_figure_destroy(ctx: *mut vp_context, fig: *mut vp_figure);
    fn vp_plot_line(fig: *mut vp_figure, xs: *const c_float, ys: *const c_float,
                    n: usize, color: *const c_char) -> vp_result;
    fn vp_set_title(fig: *mut vp_figure, text: *const c_char) -> vp_result;
    fn vp_set_xlabel(fig: *mut vp_figure, text: *const c_char) -> vp_result;
    fn vp_set_ylabel(fig: *mut vp_figure, text: *const c_char) -> vp_result;
    fn vp_set_grid(fig: *mut vp_figure, on: c_int) -> vp_result;
    fn vp_savefig_png(fig: *mut vp_figure, path: *const c_char) -> vp_result;
    fn vp_render_rgba(fig: *mut vp_figure, out: *mut *mut c_uchar, out_size: usize,
                       w: *mut c_uint, h: *mut c_uint) -> vp_result;
    fn vp_free_buffer(buf: *mut c_uchar);
}

fn check(rc: vp_result, ctx: *const vp_context, what: &str) {
    if rc != vp_result::Ok {
        let msg = unsafe { std::ffi::CStr::from_ptr(vp_last_error(ctx)) };
        panic!("{what} failed: {rc:?}: {}", msg.to_string_lossy());
    }
}

fn main() {
    unsafe {
        let (mut maj, mut min) = (0, 0);
        check(vp_api_version(&mut maj, &mut min), std::ptr::null(), "version");
        println!("volcanocapi {maj}.{min}");

        let mut ctx: *mut vp_context = std::ptr::null_mut();
        check(vp_context_create(&mut ctx, 800, 600), ctx, "context_create");

        let fig = vp_figure_create(ctx);
        assert!(!fig.is_null(), "figure_create failed");

        // Sine wave — stack arrays, pass pointers (the C ABI copies
        // into the figure's Series2D).
        let n = 256usize;
        let mut xs = vec![0f32; n];
        let mut ys = vec![0f32; n];
        for i in 0..n {
            xs[i] = i as f32 / (n - 1) as f32;
            ys[i] = (i as f32 * 0.15).sin();
        }
        let color = CString::new("#2060c0").unwrap();
        check(vp_plot_line(fig, xs.as_ptr(), ys.as_ptr(), n, color.as_ptr()),
              ctx, "plot_line");
        check(vp_set_title(fig, c"Rust + Vulkan".as_ptr()), ctx, "title");
        check(vp_set_xlabel(fig, c"t".as_ptr()), ctx, "xlabel");
        check(vp_set_ylabel(fig, c"sin(t)".as_ptr()), ctx, "ylabel");
        check(vp_set_grid(fig, 1), ctx, "grid");

        check(vp_savefig_png(fig, c"/tmp/rust_capi.png".as_ptr()), ctx, "savefig");
        println!("wrote /tmp/rust_capi.png");

        // Buffer API: caller-owned RGBA8, released with vp_free_buffer.
        let (mut px, mut w, mut h) = (std::ptr::null_mut(), 0, 0);
        check(vp_render_rgba(fig, &mut px, usize::MAX, &mut w, &mut h),
              ctx, "render_rgba");
        println!("rendered {w}x{h} rgba buffer");
        vp_free_buffer(px);

        vp_figure_destroy(ctx, fig);
        vp_context_destroy(ctx);
    }
}

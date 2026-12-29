//! Minimal Rust consumer of the documented `volcanoplot` crate.
//!
//! Build the C++ side first:
//!   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j4
//! Then run this example:
//!   cargo run --release
//!
//! The crate locates `../../build/src/capi/libvolcanocapi.so` automatically
//! in a normal checkout; set `VOLCANO_CAPI_DIR` or `VOLCANO_BUILD_DIR` for
//! nonstandard build locations.

use volcanoplot::{api_version, Context};

fn main() -> volcanoplot::Result<()> {
    let (major, minor) = api_version()?;
    println!("volcanocapi {major}.{minor}");

    let ctx = Context::new(800, 600)?;
    let fig = ctx.figure()?;

    // Sine wave — the C ABI copies the data synchronously into the figure.
    let n = 256usize;
    let xs: Vec<f32> = (0..n).map(|i| i as f32 / (n - 1) as f32).collect();
    let ys: Vec<f32> = (0..n).map(|i| (i as f32 * 0.15).sin()).collect();

    fig.plot_line(&xs, &ys, Some("#2060c0"))?;
    fig.set_title(Some("Rust + Vulkan"))?;
    fig.set_xlabel(Some("t"))?;
    fig.set_ylabel(Some("sin(t)"))?;
    fig.set_grid(true)?;

    fig.savefig_png("/tmp/rust_capi.png")?;
    println!("wrote /tmp/rust_capi.png");

    // Buffer API: caller-owned RGBA8, released automatically on drop.
    let image = fig.render_rgba()?;
    println!(
        "rendered {}x{} RGBA buffer ({} bytes)",
        image.width(),
        image.height(),
        image.len()
    );
    Ok(())
}

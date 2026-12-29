//! Single-render multi-variant export example.
//!
//! Run with:
//! `cargo run --example export`

use volcanoplot::{Context, ImageFormat, SaveOptions, SaveVariant};

fn main() -> volcanoplot::Result<()> {
    let ctx = Context::new(900, 540)?;
    let fig = ctx.figure()?;

    let xs: Vec<f32> = (0..256).map(|i| i as f32 / 255.0).collect();
    let ys: Vec<f32> = xs.iter().map(|x| (x * 12.0).sin()).collect();
    fig.plot_line(&xs, &ys, Some("#2060c0"))?;
    fig.set_title(Some("multi-variant export"))?;
    fig.set_xlabel(Some("x"))?;
    fig.set_ylabel(Some("sin(12x)"))?;
    fig.set_grid(true)?;

    let files = fig.savefig_variants(
        &[
            SaveVariant::file("/tmp/volcanoplot-rust-main.png"),
            SaveVariant::file("/tmp/volcanoplot-rust-preview.jpg")
                .with_size(Some(480), None)
                .with_quality(85),
        ],
        Some(&SaveOptions {
            tight: true,
            pad_inches: Some(0.05),
            ..SaveOptions::default()
        }),
    )?;
    for result in &files {
        println!(
            "{}: {}x{}, {} bytes, gpu={}",
            result.path, result.width, result.height, result.bytes, result.used_gpu
        );
    }

    let memory = fig.savefig_variants_memory(
        &[SaveVariant::memory_labeled("webp-preview")
            .with_format(ImageFormat::Webp)
            .with_scale(0.5)
            .with_quality(80)],
        None,
    )?;
    println!(
        "memory webp: {} bytes",
        memory[0].data.as_ref().map_or(0, Vec::len)
    );
    Ok(())
}

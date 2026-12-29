//! Render a sine wave to `/tmp/volcanoplot-rust-line.png`.
//!
//! Run from the crate directory after building the native C++ library:
//!
//! ```bash
//! cargo run --example line --release
//! ```

use volcanoplot::Context;

fn main() -> volcanoplot::Result<()> {
    let ctx = Context::new(900, 540)?;
    let fig = ctx.figure()?;

    let n = 2048;
    let xs: Vec<f64> = (0..n).map(|i| i as f64 * 0.01).collect();
    let ys: Vec<f64> = xs.iter().map(|x| x.sin()).collect();

    fig.plot_line_d(&xs, &ys, Some("#2060c0"), Some("sin(x)"), xs[0])?;
    fig.set_title(Some("VolcanoPlot from Rust"))?;
    fig.set_xlabel(Some("x"))?;
    fig.set_ylabel(Some("sin(x)"))?;
    fig.set_grid(true)?;
    fig.set_legend(true)?;
    fig.set_legend_loc(Some("upper right"))?;

    let path = "/tmp/volcanoplot-rust-line.png";
    fig.savefig_png(path)?;
    println!("wrote {path}");
    Ok(())
}

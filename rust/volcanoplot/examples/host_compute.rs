//! Demonstrate host-array compute operations.
//!
//! The operations use GPU acceleration when available and VolcanoPlot's CPU
//! reference implementation according to the context offload policy.

use volcanoplot::{Context, SearchSide};

fn main() -> volcanoplot::Result<()> {
    let ctx = Context::new(64, 64)?;
    println!("GPU compute available: {}", ctx.compute_available()?);
    println!("compute backend: {:?}", ctx.compute_backend()?);

    let input = [1.0, 1.0, 100.0, 1.0, 1.0];
    let mut despiked = [0.0; 5];
    ctx.median5(&input, &mut despiked)?;
    println!("median5({input:?}) = {despiked:?}");

    let reduction = ctx.reduce_f64(&[1.0, f64::NAN, 3.0, 5.0])?;
    println!("reduce_f64 = {reduction:?}");

    let positions =
        ctx.searchsorted_f64(&[0.0, 1.0, 2.0, 3.0], &[0.5, 1.0, 4.0], SearchSide::Left)?;
    println!("searchsorted = {positions:?}");

    let buckets = ctx.bucket_stats_f64(
        &[0.1, 0.2, 1.2, 1.8],
        &[10.0, 20.0, 30.0, 40.0],
        &[0.0, 1.0, 2.0],
    )?;
    println!("bucket stats = {buckets:?}");

    println!("crc64(\"123456789\") = {:#x}", Context::crc64(b"123456789"));
    Ok(())
}

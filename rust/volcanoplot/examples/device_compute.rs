//! Demonstrate a small device-resident compute pipeline.
//!
//! Unlike host-span operations, device operations require usable GPU compute.

use volcanoplot::Context;

fn main() -> volcanoplot::Result<()> {
    let ctx = Context::new(64, 64)?;
    if !ctx.compute_available()? {
        println!("GPU compute is not available on this device; nothing to run");
        return Ok(());
    }

    let values = [1.0_f64, 2.0, 3.0, 4.0];
    let n = values.len();
    let src = ctx.device_buffer(n * 8, true)?;
    let scanned = ctx.device_buffer(n * 8, true)?;

    src.write_f64s(0, &values)?;
    ctx.cop_scan_f64(&src, &scanned, n)?;
    println!(
        "device scan: {:?} -> {:?}",
        values,
        scanned.read_f64s(0, n)?
    );

    let stats = ctx.cop_reduce_f64(&src, n)?;
    println!("device reduction: {stats:?}");
    Ok(())
}

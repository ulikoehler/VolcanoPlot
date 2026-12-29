# volcanoplot

Safe, fully documented Rust bindings for the VolcanoPlot Vulkan plotting and
compute library.

The crate wraps the complete stable C ABI exported by `libvolcanocapi`.
Nothing is reimplemented in Rust: rendering, GPU kernels, CPU fallbacks, image
encoding, and diagnostics execute in VolcanoPlot's native C++ implementation.

## Features

- headless line/scatter rendering;
- generic savefig export and single-render multi-variant file/memory export;
- owned RGBA8 render buffers with slice access;
- ownership-encoded `Context -> Figure/DeviceBuffer` lifetimes;
- typed device-buffer read/write helpers;
- host-span compute: median5, range, reductions, scans, compaction,
  searchsorted/nearest, batched LM fitting, bucketed statistics, CRC-64;
- device-resident compute: scans, reductions, compaction, sorted/nearest
  lookup, radix sort, keep-last dedup, LM fitting, bucketed statistics;
- structured error propagation with native diagnostics;
- complete public rustdoc plus integration tests and examples.

The stable C ABI currently exposes one full-canvas axes with line/scatter
series, generic/variant image export, RGBA output, and the compute layer. It
does not yet expose the full C++/Python matplotlib-style plot-type catalog or
datetime unit formatting. See `docs/RUST.md` in the VolcanoPlot repository for
the exact scope boundary and roadmap notes.

## Build

Rust 1.82 or newer is required. Build VolcanoPlot first:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
```

Then use the crate as a path dependency:

```toml
[dependencies]
volcanoplot = { path = "/path/to/VolcanoPlot/rust/volcanoplot" }
```

The crate looks for `libvolcanocapi.so` in `VOLCANO_CAPI_DIR`,
`VOLCANO_BUILD_DIR`, or the normal checkout build directory. Downstream
binaries need a runtime library path: system installation, `LD_LIBRARY_PATH`,
or an rpath in their own `build.rs`. See `examples/rust-capi/build.rs` for a
working example.

## Example

```rust,no_run
use volcanoplot::Context;

fn main() -> volcanoplot::Result<()> {
    let ctx = Context::new(800, 600)?;
    let fig = ctx.figure()?;
    let xs = [0.0, 1.0, 2.0, 3.0];
    let ys = [0.0, 1.0, 0.0, 1.0];
    fig.plot_line(&xs, &ys, Some("C3"))?;
    fig.set_xlabel(Some("x"))?;
    fig.set_grid(true)?;
    fig.savefig_png("out.png")?;
    Ok(())
}
```

## Documentation and tests

```bash
cd rust/volcanoplot
cargo doc --no-deps --open
cargo test
cargo clippy --all-targets -- -D warnings
```

The full integration guide is `docs/RUST.md` in the VolcanoPlot repository.

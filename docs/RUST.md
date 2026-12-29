# Rust API (`rust/volcanoplot`)

`rust/volcanoplot` is the supported Rust API for VolcanoPlot. It is a safe,
documented wrapper over the stable C ABI in `include/volcano/capi.h`; it does
not reimplement rendering or compute logic in Rust. All rendering, Vulkan
compute, CPU fallbacks, image encoding, and diagnostics are performed by the
same native implementation used by the C++ and Python APIs.

The crate covers the **complete C ABI surface**. That scope includes headless
line/scatter rendering, RGBA readback, host-span compute, device-resident
compute buffers, batched LM fitting, bucketed statistics, radix sort, dedup,
searchsorted/nearest, scans, compaction, reductions, median filtering, range
mapping, CRC-64, generic savefig export, and single-render multi-variant
image exports.

## Explicit scope boundary

The C ABI is currently smaller than the full C++/Python plotting surface. The
Rust crate exposes every stable C ABI entry point, but the C ABI itself
currently supports:

- one headless context/figure with one full-canvas axes;
- line and scatter series;
- title/xlabel/ylabel, grid, legend and legend location, manual x/y limits;
- generic single-image export through `savefig`;
- PNG file output and RGBA8 in-memory rendering;
- single-render multi-variant raster export to files or memory.

It does **not yet** expose the full matplotlib-style plot-type catalog,
the remaining native collection artists, or every figure-level style property.
It does expose multiple axes/subplots and datetime/tick helpers through the C ABI. The
variant export pipeline is the shared raster variant pipeline: PDF/SVG/EPS
selectors produce raster-backed documents there, PGF has no raster variant
encoder, and `savefig` uses the native vector pipeline for
SVG/PDF/EPS/PGF. The raw `sys` module mirrors the current C ABI, so new
C ABI functions can be wrapped without replacing the crate architecture.

## Build requirements

Rust 1.82 or newer is required. Build the native library first:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4   # use -j4 on memory-constrained machines
```

This produces:

```text
build/src/capi/libvolcanocapi.so
```

A Vulkan-capable device/driver is required at runtime. Lavapipe/llvmpipe is
sufficient for headless CI and CPU-rasterized rendering; GPU compute features
depend on the actual device. In particular, fp64 kernels require
`shaderFloat64`, and device-resident bucket statistics additionally require
fp64 atomic extensions.

## Using the crate

In a downstream `Cargo.toml`:

```toml
[dependencies]
volcanoplot = { path = "/path/to/VolcanoPlot/rust/volcanoplot" }
```

Library resolution order:

1. `VOLCANO_CAPI_DIR` — exact directory containing `libvolcanocapi.so`;
2. `VOLCANO_BUILD_DIR` — either the CMake build root or its `src/capi`
   subdirectory;
3. `../../build/src/capi` relative to the crate in a normal VolcanoPlot
   checkout.

### Runtime library path and rpath

Cargo propagates library search paths and link dependencies from the crate,
but it does **not** propagate dependency rpath flags into downstream binary
targets. The crate's own tests/examples receive a development rpath. A
separate downstream executable needs one of:

- a system-installed `libvolcanocapi`;
- `LD_LIBRARY_PATH=/path/to/VolcanoPlot/build/src/capi`;
- or a small downstream `build.rs` that adds an rpath.

`examples/rust-capi/build.rs` demonstrates the recommended local-development
form:

```rust
fn main() {
    println!("cargo:rerun-if-env-changed=VOLCANO_CAPI_DIR");
    let dir = std::env::var("VOLCANO_CAPI_DIR")
        .unwrap_or_else(|_| "/path/to/VolcanoPlot/build/src/capi".into());
    println!("cargo:rustc-link-arg=-Wl,-rpath,{dir}");
}
```

Do not bake absolute build-tree rpaths into redistributable binaries. Either
install the shared library properly or ship it in a documented relative
location with an appropriate `$ORIGIN` rpath. Set `VOLCANOPLOT_NO_RPATH=1`
when building the crate itself without a development rpath.

## Quick start: plotting

```rust,no_run
use volcanoplot::Context;

fn main() -> volcanoplot::Result<()> {
    let ctx = Context::new(900, 540)?;
    let fig = ctx.figure()?;

    let xs: Vec<f32> = (0..512).map(|i| i as f32 / 511.0).collect();
    let ys: Vec<f32> = xs.iter().map(|x| (x * 6.2831853).sin()).collect();

    fig.plot_line(&xs, &ys, Some("#2060c0"))?;
    fig.set_title(Some("Rust + Vulkan"))?;
    fig.set_xlabel(Some("t"))?;
    fig.set_ylabel(Some("sin(2πt)"))?;
    fig.set_grid(true)?;
    fig.savefig_png("/tmp/volcanoplot-rust.png")?;
    Ok(())
}
```

Runnable examples:

```bash
cd rust/volcanoplot
cargo run --example line
cargo run --example export
cargo run --example host_compute
cargo run --example device_compute
```

The independent consumer example in `examples/rust-capi` shows how a separate
crate/binary should link and configure the runtime library path.

## Object model, ownership, and threading

```text
Context
├── Figure<'ctx>
└── DeviceBuffer<'ctx>
```

- `Context` owns one headless Vulkan backend and renderer.
- `Figure` and `DeviceBuffer` borrow their context. Rust lifetimes enforce the
  native destruction order in safe code.
- Create **one context per rendering/compute thread**. `Context` is `Send` so
  it can be moved to its worker thread, but it is intentionally not `Sync`.
- Multiple processes may hold contexts concurrently, subject to GPU memory.
  Each context allocates backend/framebuffer resources.
- **Context pooling is transparent:** dropping a `Context` returns its
  backend+renderer pair to the C-ABI pool (bounded LRU,
  `VOLCANO_GPU_BUNDLE_POOL`, default 8) and the next `Context::new` of the
  same size reuses it — repeated same-size figure batches skip backend
  init entirely. Pool entries hold GPU memory until evicted, so keep the
  pool small in multi-process deployments.
- Device-resident operations require GPU compute. Host-span operations follow
  the `ComputeBackend` policy and may use CPU reference implementations in
  `Auto` mode.

## Error handling

Every fallible safe method returns `volcanoplot::Result<T>`.

| Variant | Meaning |
|---|---|
| `Error::InvalidInput` | Rust-side contract violation detected before the native call: mismatched lengths, interior NUL, wrong-context buffer, undersized buffer, invalid dimension |
| `Error::InvalidArgument` | Native `VP_ERR_INVALID_ARG` |
| `Error::Backend` | Native `VP_ERR_BACKEND`; device/backend/compute failure |
| `Error::Render` | Native `VP_ERR_RENDER` |
| `Error::Encode` | Native `VP_ERR_ENCODE` |
| `Error::NoMemory` | Native `VP_ERR_NOMEM` |
| `Error::Unknown` | Forward-compatible unknown native result code |

Errors copy the context-owned native diagnostic string immediately. Use
`api_version()` when dynamically linking against a library whose version may
differ from the crate's compile-time header version.

## Plotting API map

| Safe Rust API | C ABI | Notes |
|---|---|---|
| `Context::new(width, height)` | `vp_context_create/destroy` | headless canvas/device owner |
| `Context::figure()` | `vp_figure_create/destroy` | one full-canvas axes |
| `Figure::plot_line` | `vp_plot_line` | f32 x/y series |
| `Figure::plot_line_d` | `vp_plot_line_d` | f64 input with explicit `x0` origin before f32 conversion; supports labels |
| `Figure::plot_scatter` | `vp_plot_scatter` | f32 scatter series |
| `set_title`, `set_xlabel`, `set_ylabel` | `vp_set_title/xlabel/ylabel` | `None` clears |
| `set_grid` | `vp_set_grid` | axes grid |
| `set_legend`, `set_legend_loc` | `vp_set_legend`, `vp_set_legend_loc` | entries come from labeled plots |
| `set_xlim`, `set_ylim` | `vp_set_xlim/ylim` | manual limits in render data units |
| `savefig_png` | `vp_savefig_png` | compatibility PNG export |
| `savefig` | `vp_savefig` | generic format/DPI/tight/transparent/metadata/color export; native vector formats supported |
| `savefig_variants` | `vp_savefig_variants` | one render, multiple file variants |
| `savefig_variants_memory` | `vp_savefig_variants_memory` | one render, encoded bytes returned in memory |
| `render_rgba` | `vp_render_rgba`, `vp_free_buffer` | owned RGBA8 buffer wrapper |

## Axes, subplots, and formatting

Use `Figure::axes()` for the default axes or `Figure::subplots(rows, cols)`
for a row-major grid:

```rust,no_run
use volcanoplot::{Axis, Context, ScatterStyle};

let ctx = Context::new(800, 600)?;
let fig = ctx.figure()?;
let subplots = fig.subplots(2, 1)?;
subplots[0].plot_line(&[0.0, 1.0], &[0.0, 1.0], Some("#d62728"))?;
subplots[1].set_xlim(0.0, 1.0)?;
subplots[1].set_date_axis(Axis::X)?;
subplots[1].set_date_formatter(Axis::X, "%Y-%m-%d")?;
# Ok::<(), volcanoplot::Error>(())
```

`Axes` exposes limits, scales, bounds, grids, legends, datetime axes, tick
locators/formatters, label rotation, spine/frame controls, and aspect settings.
Custom formatters are kept alive by an `Axes` while installed:

```rust,no_run
use volcanoplot::{Axis, Context, TickFormatterHandle, TickWhich};

let ctx = Context::new(640, 480)?;
let fig = ctx.figure()?;
let ax = fig.axes()?;
ax.set_tick_formatter(
    Axis::Y,
    TickWhich::Major,
    TickFormatterHandle::new(|value| format!("{value:.3}")),
)?;
# Ok::<(), volcanoplot::Error>(())
```

Enable the optional chrono integration with `--features chrono`:

```rust,no_run
# #[cfg(feature = "chrono")]
# {
use volcanoplot::{Axis, Context};
use chrono::{NaiveDate, NaiveTime};

let ctx = Context::new(640, 480)?;
let fig = ctx.figure()?;
let ax = fig.axes()?;
let epoch = NaiveDate::from_ymd_opt(1970, 1, 1)
    .unwrap()
    .and_time(NaiveTime::MIN);
ax.set_naive_datetime_epoch(Axis::X, epoch)?;
# }
# Ok::<(), volcanoplot::Error>(())
```

### f64/timestamp x coordinates

VolcanoPlot's render vertex model is f32. `plot_line_d` accepts f64 input and
stores `float(x - x0)` natively. Pass a period or epoch origin as `x0` for
timestamp-like data. Manual x limits must use the same relative coordinate
system. This avoids catastrophic f32 precision loss over long epoch ranges,
but it also means the C ABI currently does not format those values back as
calendar datetimes.

## Image export API

`SaveOptions` controls the shared master image:

- `dpi` — output resolution; omitted keeps figure DPI;
- `transparent` and `tight`/`pad_inches` — background and `bbox_inches="tight"`;
- `quality` and `compression_level` — encoder hints;
- `format` — explicit `ImageFormat` override;
- `metadata` — key/value strings inherited by variants;
- `facecolor`/`edgecolor` — optional RGBA overrides.

`SaveVariant` controls each output independently:

- `path` — file destination or memory-result label;
- `format`, `scale`, `width`/`height`, and `filter` — output geometry;
- `quality`, `compression_level`, `backend`, and `metadata` — per-variant
  encoder controls.

File and memory example:

```rust,no_run
use volcanoplot::{Context, ImageFormat, SaveOptions, SaveVariant};

fn main() -> volcanoplot::Result<()> {
    let ctx = Context::new(1200, 800)?;
    let fig = ctx.figure()?;
    // ... add plots ...

    let files = fig.savefig_variants(
        &[
            SaveVariant::file("plot.png").with_scale(1.0),
            SaveVariant::file("preview.jpg")
                .with_size(Some(640), None)
                .with_quality(85),
        ],
        Some(&SaveOptions {
            tight: true,
            metadata: vec![("Author".into(), "VolcanoPlot".into())],
            ..SaveOptions::default()
        }),
    )?;
    assert!(files.iter().all(|result| result.success));

    let memory = fig.savefig_variants_memory(
        &[SaveVariant::memory_labeled("plot.webp")
            .with_format(ImageFormat::Webp)
            .with_scale(0.5)],
        None,
    )?;
    assert!(memory[0].data.is_some());
    Ok(())
}
```

`VariantResult` reports `success`, dimensions, byte count, GPU usage, path or
label, optional error, and `data` for memory variants. Per-variant failures do
not necessarily make the method return `Err`; inspect `success` and `error`.
`ImageFormat::Pgf` is supported by `savefig` but has no variant encoder, so a
PGF variant reports a per-variant failure.

## Host-span compute API map

Host-span methods accept ordinary Rust slices. Depending on
`ComputeBackend`, they run on GPU or use VolcanoPlot's CPU reference
implementation. Staging cost is included in the operation; for multi-kernel
pipelines prefer device-resident buffers.

| Safe Rust API | Semantics |
|---|---|
| `median5(input, output)` | 5-point median despike, reflected edges, NaN sorts last |
| `range_op(input, output, lo, hi, RangeMode)` | blank out-of-range values to NaN or clamp them |
| `reduce_f32/f64(input)` | non-NaN count/sum/min/max |
| `scan_u32/f64(input, output)` | inclusive prefix scan |
| `compact_f32/f64(mask, cols_in, cols_out)` | structure-of-arrays row compaction, returns kept count |
| `searchsorted_f64(xs, queries, SearchSide)` | sorted insertion indices, left/right semantics |
| `nearest_f64(xs, queries)` | nearest sorted-key indices; exact ties choose the even index |
| `Context::crc64(bytes)` | CRC-64/XZ, host-side |
| `lm_fit(LmFitInput)` | batched Levenberg-Marquardt curve fitting |
| `bucket_stats_f64(xs, values, edges)` | per-bucket count/sum/min/max |

Compute offload policy:

```rust,no_run
use volcanoplot::{ComputeBackend, Context};

let ctx = Context::new(64, 64)?;
println!("GPU compute: {}", ctx.compute_available()?);
let previous = ctx.set_compute_backend(ComputeBackend::Cpu)?;
println!("previous backend: {previous:?}");
# Ok::<(), volcanoplot::Error>(())
```

`ComputeBackend::Auto` is the default. `Gpu` disables CPU fallback. `Cpu`
forces reference CPU execution for operations that have one.

## Device-resident compute

`DeviceBuffer` is an untyped byte buffer. Typed helpers are available for the
primitive layouts used by the C ABI:

- `write_f32s/read_f32s`
- `write_f64s/read_f64s`
- `write_u32s/read_u32s`
- `write_i32s/read_i32s`
- `write_bytes/read_bytes`

All offsets are **byte offsets**. Operations validate context identity and
buffer capacity before calling native code.

```rust,no_run
use volcanoplot::Context;

let ctx = Context::new(64, 64)?;
let values = [1.0_f64, 2.0, 3.0, 4.0];
let src = ctx.device_buffer(values.len() * 8, true)?;
let dst = ctx.device_buffer(values.len() * 8, true)?;
src.write_f64s(0, &values)?;
ctx.cop_scan_f64(&src, &dst, values.len())?;
assert_eq!(dst.read_f64s(0, values.len())?, vec![1.0, 3.0, 6.0, 10.0]);
# Ok::<(), volcanoplot::Error>(())
```

### Device operation map

| Safe Rust API | Semantics |
|---|---|
| `cop_median5` | device f32 median-5 |
| `cop_range` | device f32 blank/clamp |
| `cop_reduce_f32/f64` | device non-NaN reduction |
| `cop_scan_u32/f64` | device inclusive scan; scan explicitly supports in-place src/dst aliasing |
| `cop_compact_offsets` | phase 1, allocates `(n+1)` u32 exclusive offsets |
| `cop_compact_apply_f32/f64` | phase 2, gather one column by mask/offsets |
| `cop_searchsorted_f64` | device sorted insertion search |
| `cop_nearest_f64` | device nearest-key search |
| `cop_radix_sort_f64` | stable LSD radix sort of f64 keys + u32 payloads |
| `cop_dedup_keep_last` | mark max-payload row of each equal-key run after sorting |
| `cop_lm_fit(DeviceLmFitInput)` | fully device-resident batched LM fit, GPU-only |
| `cop_bucket_stats_f64` | fully device-resident bucketed statistics, GPU-only |

Device operations do not use the CPU fallback. fp64 operations can fail on
hardware without the required fp64 features; device bucket statistics can
additionally fail without fp64 atomics. Check errors rather than assuming
`compute_available()` implies every optional feature.

## Batched LM fit layout

Use `LmFitInput` for host arrays:

```rust,no_run
use volcanoplot::{Context, LmFitInput, LmModel};

let ctx = Context::new(64, 64)?;
let fit = ctx.lm_fit(LmFitInput {
    xs: &[0.0, 1.0, 2.0, 3.0],
    ys: &[1.0, 3.0, 5.0, 7.0],
    weights: &[1.0, 1.0, 1.0, 1.0],
    point_offsets: &[0, 4],
    models: &[LmModel::Linear],
    initial_params: &[0.0, 0.0, 0.0, 0.0, 0.0],
    lower_bounds: &[-100.0, -100.0, -1.0, -1.0, -1.0],
    upper_bounds: &[100.0, 100.0, 1.0, 1.0, 1.0],
    max_iter: 100,
})?;
assert!(fit.costs[0] < 1e-12);
# Ok::<(), volcanoplot::Error>(())
```

Curve `c` uses flattened points `point_offsets[c]..point_offsets[c+1]`.
Parameter arrays always contain five padded slots per curve. Model IDs:

| Model | Live parameters |
|---|---|
| `AnchoredStretchedExp` | `tau,beta` |
| `AnchoredStretchedExpBiexp` | `tau,beta,amp,tau_fast,tau_gap` |
| `AnchoredStretchedExpRing` | `tau,beta,amp,tau_ring` |
| `ExpOffset` | `offset,amp,tau` |
| `BiexpOffset` | `offset,a1,t1,a2,t2` |
| `StretchedOffset` | `offset,amp,tau,beta` |
| `GaussianBump` | `offset,amp,mu,sigma` |
| `Linear` | `offset,slope` |

See `docs/COMPUTE.md` for exact model equations and performance guidance.

## Testing

```bash
cd rust/volcanoplot
cargo fmt -- --check
cargo clippy --all-targets -- -D warnings
cargo test
```

The integration tests exercise the real native library and cover plotting,
PNG/RGBA output, generic and multi-variant image export, validation errors,
every host-span operation, device buffers,
device scan/reduce/median/range/compaction/search/sort/dedup/LM-fit, and
bucket statistics. Hardware without fp64 atomics may skip only the
device-resident bucket-stat assertions; the host CPU fallback remains covered.

## Raw FFI escape hatch

`volcanoplot::sys` exposes the complete raw C declarations. Prefer the safe
API. Raw calls are `unsafe` and require manually upholding:

- pointer validity and element counts;
- context/figure/buffer destruction order;
- one-context-per-thread rules;
- ownership of buffers returned by `vp_render_rgba`;
- ownership of result arrays returned by `vp_savefig_variants[_memory]`
  (`vp_variant_results_destroy`);
- exact byte layouts and endianness of device buffers.

## Crate documentation

Build the full rustdoc locally:

```bash
cd rust/volcanoplot
cargo doc --no-deps --open
```

The rustdoc is part of the API contract: every public type, method, field,
and module is documented, including safety/lifetime semantics and hardware
fallback behavior.

# C ABI (`libvolcanocapi`)

VolcanoPlot ships a stable C ABI for headless rendering so non-C++
consumers — Rust binaries, C programs, Go cgo — can use the same
rendering stack as the pybind11 Python module without duplicating a
GPU stack. The ABI wraps the C++ implementation; nothing is reimplemented.

## Building

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4          # produces build/src/capi/libvolcanocapi.so
```

Requires the headless backend (`-DVOLCANO_BUILD_HEADLESS_BACKEND=ON`,
default) and a Vulkan-capable device/driver at runtime (lavapipe works
for CI/headless use).

## API surface (`include/volcano/capi.h`)

Versioned (`vp_api_version`), opaque handles, `vp_result` error codes,
`vp_last_error()` diagnostics:

| Call | Purpose |
|---|---|
| `vp_context_create(w, h)` | headless context (one Vulkan device + renderer) |
| `vp_figure_create()` | figure with one full-canvas axes |
| `vp_plot_line` / `vp_plot_scatter` | series from `float*` arrays |
| `vp_plot_line_d` | series from `double*` pairs; `x0` origin subtracted before the f32 cast (epoch-safe timestamps) |
| `vp_set_title/xlabel/ylabel/grid` | axes annotations |
| `vp_set_legend` / `vp_set_legend_loc` | legend on/off + placement; labeled plots (`label` arg) become entries |
| `vp_savefig_png(path)` | compatibility render + PNG encode to file |
| `vp_savefig(path, options)` | generic format/dpi/tight/metadata/color export; native vector formats supported |
| `vp_savefig_variants[_memory]` | one render, multiple raster file or in-memory variants |
| `vp_render_rgba(...)` | render + malloc'd RGBA8 buffer (`vp_free_buffer`) |
| `vp_autofmt_xdate` | rotate/aligned date tick labels and reserve bottom space |
| `vp_get_xticks` / `vp_get_yticks` | read located major tick positions |
| `vp_set_xticks` / `vp_set_yticks` | set fixed major tick positions |

Colors accept matplotlib-style strings (`"#RRGGBB"`, `"C0"`–`"C9"`,
CSS names); `NULL` selects the axes prop cycle.

## Missing data and tick readback

- `NaN` in `ys` or `xs` breaks a line into separate subpaths.
- `NaN` scatter points are skipped rather than drawn at the origin.
- Sorting and deduplicating `xs` is the caller's responsibility.
- `vp_get_xticks` and `vp_get_yticks` return major tick positions after layout.
  Pass `capacity = 0` with a valid `count_out` pointer to query the required
  count.

## Threading & processes

- One `vp_context` per rendering thread; contexts are not internally
  synchronized.
- Multiple processes may hold contexts concurrently — each gets its own
  device/framebuffers (watch VRAM on integrated GPUs).
- Destroy figures before their context; `vp_last_error` storage is
  valid until the next fallible call on that context.
- **Backend pooling:** `vp_context_destroy` does not tear down the
  Vulkan backend/renderer — the pair is returned to a bounded
  size-keyed pool (`VOLCANO_GPU_BUNDLE_POOL`, default 8, LRU) and the
  next `vp_context_create` of the same size reuses it, skipping ~1 s
  of device/target/pipeline init per figure. Pooled pairs share the
  process-wide `VkPipelineCache`, so pipeline creation is also cached
  across contexts. Each live *and* pooled pair holds GPU memory — size
  the pool (`VOLCANO_GPU_BUNDLE_POOL`) against the VRAM budget when
  running many worker processes.

## Rust

`rust/volcanoplot/` is the supported safe Rust API. It covers the complete
stable C ABI surface with ownership-encoded lifetimes, `Result`-based error
handling, image-export wrappers, typed device-buffer helpers, host-span
compute wrappers, device-resident compute wrappers, integration tests,
examples, and rustdoc.
See [Rust API](RUST.md) for the full guide.

```bash
cmake --build build -j4
cd rust/volcanoplot
cargo test
cargo run --example line
cargo run --example export
```

`examples/rust-capi/` is a minimal downstream-binary consumer of that crate.
It demonstrates the small downstream `build.rs` rpath snippet needed because
Cargo does not propagate dependency rpath flags into downstream executables:

```bash
cd examples/rust-capi
cargo run --release
```

Runtime needs the same system libraries as the C++ build (Vulkan loader,
shaderc, freetype, harfbuzz, libpng, libwebp) resolvable — they are
already dependencies of `libvolcanocapi.so`'s link interface.

## Scope notes

## Axes and per-axis API

The C ABI exposes an opaque `vp_axes` handle. `vp_figure_create()` creates
one default axes; `vp_figure_default_axes()` returns it. Existing
`vp_plot_*` and `vp_set_*` calls remain backward-compatible wrappers for the
default axes.

Create additional axes with `vp_axes_create()`, `vp_axes_create_fraction()`,
`vp_axes_create_subplot()`, or `vp_subplots_create(rows, cols, sharex,
sharey, ...)`. The grid/subplot array returned by `vp_subplots_create()` is
released with `vp_axes_array_destroy()`; axes themselves are owned by the
figure. `vp_axes_destroy()` removes an additional axes.

All per-axes plotting and configuration functions use `vp_axes_plot_*`,
`vp_axes_set_*`, and `vp_axes_*` names. This includes:

- twinned, secondary-linear, and inset axes
- x/y datetime axes and date formatters
- C tick formatter callbacks (`vp_tick_formatter_fn`)
- fixed ticks, locator parameters, tick parameters, minor ticks, and grid
- f64 limits/bounds, log/symlog/asinh/logit/mercator scales, inversion,
  margins, label/tick/spine positions, axis/frame visibility, and aspect

The data model and viewport are `float`-based. `vp_axes_set_xlim_d()` and
`vp_axes_set_ylim_d()` accept `double` input but reject values that cannot
be represented as finite `float`; use `vp_plot_line_d(..., x0)` to subtract
a large epoch origin before plotting epoch-scale data. Datetime axes expect
values in days since 1970-01-01 UTC.

Tick formatter callbacks receive `(value, user_data, buf, buf_len)` and must
write a NUL-terminated UTF-8 label. They run on the rendering thread and their
pointer/user data must remain valid until the axes/figure is destroyed or
`vp_axes_clear_tick_formatter()` replaces the formatter.

- **Compute kernels** (median/mask/reduction/scan/compact/searchsorted,
  radix sort + keep-last dedup, batched LM fit, bucketed f64 stats —
  issues #10–#12) are exposed: `vp_compute_*` span ops (host arrays
  with CPU fallback), `vp_cbuf_*` device buffers, and `vp_cop_*`
  device-resident ops. `vp_compute_lm_fit` fits `nc` curves in one
  dispatch (model registry 0–7, params padded to 5; see
  `docs/COMPUTE.md`). `vp_compute_bucket_stats_f64` produces per-bucket
  {count,sum,min,max} and needs fp64 SSBO atomics on the device.
  See `docs/COMPUTE.md`.
- Image export includes generic `vp_savefig` (format inferred from path,
  dpi/tight/transparent/metadata/colors, native vector formats) and
  `vp_savefig_variants[_memory]` for the shared single-render raster
  variant pipeline. PDF/SVG/EPS variant selectors produce raster-backed
  documents; PGF has no variant encoder — use `vp_savefig` for native
  vector output.
- The ABI also exposes styled line/scatter artists, fill-between and
  fill-betweenx bands, step/stairs, horizontal/vertical lines and spans,
  event plots, text/annotations, rectangles/polygons, legend options and
  explicit handles, errorbars, bars/barh, histograms, stems, tables,
  colorbars, face/edge colors, figure size/layout and super-labels,
  polar/geographic projections, categorical axes, style presets, and
  property cycles. Use the `vp_*_style` structs for style parameters;
  every style struct has `struct_size` set to `sizeof(vp_<name>_style)`.
- Colormap functions: `vp_colormap_register`, `vp_colormap_names`,
  `vp_colormap_names_free`, and `vp_colormap_sample`. Names and returned
  strings follow UTF-8 and are caller-managed as documented.
- ABI additions use `vp_struct_validate(supplied_size, type_id)` for
  forward-compatible size checks. Known type IDs: 1 tick params,
  2 save options, 3 save variants, and 10–20 for the style structs.

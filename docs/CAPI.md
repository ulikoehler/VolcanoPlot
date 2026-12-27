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
| `vp_savefig_png(path)` | render + PNG encode to file |
| `vp_render_rgba(...)` | render + malloc'd RGBA8 buffer (`vp_free_buffer`) |

Colors accept matplotlib-style strings (`"#RRGGBB"`, `"C0"`–`"C9"`,
CSS names); `NULL` selects the axes prop cycle.

## Threading & processes

- One `vp_context` per rendering thread; contexts are not internally
  synchronized.
- Multiple processes may hold contexts concurrently — each gets its own
  device/framebuffers (watch VRAM on integrated GPUs).
- Destroy figures before their context; `vp_last_error` storage is
  valid until the next fallible call on that context.

## Rust

`examples/rust-capi/` is a minimal consumer: hand-written `extern "C"`
declarations (no bindgen needed for this small surface) and a
`build.rs` that links `libvolcanocapi`:

```bash
cmake --build build -j4
cd examples/rust-capi
VOLCANO_BUILD_DIR=$PWD/../../build/src/capi cargo run --release
```

Runtime needs the same system libraries as the C++ build (Vulkan loader,
shaderc, freetype, harfbuzz, libpng, libwebp) resolvable — they are
already dependencies of `libvolcanocapi.so`'s link interface.

## Scope notes

- **Compute kernels** (median/mask/reduction/scan/compact/searchsorted,
  radix sort + keep-last dedup, batched LM fit, bucketed f64 stats —
  issues #10–#12) are exposed: `vp_compute_*` span ops (host arrays
  with CPU fallback), `vp_cbuf_*` device buffers, and `vp_cop_*`
  device-resident ops. `vp_compute_lm_fit` fits `nc` curves in one
  dispatch (model registry 0–7, params padded to 5; see
  `docs/COMPUTE.md`). `vp_compute_bucket_stats_f64` produces per-bucket
  {count,sum,min,max} and needs fp64 SSBO atomics on the device.
  See `docs/COMPUTE.md`.
- Plot coverage starts with line/scatter; additional `vp_plot_*`
  entry points follow the pybind surface as needed.

# GPU Compute Kernels (`volcano_compute`)

`volcano_compute` is a native-first Vulkan compute layer for
data-parallel column transforms — the building block for batched
signal processing (despiking, blanking, compaction, scans, sorted-key
lookup) without leaving the GPU. It is **not** part of the web/wasm
build.

## Layout

```
include/volcano/compute/Context.hpp   compute::Context — device, kernel
                                      cache, dispatch, buffer helpers
include/volcano/compute/Ops.hpp       device-resident + span ops + cpu::
src/compute/Kernels.cpp               GLSL compute sources (runtime-compiled)
src/compute/Ops.cpp                   orchestration (multi-kernel ops)
src/compute/CpuOps.cpp                CPU reference implementations
```

## Usage models

### Span ops (host arrays, automatic fallback)

```cpp
auto& ctx = *compute::Context::shared();   // process-wide, may be null
float in[N], out[N];
compute::median5(ctx, in, out);            // GPU when possible, else CPU
```

Every span op internally decides per the offload policy:

| `Backend` | Behavior |
|---|---|
| `Auto` (default, or `$VOLCANO_COMPUTE` unset) | GPU when a device+kernel succeeds, CPU otherwise |
| `Gpu` | GPU only — returns `false` on failure, never falls back |
| `Cpu` | CPU reference always |

`$VOLCANO_COMPUTE=gpu|cpu|auto` sets the process default.

### Device-resident ops (columns stay on the GPU)

```cpp
auto buf = ctx.makeBuffer(bytes);            // Storage, device-local
compute::upload(ctx, buf, data);
compute::median5F32(ctx, buf, out, n);
compute::download(ctx, out, hostSpan);      // staging readback
```

This is the fast path for multi-kernel pipelines (#11 radix sort,
#12 batched least-squares build on it). Buffers are `core::Buffer`
(VMA); `BufferUsage::Storage` carries `TRANSFER_SRC` so device-local
outputs can be read back via `compute::download`.

## Ops

| Op | Signature (span level) | Semantics |
|---|---|---|
| `median5` | `(in f32[n], out f32[n])` | 5-point median despike; reflect edges; NaN sorts last |
| `rangeOp` | `(in, out, lo, hi, RangeMode)` | `Blank`: out-of-range→NaN; `Clamp`: clamp to [lo,hi]; NaN preserved |
| `reduce` | `(in f32/f64[n]) → ReduceResult` | non-NaN count/sum/min/max; empty → min=+inf, max=−inf |
| `scanU32`/`scanF64` | inclusive prefix scan | scan input may alias output |
| `compactF32/F64` | `(mask u32[n], colsIn, colsOut) → kept` | mask≠0 keeps the row; SoA columns compacted in one pass (one shared scan) |
| `compactOffsets`+`compactApplyF32/F64` | device-resident two-phase compaction | for pipelines that reuse offsets |
| `searchSorted` | `(xs f64 sorted, qs f64[m], side) → i32[m]` | side 0=left (first xs≥q), 1=right (first xs>q); result may be n |
| `nearest` | `(xs f64, qs f64[m]) → i32[m]` | nearest index; exact ties pick the even index; empty xs → −1 |
| `crc64` | `(bytes) → u64` | CRC-64/XZ, host-side (parallel CRC rejected — GF(2) combine cost exceeds benefit) |
| `radixSortF64` | device: `(keys f64[n], payloads u32[n])` in place | stable 8×8-bit LSD radix on order-preserving u64 keys; NaN orders by sign bit, −0.0 < +0.0; ~2.5× VRAM scratch |
| `dedupKeepLastF64` | device: sorted `(keys, payloads)` → `keepMask u32[n]` | keep-last dedup: marks the max-payload row of each equal-key run; NaN keys never group; pair with compact offsets/apply |
| `lmFitDepol` | `LmDepolInput` → `params[nc*5]`, `cost[nc]` | batched GPU Levenberg–Marquardt, one workgroup per curve, single dispatch; depol models 0=stretched_exp, 1=stretched_biexp, 2=stretched_ring (endpoint-anchored, params padded to 5); fp64 required |

Element counts must be `< 2^32`. All kernels are deterministic;
fp64 ops require `shaderFloat64` (checked via
`Context::fp64Supported()` — the kernels simply fail to build and
callers fall back otherwise).

## Bindings

- **C ABI** (`include/volcano/capi.h`): `vp_compute_*` span ops,
  `vp_cbuf_*` device buffers, `vp_cop_*` device-resident ops
  (incl. `vp_cop_radix_sort_f64`, `vp_cop_dedup_keep_last`),
  `vp_crc64`. See `docs/CAPI.md`.
- **Python**: `volcanoplot.compute` — `median5`, `range_op`,
  `reduce_f32/f64`, `scan_u32/f64`, `compact`, `searchsorted_f64`,
  `nearest_f64`, `radix_sort`, `dedup_keep_last`, `depol_fit`,
  `crc64`, `gpu_available`, `set_backend`.

## Performance notes

Span ops stage through host-visible buffers — fine for per-column
batches up to ~tens of millions of elements. For sustained pipelines
keep `core::Buffer`s device-resident and chain `*F32/F64` device ops;
that path has no per-call upload/download except explicit
`upload`/`download`.

### Measured (amdgpu APU, span ops, median of 3–5 reps)

| Op | n | GPU | CPU | Winner |
|---|---|---|---|---|
| median5 f32 | 1M | 9.9 ms | 40.8 ms | GPU 4× |
| median5 f32 | 20M | 118 ms | 641 ms | GPU 5.4× |
| range_op f32 | 20M | 64 ms | 28 ms | CPU (transfer-bound) |
| reduce f32 | 20M | 27.8 ms | 36.4 ms | GPU 1.3× |
| scan_u32 | 20M | 461 ms | 24 ms | CPU (multi-pass + staging) |
| searchsorted f64 | 1M q / 2M xs | 18 ms | 205 ms | GPU 11× |

Break-even is roughly: compute-heavy ops (median5, searchsorted with
many queries) win on GPU from ~0.5–1M elements; trivial element-wise
ops (range) and multi-pass scans lose at the span level because of
the staging round-trip — use device-resident buffers or
`set_backend("cpu")` there. These numbers are hardware-dependent;
`gpu_available()` plus a quick timing loop is the reliable check on
new hardware.

### `depol_fit` benchmark (amdgpu APU, 60 pts/curve, mixed models, end-to-end incl. staging)

| curves | GPU | CPU (same algorithm) | speedup |
|---|---|---|---|
| 100 | 240 ms | 302 ms | 1.3× |
| 500 | 194 ms | 1213 ms | 6.3× |
| 2000 | 756 ms | 5217 ms | 6.9× |

GPU wins clearly from ~500 curves on this hardware; below that the
single-dispatch latency floor dominates. Note the CPU column is the
serial `cpu::lmFitDepol` reference — a multicore `ProcessPool` shrinks
the margin roughly by core count, but `scipy.optimize.least_squares`
per-curve overhead is far heavier than the C++ LM loop, so GPU should
still win at NoxecoLog's thousands-of-curves scale.

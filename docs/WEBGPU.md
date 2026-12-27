# VolcanoPlot on the Web (WebGPU + WASM)

VolcanoPlot compiles to WebAssembly and renders in the browser through a
**WebGPU** interpreter, with a **Canvas2D** fallback when WebGPU is
unavailable. The same C++ plot classes emit an opaque **op stream**; a
thin TypeScript layer replays it.

## Architecture

```
JS API (web/src/volcano.ts)
   │  embind (_vp_*)
   ▼
C++ (wasm)  — Figure/Axes/IPlot unchanged; OpRenderers* turn each
   draw call into typed records instead of Vulkan commands
   │  VPOP frame bytes (arena-allocated, zero-copy into JS)
   ▼
web/src/interpreter.ts — creates GPU buffers/textures/pipelines,
   replays ops as render/compute passes
web/src/fallback.ts   — Canvas2DInterpreter, same op stream, CPU raster
web/src/svg.ts        — SvgExporter, vector export from the same stream
```

Key files:

- `src/web/OpStream.hpp/.cpp` — op record arena + frame serialization
- `src/web/OpPayloads.hpp` — every op's binary payload layout
- `src/web/OpRenderers*.cpp` — per-primitive emitters (shared with the
  Vulkan path via `IPlot`/renderer interfaces)
- `src/web/OpGpuServices.*` — buffer/texture/mailbox services the
  emitters call; lowers to op records, not GPU objects
- `src/web/bindings.cpp` — embind surface (`_vp_*`)
- `web/src/interpreter.ts` — WebGPU op interpreter (pipelines cached
  per shader variant)
- `web/src/shaders/*.wgsl` — WGSL ports of the Vulkan GLSL shaders
- `web/src/fallback.ts` — Canvas2D fallback incl. CPU 3D rasterizer and
  MSDF glyph evaluation
- `web/src/volcano.ts` — `VolcanoCanvas` public API

## The op stream (VPOP)

Each `render()` produces a self-describing byte stream: a sequence of
`{op: u32, payload...}` records. Payloads reference bulk data (vertex
buffers, arenas) by handle/offset so large arrays are uploaded once.
Records are **append-only within a frame** — a repaint (e.g. after lazy
glyph-atlas growth) appends a second subset; the interpreter replays
the whole frame. `finish()` must not consume records mid-frame.

Op codes ≥ 40 are compute/mailbox ops; unknown ops are skipped safely
by older interpreters. Compute results return through a **mailbox**
(`_vp_mailbox` 4-float channel + `_vp_mailboxDest/Done` bulk-bytes
channel) for autoscale, binning counts, KDE grids, etc.

## GPU offload

Plot classes choose CPU vs GPU work through the opt-in policy
`vp.setOffload({ key: 'cpu' | 'gpu' | 'auto' })` (`OffloadKey` union in
`volcano.ts`). GPU paths emit compute ops (FFT, contour marching
squares, binning atomics, depth sort, splatting, xcorr, ecdf, …) with
the CPU path retained as fallback. `auto` picks per dataset size.

## Text

Text is shaped/rasterized by glyb (FreeType + HarfBuzz) inside wasm and
uploaded as a glyph atlas texture; `DrawTextQuads` emits textured
triangles. Two atlas formats:

- **Gray R8** (default) — `fmt` code 0, coverage in `.r`.
- **MSDF RGBA** — opt-in via `vp.setMsdfText(true)` before first
  render (`fmt` code 3). The fragment shader takes `median(rgb) − 0.5`
  with `fwidth` AA — vector-crisp at any zoom. Costs a multi-second
  one-time msdfgen pass (~200 glyphs), cached to IndexedDB via an
  IDBFS mount at `/glyb-atlas-cache` (see below), so it is off by
  default. The Canvas2D fallback evaluates the same SDF per pixel in
  `msdfGlyph()`.

### Glyph-atlas IndexedDB cache

`createCanvas` mounts Emscripten's IDBFS at `/glyb-atlas-cache` and
`syncfs(true)`-populates it from IndexedDB **before** the first render
(awaited — the wasm glyph pass blocks the main thread, so an
un-awaited populate could never finish before the atlas it serves).
`GLYB_ATLAS_CACHE_DIR` points glyb's atlas save/load at the mount; on a
cold cache the atlas is generated once and flushed with
`syncfs(false)`, on warm cache `loadedFromDisk` skips msdfgen entirely
(~10 s → ~1 s on the msdf demo). Without IndexedDB (node, privacy
modes) the mount is skipped and atlases regenerate per session.

SVG export bypasses the atlas entirely: `GlyphOutlines`/`DrawTextGlyphs`
ops carry FreeType outline paths emitted when `setCollectGlyphRuns` is
enabled on the web text renderer.

## 3D

`DrawSurface` (depth-tested, `less-equal` — frames may paint the scene
twice at identical depth), `DrawSegs3D`/`DrawTris3D`/`DrawPoints3D`/
`DrawBoxes3D` (blended painter's-order, constant depth), `DrawGrid3D`,
and `DepthSort` (bitonic sort for transparent triangle ordering).
WebGPU NDC is **y-up** (unlike Vulkan's y-down) — shaders that port
Vulkan projection math must negate `cy`/`ny`; this was a real bug
fixed in `DrawSurface.wgsl`/`DrawGrid3D.wgsl`. The Canvas2D fallback
reimplements the same math in `fallback.ts` (verified pixel-parity
against the GPU path).

## Export

- `vp.toSvg()` — vector SVG from the op stream (`web/src/svg.ts`)
- `vp.capture()` — RGBA8 readback of the last frame (debug/tests)
- `vp.exportVideo({fps, frames|duration, onFrame, mimeType})` —
  WebM via `canvas.captureStream` + `MediaRecorder` (WebCodecs-free,
  works on both GPU and fallback canvases)

## Build

The wasm module builds through the emscripten toolchain
(`cmake/web.cmake`, target in `build-web/`); fonts are embedded via
`--preload-file` (`/fonts/*.ttf`). TypeScript bundles with esbuild;
`.wgsl` files import as `?raw` strings.

## Known phase-2 backlog

- **glyb-atlas → browser-font atlas**: replace embedded DejaVu + glyb
  atlas with `document.fonts`/Canvas-measured metrics to cut wasm size.
- **wasm64 / subgroups**: larger heaps and subgroup ops for future
  scaling; requires toolchain + feature-detection work.

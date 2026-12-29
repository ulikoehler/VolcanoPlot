//! # volcanoplot
//!
//! Safe, fully documented Rust bindings for the **VolcanoPlot** Vulkan
//! plotting and compute library.
//!
//! The crate wraps the stable C ABI exported by `libvolcanocapi`. Nothing is
//! reimplemented in Rust: rendering, GPU kernels, CPU fallbacks, image
//! encoding, and error diagnostics all execute in the same native VolcanoPlot
//! implementation used by the C++ and Python APIs.
//!
//! ## What the API covers
//!
//! - headless line/scatter rendering
//! - generic image export plus single-render multi-variant file/memory export
//! - headless rendering into owned RGBA8 buffers
//! - titles, axis labels, grid, legends, and manual axis limits
//! - host-array compute operations (`median5`, range transform, reductions,
//!   scans, compaction, sorted/nearest lookup, batched LM fitting, bucketed
//!   statistics, CRC-64)
//! - device-resident buffers and device-resident compute operations for
//!   multi-kernel GPU pipelines
//! - native error propagation and ABI version querying
//!
//! ## Building and linking
//!
//! Build the native library first:
//!
//! ```bash
//! cmake -B build -DCMAKE_BUILD_TYPE=Release
//! cmake --build build -j4
//! ```
//!
//! In a normal VolcanoPlot checkout the crate finds
//! `build/src/capi/libvolcanocapi.so` automatically. Otherwise set one of:
//!
//! - `VOLCANO_CAPI_DIR` — exact directory containing `libvolcanocapi.so`
//! - `VOLCANO_BUILD_DIR` — either the CMake build root or its `src/capi`
//!   subdirectory
//!
//! On Linux an rpath is added to binaries, tests, and examples built by this
//! crate itself. Cargo does not propagate dependency rpath flags into
//! downstream executables; a downstream binary therefore needs either an
//! installed system library, `LD_LIBRARY_PATH`, or the small downstream
//! `build.rs` rpath snippet documented in `docs/RUST.md` and demonstrated in
//! `examples/rust-capi/build.rs`. Set `VOLCANOPLOT_NO_RPATH=1` before building
//! this crate when producing redistributable binaries that should use the
//! system library path instead.
//!
//! ## Threading and lifetimes
//!
//! VolcanoPlot contexts are thread-confined by design. The supported parallel
//! model is **one [`Context`] per rendering/compute thread**. [`Context`] may
//! be moved to its worker thread, but it is intentionally not `Sync`.
//!
//! Rust lifetimes encode the native ownership order:
//!
//! ```text
//! Context
//! ├── Figure<'ctx>
//! └── DeviceBuffer<'ctx>
//! ```
//!
//! Safe code therefore cannot destroy a context while one of its figures or
//! device buffers still exists.
//!
//! ## Quick plotting example
//!
//! ```no_run
//! use volcanoplot::Context;
//!
//! let ctx = Context::new(800, 600)?;
//! let fig = ctx.figure()?;
//!
//! let xs: Vec<f32> = (0..512).map(|i| i as f32 / 511.0).collect();
//! let ys: Vec<f32> = xs.iter().map(|x| (x * 6.2831853).sin()).collect();
//!
//! fig.plot_line(&xs, &ys, Some("#2060c0"))?;
//! fig.set_title(Some("Rust + Vulkan"))?;
//! fig.set_xlabel(Some("t"))?;
//! fig.set_ylabel(Some("sin(2πt)"))?;
//! fig.set_grid(true)?;
//! fig.savefig_png("/tmp/volcanoplot-rust.png")?;
//! # Ok::<(), volcanoplot::Error>(())
//! ```
//!
//! ## Host compute example
//!
//! ```no_run
//! use volcanoplot::Context;
//!
//! let ctx = Context::new(64, 64)?;
//! let stats = ctx.bucket_stats_f64(
//!     &[0.1, 0.2, 1.2, 1.8],
//!     &[10.0, 20.0, 30.0, 40.0],
//!     &[0.0, 1.0, 2.0],
//! )?;
//! assert_eq!(stats.len(), 2);
//! # Ok::<(), volcanoplot::Error>(())
//! ```
//!
//! ## Device-resident compute example
//!
//! ```no_run
//! use volcanoplot::Context;
//!
//! let ctx = Context::new(64, 64)?;
//! let n = 4;
//! let src = ctx.device_buffer(n * 8, true)?;
//! let dst = ctx.device_buffer(n * 8, true)?;
//! src.write_f64s(0, &[1.0, 2.0, 3.0, 4.0])?;
//! ctx.cop_scan_f64(&src, &dst, n)?;
//! assert_eq!(dst.read_f64s(0, n)?, vec![1.0, 3.0, 6.0, 10.0]);
//! # Ok::<(), volcanoplot::Error>(())
//! ```
//!
//! Device-resident operations require usable GPU compute. Host-span compute
//! operations follow the configured [`ComputeBackend`] policy and may use the
//! native CPU reference implementation in automatic mode.
//!
//! ## Error handling
//!
//! All fallible safe methods return [`Result<T>`]. Rust-side contract
//! violations use [`Error::InvalidInput`]; native `vp_result` codes map to the
//! other [`Error`] variants and include the context's native diagnostic string
//! when VolcanoPlot provides one.
//!
//! ## Raw FFI escape hatch
//!
//! The complete raw declarations are available in [`sys`]. They are public so
//! downstream projects can build specialized abstractions over the same ABI,
//! but the safe wrappers should be preferred. Raw calls are `unsafe` and must
//! uphold the pointer, lifetime, threading, and destruction-order contract in
//! `include/volcano/capi.h`.

#![forbid(unsafe_op_in_unsafe_fn)]
#![allow(missing_docs)]
#![warn(rustdoc::missing_crate_level_docs)]

pub mod sys;

mod compute;
mod context;
mod device;
mod error;
mod export;
mod ffiutil;

pub use compute::{
    BucketStats, DeviceLmFitInput, LmFitInput, LmFitResult, LmModel, RangeMode, ReduceStats,
    SearchSide,
};
pub use context::{
    api_version, Axis, Axes, ComputeBackend, Context, Figure, LegendOptions, LineStyle,
    MarkerStyle, PatchStyle, RgbaImage, ScatterStyle, SpanStyle, Subplots, TextStyle,
    TickFormatterHandle, TickWhich,
};
pub use device::DeviceBuffer;
pub use error::{Error, Result};
pub use export::{
    ImageFormat, ResizeFilter, SaveOptions, SaveVariant, VariantBackend, VariantResult,
};

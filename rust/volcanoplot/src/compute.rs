//! Safe wrappers for VolcanoPlot's host-span and device-resident compute API.
//!
//! The methods are implemented on [`Context`] because the C ABI keeps compute
//! offload state and diagnostics on the rendering context. Host-span methods
//! copy input/output arrays across the API boundary. Device methods operate on
//! [`DeviceBuffer`]s and therefore avoid repeated staging for multi-kernel
//! pipelines.

use std::ptr;

use crate::context::Context;
use crate::device::DeviceBuffer;
use crate::error::{Error, Result};
use crate::ffiutil::{check_rc, validate_len_u32, validate_nonempty_len_u32, validate_same_len};
use crate::sys;

/// Behavior of the range transform for values outside `[lo, hi]`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum RangeMode {
    /// Replace out-of-range values with NaN. NaN input is preserved.
    Blank,
    /// Clamp out-of-range values to the nearest boundary. NaN input is preserved.
    Clamp,
}

impl RangeMode {
    fn as_raw(self) -> i32 {
        match self {
            Self::Blank => 0,
            Self::Clamp => 1,
        }
    }
}

/// Search insertion side for [`Context::searchsorted_f64`].
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum SearchSide {
    /// First index `i` with `xs[i] >= q` (like `side="left"` in NumPy).
    Left,
    /// First index `i` with `xs[i] > q` (like `side="right"` in NumPy).
    Right,
}

impl SearchSide {
    fn as_raw(self) -> i32 {
        match self {
            Self::Left => 0,
            Self::Right => 1,
        }
    }
}

/// Non-NaN reduction result.
///
/// `count` is represented as `f64` because that is the stable C ABI layout.
/// For valid element counts (`< 2^32`) it is an exact integer. When no finite
/// non-NaN values exist, `min` is `+inf` and `max` is `-inf`.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct ReduceStats {
    /// Number of non-NaN input elements.
    pub count: f64,
    /// Sum of non-NaN input elements.
    pub sum: f64,
    /// Minimum non-NaN input element, or `+inf` when count is zero.
    pub min: f64,
    /// Maximum non-NaN input element, or `-inf` when count is zero.
    pub max: f64,
}

/// Per-bucket statistics in array-of-structs form.
///
/// Bucket `i` covers `[edges[i], edges[i+1])` in
/// [`Context::bucket_stats_f64`]. Empty buckets have `count = 0`,
/// `min = +inf`, and `max = -inf`.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct BucketStats {
    /// Number of samples falling into the bucket.
    pub count: f64,
    /// Sum of values falling into the bucket.
    pub sum: f64,
    /// Minimum value in the bucket, or `+inf` for an empty bucket.
    pub min: f64,
    /// Maximum value in the bucket, or `-inf` for an empty bucket.
    pub max: f64,
}

/// LM model identifiers understood by the batched curve-fit kernel.
///
/// Every model has up to five parameter slots. Unused trailing slots are
/// padding in the input and output arrays. Models 0–2 are endpoint-anchored:
/// `y0`, `yend`, and duration are derived from the curve endpoints. Models
/// 3–7 predict `y` directly from raw `x`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
#[repr(u32)]
pub enum LmModel {
    /// `p=[tau,beta]`: stretched exponential between endpoints.
    AnchoredStretchedExp = 0,
    /// `p=[tau,beta,amp,tau_fast,tau_gap]`: anchored stretched exponential
    /// plus an anchored biexponential transient.
    AnchoredStretchedExpBiexp = 1,
    /// `p=[tau,beta,amp,tau_ring]`: anchored stretched exponential plus a
    /// damped ring transient.
    AnchoredStretchedExpRing = 2,
    /// `p=[offset,amp,tau]`: `offset + amp * exp(-t/tau)`.
    ExpOffset = 3,
    /// `p=[offset,a1,t1,a2,t2]`: sum of two exponentials plus offset.
    BiexpOffset = 4,
    /// `p=[offset,amp,tau,beta]`: stretched exponential plus offset.
    StretchedOffset = 5,
    /// `p=[offset,amp,mu,sigma]`: Gaussian bump plus offset.
    GaussianBump = 6,
    /// `p=[offset,slope]`: linear model.
    Linear = 7,
}

impl LmModel {
    fn as_raw(self) -> u32 {
        self as u32
    }
}

/// Result of a batched Levenberg-Marquardt fit.
#[derive(Debug, Clone, PartialEq)]
pub struct LmFitResult {
    /// Flattened parameter array with five slots per curve.
    ///
    /// Use only the live parameter count of the corresponding [`LmModel`];
    /// trailing slots are ABI padding.
    pub params: Vec<f64>,
    /// One final squared-cost value per curve.
    pub costs: Vec<f64>,
}

impl LmFitResult {
    /// Borrow the five padded parameter slots of curve `curve`.
    ///
    /// Returns `None` when `curve` is outside the batch.
    pub fn params_for(&self, curve: usize) -> Option<&[f64]> {
        self.params.get(curve * 5..curve * 5 + 5)
    }
}

/// Input layout for [`Context::lm_fit`].
///
/// The flattened point arrays describe `models.len()` independent curves.
/// Curve `c` uses points
/// `point_offsets[c]..point_offsets[c + 1]`. Parameter-related arrays have
/// exactly five padded slots per curve; use only the live parameter count of
/// the corresponding [`LmModel`].
///
/// All arrays are borrowed only for the synchronous native call.
#[derive(Debug, Clone, Copy)]
pub struct LmFitInput<'a> {
    /// Flattened x coordinates of all points.
    pub xs: &'a [f64],
    /// Flattened y values, same length as `xs`.
    pub ys: &'a [f64],
    /// Flattened nonnegative point weights, same length as `xs`.
    pub weights: &'a [f64],
    /// Prefix offsets into the flattened point arrays with
    /// `models.len() + 1` entries. The first entry must be zero and entries
    /// must be nondecreasing.
    pub point_offsets: &'a [u32],
    /// One model identifier per fitted curve.
    pub models: &'a [LmModel],
    /// Initial parameter values, five padded slots per curve.
    pub initial_params: &'a [f64],
    /// Lower parameter bounds, five padded slots per curve.
    pub lower_bounds: &'a [f64],
    /// Upper parameter bounds, five padded slots per curve.
    pub upper_bounds: &'a [f64],
    /// Maximum Levenberg-Marquardt iterations per curve.
    pub max_iter: u32,
}

/// Input/output buffer layout for [`Context::cop_lm_fit`].
///
/// The device buffers have the same logical element layouts as the slices in
/// [`LmFitInput`]. Unlike the host-span operation, this entry point is
/// GPU-only and does not fall back to CPU.
#[derive(Debug, Clone, Copy)]
pub struct DeviceLmFitInput<'a, 'ctx> {
    /// `npts` f64 x coordinates.
    pub xs: &'a DeviceBuffer<'ctx>,
    /// Number of flattened points in `xs`, `ys`, and `weights`.
    pub npts: usize,
    /// `npts` f64 y values.
    pub ys: &'a DeviceBuffer<'ctx>,
    /// `npts` f64 weights.
    pub weights: &'a DeviceBuffer<'ctx>,
    /// `nc + 1` u32 prefix offsets.
    pub point_offsets: &'a DeviceBuffer<'ctx>,
    /// `nc` u32 model identifiers.
    pub model: &'a DeviceBuffer<'ctx>,
    /// `nc * 5` f64 initial parameters.
    pub initial_params: &'a DeviceBuffer<'ctx>,
    /// `nc * 5` f64 lower bounds.
    pub lower_bounds: &'a DeviceBuffer<'ctx>,
    /// `nc * 5` f64 upper bounds.
    pub upper_bounds: &'a DeviceBuffer<'ctx>,
    /// Number of fitted curves.
    pub nc: usize,
    /// Maximum Levenberg-Marquardt iterations per curve.
    pub max_iter: u32,
    /// Output buffer with room for `nc * 5` f64 parameter slots.
    pub params_out: &'a DeviceBuffer<'ctx>,
    /// Output buffer with room for `nc` f64 costs.
    pub cost_out: &'a DeviceBuffer<'ctx>,
}

impl Context {
    /// Apply the 5-point median despike filter to f32 host data.
    ///
    /// Edges use reflected values and NaN sorts last in each median window.
    /// `input` and `output` must have the same nonzero length. Output may not
    /// be the same Rust slice as input because safe Rust does not permit the
    /// required aliasing; copy first if in-place semantics are desired.
    pub fn median5(&self, input: &[f32], output: &mut [f32]) -> Result<()> {
        validate_nonempty_len_u32(input.len(), "input")?;
        validate_same_len(input.len(), output.len(), "input", "output")?;
        // SAFETY: both slices are valid for n elements for the duration of the call.
        let rc = unsafe {
            sys::vp_compute_median5(self.ptr, input.as_ptr(), output.as_mut_ptr(), input.len())
        };
        check_rc(rc, self.ptr, "median5")
    }

    /// Blank or clamp f32 values outside `[lo, hi]`.
    ///
    /// NaN input remains NaN in both modes.
    pub fn range_op(
        &self,
        input: &[f32],
        output: &mut [f32],
        lo: f32,
        hi: f32,
        mode: RangeMode,
    ) -> Result<()> {
        validate_nonempty_len_u32(input.len(), "input")?;
        validate_same_len(input.len(), output.len(), "input", "output")?;
        // SAFETY: both slices are valid for n elements for the duration of the call.
        let rc = unsafe {
            sys::vp_compute_range(
                self.ptr,
                input.as_ptr(),
                output.as_mut_ptr(),
                input.len(),
                lo,
                hi,
                mode.as_raw(),
            )
        };
        check_rc(rc, self.ptr, "range operation")
    }

    /// Reduce f32 host data to non-NaN count/sum/min/max.
    ///
    /// Empty input is valid and reports `count=0`, `min=+inf`, `max=-inf`.
    pub fn reduce_f32(&self, input: &[f32]) -> Result<ReduceStats> {
        validate_len_u32(input.len(), "input")?;
        let mut out = ReduceStats {
            count: 0.0,
            sum: 0.0,
            min: 0.0,
            max: 0.0,
        };
        // SAFETY: input is valid for n elements; output scalars are valid locals.
        let rc = unsafe {
            sys::vp_compute_reduce_f32(
                self.ptr,
                input.as_ptr(),
                input.len(),
                &mut out.count,
                &mut out.sum,
                &mut out.min,
                &mut out.max,
            )
        };
        check_rc(rc, self.ptr, "reduce f32")?;
        Ok(out)
    }

    /// Reduce f64 host data to non-NaN count/sum/min/max.
    ///
    /// Empty input is valid and reports `count=0`, `min=+inf`, `max=-inf`.
    pub fn reduce_f64(&self, input: &[f64]) -> Result<ReduceStats> {
        validate_len_u32(input.len(), "input")?;
        let mut out = ReduceStats {
            count: 0.0,
            sum: 0.0,
            min: 0.0,
            max: 0.0,
        };
        // SAFETY: input is valid for n elements; output scalars are valid locals.
        let rc = unsafe {
            sys::vp_compute_reduce_f64(
                self.ptr,
                input.as_ptr(),
                input.len(),
                &mut out.count,
                &mut out.sum,
                &mut out.min,
                &mut out.max,
            )
        };
        check_rc(rc, self.ptr, "reduce f64")?;
        Ok(out)
    }

    /// Compute an inclusive prefix scan over u32 host data.
    pub fn scan_u32(&self, input: &[u32], output: &mut [u32]) -> Result<()> {
        validate_nonempty_len_u32(input.len(), "input")?;
        validate_same_len(input.len(), output.len(), "input", "output")?;
        // SAFETY: both slices are valid for n elements for the duration of the call.
        let rc = unsafe {
            sys::vp_compute_scan_u32(self.ptr, input.as_ptr(), output.as_mut_ptr(), input.len())
        };
        check_rc(rc, self.ptr, "scan u32")
    }

    /// Compute an inclusive prefix scan over f64 host data.
    pub fn scan_f64(&self, input: &[f64], output: &mut [f64]) -> Result<()> {
        validate_nonempty_len_u32(input.len(), "input")?;
        validate_same_len(input.len(), output.len(), "input", "output")?;
        // SAFETY: both slices are valid for n elements for the duration of the call.
        let rc = unsafe {
            sys::vp_compute_scan_f64(self.ptr, input.as_ptr(), output.as_mut_ptr(), input.len())
        };
        check_rc(rc, self.ptr, "scan f64")
    }

    /// Compact structure-of-arrays f32 columns by a row mask.
    ///
    /// Rows with `mask[i] != 0` are kept. All input and output columns must
    /// have at least `mask.len()` elements. Only the first `kept` elements of
    /// each output column are written; the return value is that `kept` count.
    /// Inputs and outputs may share backing storage only when the caller has
    /// arranged non-overlapping disjoint slices through safe Rust.
    pub fn compact_f32(
        &self,
        mask: &[u32],
        cols_in: &[&[f32]],
        cols_out: &mut [&mut [f32]],
    ) -> Result<usize> {
        validate_nonempty_len_u32(mask.len(), "mask")?;
        validate_same_len(cols_in.len(), cols_out.len(), "cols_in", "cols_out")?;
        if cols_in.is_empty() {
            return Err(Error::invalid_input("at least one column is required"));
        }
        for (index, col) in cols_in.iter().enumerate() {
            if col.len() < mask.len() {
                return Err(Error::invalid_input(format!(
                    "input column {index} has {} elements, fewer than mask length {}",
                    col.len(),
                    mask.len()
                )));
            }
        }
        for (index, col) in cols_out.iter().enumerate() {
            if col.len() < mask.len() {
                return Err(Error::invalid_input(format!(
                    "output column {index} has {} elements, fewer than mask length {}",
                    col.len(),
                    mask.len()
                )));
            }
        }
        let in_ptrs: Vec<*const f32> = cols_in.iter().map(|col| col.as_ptr()).collect();
        let out_ptrs: Vec<*mut f32> = cols_out.iter_mut().map(|col| col.as_mut_ptr()).collect();
        let mut kept = 0_usize;
        // SAFETY: every pointer refers to at least mask.len() elements and all
        // pointer arrays are valid for ncols entries for the synchronous call.
        let rc = unsafe {
            sys::vp_compute_compact_f32(
                self.ptr,
                mask.as_ptr(),
                mask.len(),
                cols_in.len(),
                in_ptrs.as_ptr(),
                out_ptrs.as_ptr(),
                &mut kept,
            )
        };
        check_rc(rc, self.ptr, "compact f32 columns")?;
        Ok(kept)
    }

    /// Compact structure-of-arrays f64 columns by a row mask.
    ///
    /// This is the f64 equivalent of [`Context::compact_f32`].
    pub fn compact_f64(
        &self,
        mask: &[u32],
        cols_in: &[&[f64]],
        cols_out: &mut [&mut [f64]],
    ) -> Result<usize> {
        validate_nonempty_len_u32(mask.len(), "mask")?;
        validate_same_len(cols_in.len(), cols_out.len(), "cols_in", "cols_out")?;
        if cols_in.is_empty() {
            return Err(Error::invalid_input("at least one column is required"));
        }
        for (index, col) in cols_in.iter().enumerate() {
            if col.len() < mask.len() {
                return Err(Error::invalid_input(format!(
                    "input column {index} has {} elements, fewer than mask length {}",
                    col.len(),
                    mask.len()
                )));
            }
        }
        for (index, col) in cols_out.iter().enumerate() {
            if col.len() < mask.len() {
                return Err(Error::invalid_input(format!(
                    "output column {index} has {} elements, fewer than mask length {}",
                    col.len(),
                    mask.len()
                )));
            }
        }
        let in_ptrs: Vec<*const f64> = cols_in.iter().map(|col| col.as_ptr()).collect();
        let out_ptrs: Vec<*mut f64> = cols_out.iter_mut().map(|col| col.as_mut_ptr()).collect();
        let mut kept = 0_usize;
        // SAFETY: every pointer refers to at least mask.len() elements and all
        // pointer arrays are valid for ncols entries for the synchronous call.
        let rc = unsafe {
            sys::vp_compute_compact_f64(
                self.ptr,
                mask.as_ptr(),
                mask.len(),
                cols_in.len(),
                in_ptrs.as_ptr(),
                out_ptrs.as_ptr(),
                &mut kept,
            )
        };
        check_rc(rc, self.ptr, "compact f64 columns")?;
        Ok(kept)
    }

    /// Search sorted f64 keys for multiple query values.
    ///
    /// `xs` must be sorted ascending. The result has one index per query and
    /// may contain `xs.len()` as the insertion position. Empty query input is
    /// valid and returns an empty vector.
    pub fn searchsorted_f64(
        &self,
        xs: &[f64],
        queries: &[f64],
        side: SearchSide,
    ) -> Result<Vec<i32>> {
        validate_len_u32(xs.len(), "xs")?;
        validate_len_u32(queries.len(), "queries")?;
        let mut out = vec![0_i32; queries.len()];
        // SAFETY: slices are valid for their lengths; output has queries.len() elements.
        let rc = unsafe {
            sys::vp_compute_searchsorted_f64(
                self.ptr,
                xs.as_ptr(),
                xs.len(),
                queries.as_ptr(),
                queries.len(),
                side.as_raw(),
                out.as_mut_ptr(),
            )
        };
        check_rc(rc, self.ptr, "searchsorted f64")?;
        Ok(out)
    }

    /// Find the nearest sorted f64 key index for multiple query values.
    ///
    /// Exact ties choose the even index, matching the native kernel. Empty
    /// `xs` returns `-1` for every query. Empty query input is valid.
    pub fn nearest_f64(&self, xs: &[f64], queries: &[f64]) -> Result<Vec<i32>> {
        validate_len_u32(xs.len(), "xs")?;
        validate_len_u32(queries.len(), "queries")?;
        let mut out = vec![0_i32; queries.len()];
        // SAFETY: slices are valid for their lengths; output has queries.len() elements.
        let rc = unsafe {
            sys::vp_compute_nearest_f64(
                self.ptr,
                xs.as_ptr(),
                xs.len(),
                queries.as_ptr(),
                queries.len(),
                out.as_mut_ptr(),
            )
        };
        check_rc(rc, self.ptr, "nearest f64")?;
        Ok(out)
    }

    /// Compute CRC-64/XZ over host bytes.
    ///
    /// This checksum is implemented host-side inside VolcanoPlot. Chaining is
    /// not exposed by the stable C ABI.
    pub fn crc64(data: &[u8]) -> u64 {
        // SAFETY: data is valid for data.len() bytes; empty slices use a
        // possibly dangling but non-null pointer with byte count zero.
        unsafe { sys::vp_crc64(data.as_ptr().cast(), data.len()) }
    }

    /// Fit a batch of curves with VolcanoPlot's Levenberg-Marquardt kernel.
    ///
    /// # Input layout
    ///
    /// - `xs`, `ys`, and `ws` are flattened point arrays and must all have the
    ///   same nonzero length.
    /// - `point_offsets` is the prefix-offset array with `models.len() + 1`
    ///   entries. Curve `c` uses points `point_offsets[c]..point_offsets[c+1]`.
    /// - `initial_params`, `lower_bounds`, and `upper_bounds` each have five
    ///   padded slots per curve.
    /// - `max_iter` is passed directly to the native LM implementation.
    ///
    /// The returned [`LmFitResult::params`] has five padded slots per curve.
    ///
    /// fp64 support is required for the GPU path. Under [`crate::ComputeBackend::Auto`]
    /// the C++ implementation uses its CPU reference implementation when no
    /// suitable GPU path exists.
    pub fn lm_fit(&self, input: LmFitInput<'_>) -> Result<LmFitResult> {
        let LmFitInput {
            xs,
            ys,
            weights,
            point_offsets,
            models,
            initial_params,
            lower_bounds,
            upper_bounds,
            max_iter,
        } = input;
        validate_nonempty_len_u32(xs.len(), "xs")?;
        validate_same_len(xs.len(), ys.len(), "xs", "ys")?;
        validate_same_len(xs.len(), weights.len(), "xs", "weights")?;
        if models.is_empty() {
            return Err(Error::invalid_input("at least one LM curve is required"));
        }
        validate_len_u32(models.len(), "models")?;
        let nc = models.len();
        if point_offsets.len() != nc + 1 {
            return Err(Error::invalid_input(format!(
                "point_offsets must have nc+1={} entries, got {}",
                nc + 1,
                point_offsets.len()
            )));
        }
        if point_offsets.first().copied() != Some(0) {
            return Err(Error::invalid_input("point_offsets[0] must be zero"));
        }
        if point_offsets.windows(2).any(|w| w[0] > w[1]) {
            return Err(Error::invalid_input("point_offsets must be nondecreasing"));
        }
        if point_offsets.last().copied().map_or(0, |v| v as usize) > xs.len() {
            return Err(Error::invalid_input(format!(
                "last point offset {} exceeds xs length {}",
                point_offsets.last().copied().unwrap_or(0),
                xs.len()
            )));
        }
        for (name, values) in [
            ("initial_params", initial_params),
            ("lower_bounds", lower_bounds),
            ("upper_bounds", upper_bounds),
        ] {
            if values.len() != nc * 5 {
                return Err(Error::invalid_input(format!(
                    "{name} must have nc*5={} entries, got {}",
                    nc * 5,
                    values.len()
                )));
            }
        }
        let raw_models: Vec<u32> = models.iter().map(|model| model.as_raw()).collect();
        let mut params = vec![0.0_f64; nc * 5];
        let mut costs = vec![0.0_f64; nc];
        // SAFETY: all slices satisfy the documented C ABI sizes validated above;
        // output arrays are valid for nc*5 and nc elements respectively.
        let rc = unsafe {
            sys::vp_compute_lm_fit(
                self.ptr,
                xs.as_ptr(),
                xs.len(),
                ys.as_ptr(),
                weights.as_ptr(),
                point_offsets.as_ptr(),
                nc,
                raw_models.as_ptr(),
                initial_params.as_ptr(),
                lower_bounds.as_ptr(),
                upper_bounds.as_ptr(),
                max_iter,
                params.as_mut_ptr(),
                costs.as_mut_ptr(),
            )
        };
        check_rc(rc, self.ptr, "batched LM fit")?;
        Ok(LmFitResult { params, costs })
    }

    /// Compute per-bucket count/sum/min/max for `(x, value)` pairs.
    ///
    /// `edges` must contain at least two ascending boundaries. The number of
    /// buckets is `edges.len() - 1`; bucket `i` covers
    /// `[edges[i], edges[i+1])`. NaN x/values and out-of-range x coordinates
    /// are skipped. The returned vector has one [`BucketStats`] per bucket.
    ///
    /// This operation can use fp64 SSBO atomics on supporting GPUs and falls
    /// back to the CPU implementation in automatic mode.
    pub fn bucket_stats_f64(
        &self,
        xs: &[f64],
        values: &[f64],
        edges: &[f64],
    ) -> Result<Vec<BucketStats>> {
        validate_len_u32(xs.len(), "xs")?;
        validate_same_len(xs.len(), values.len(), "xs", "values")?;
        if edges.len() < 2 {
            return Err(Error::invalid_input(
                "edges must contain at least two boundaries",
            ));
        }
        validate_len_u32(edges.len() - 1, "bucket count")?;
        let buckets = edges.len() - 1;
        let mut raw = vec![0.0_f64; buckets * 4];
        // SAFETY: xs/values are valid for n, edges for m+1, and raw is a
        // contiguous f64 array of exactly the C ABI's m*4 layout.
        let rc = unsafe {
            sys::vp_compute_bucket_stats_f64(
                self.ptr,
                xs.as_ptr(),
                xs.len(),
                values.as_ptr(),
                edges.as_ptr(),
                buckets,
                raw.as_mut_ptr(),
            )
        };
        check_rc(rc, self.ptr, "bucket stats f64")?;
        Ok(raw
            .chunks_exact(4)
            .map(|v| BucketStats {
                count: v[0],
                sum: v[1],
                min: v[2],
                max: v[3],
            })
            .collect())
    }
}

fn ensure_buffer(
    ctx: &Context,
    buf: &DeviceBuffer<'_>,
    required_bytes: usize,
    role: &str,
) -> Result<()> {
    if !ptr::eq(buf.ctx, ctx) {
        return Err(Error::invalid_input(format!(
            "{role} buffer belongs to a different VolcanoPlot context"
        )));
    }
    if buf.capacity() < required_bytes {
        return Err(Error::invalid_input(format!(
            "{role} buffer capacity is {} bytes, but {required_bytes} bytes are required",
            buf.capacity()
        )));
    }
    Ok(())
}

fn ensure_distinct(a: &DeviceBuffer<'_>, b: &DeviceBuffer<'_>, operation: &str) -> Result<()> {
    if ptr::eq(a.ptr, b.ptr) {
        return Err(Error::invalid_input(format!(
            "{operation} requires distinct source and destination buffers"
        )));
    }
    Ok(())
}

fn validate_n(n: usize, argument: &str) -> Result<()> {
    validate_nonempty_len_u32(n, argument)
}

macro_rules! device_binary_op {
    ($(#[$meta:meta])* $name:ident, $raw:ident, $elem:ty, $op:literal) => {
        $(#[$meta])*
        pub fn $name(
            &self,
            src: &DeviceBuffer<'_>,
            dst: &DeviceBuffer<'_>,
            n: usize,
        ) -> Result<()> {
            validate_n(n, "n")?;
            let bytes = n.checked_mul(std::mem::size_of::<$elem>()).ok_or_else(|| {
                Error::invalid_input(concat!($op, " byte size overflows usize"))
            })?;
            ensure_buffer(self, src, bytes, "source")?;
            ensure_buffer(self, dst, bytes, "destination")?;
            ensure_distinct(src, dst, $op)?;
            // SAFETY: context/buffer ownership and capacities were validated.
            let rc = unsafe { sys::$raw(self.ptr, src.ptr, dst.ptr, n) };
            check_rc(rc, self.ptr, $op)
        }
    };
}

impl Context {
    device_binary_op!(
        /// Device-resident [`median5`](Context::median5) for f32 data.
        ///
        /// `src` and `dst` must each have at least `n * 4` bytes and must be
        /// distinct buffers. Requires GPU compute; there is no CPU fallback for
        /// device-resident operations.
        cop_median5,
        vp_cop_median5,
        f32,
        "device median5"
    );

    /// Device-resident inclusive scan for u32 data.
    ///
    /// `src` and `dst` must each have at least `n * 4` bytes. Unlike most
    /// device operations, the native scan explicitly permits `src` and `dst`
    /// to be the same buffer for in-place scans. Requires GPU compute.
    pub fn cop_scan_u32(
        &self,
        src: &DeviceBuffer<'_>,
        dst: &DeviceBuffer<'_>,
        n: usize,
    ) -> Result<()> {
        validate_n(n, "n")?;
        let bytes = n
            .checked_mul(4)
            .ok_or_else(|| Error::invalid_input("device scan u32 byte size overflows usize"))?;
        ensure_buffer(self, src, bytes, "source")?;
        ensure_buffer(self, dst, bytes, "destination")?;
        // SAFETY: context/buffer ownership and capacities were validated.
        let rc = unsafe { sys::vp_cop_scan_u32(self.ptr, src.ptr, dst.ptr, n) };
        check_rc(rc, self.ptr, "device scan u32")
    }

    /// Device-resident inclusive scan for f64 data.
    ///
    /// `src` and `dst` must each have at least `n * 8` bytes. The native scan
    /// explicitly permits in-place operation. Requires GPU compute with fp64
    /// support.
    pub fn cop_scan_f64(
        &self,
        src: &DeviceBuffer<'_>,
        dst: &DeviceBuffer<'_>,
        n: usize,
    ) -> Result<()> {
        validate_n(n, "n")?;
        let bytes = n
            .checked_mul(8)
            .ok_or_else(|| Error::invalid_input("device scan f64 byte size overflows usize"))?;
        ensure_buffer(self, src, bytes, "source")?;
        ensure_buffer(self, dst, bytes, "destination")?;
        // SAFETY: context/buffer ownership and capacities were validated.
        let rc = unsafe { sys::vp_cop_scan_f64(self.ptr, src.ptr, dst.ptr, n) };
        check_rc(rc, self.ptr, "device scan f64")
    }

    /// Device-resident range blank/clamp operation for f32 data.
    ///
    /// `src` and `dst` must each have at least `n * 4` bytes and must be
    /// distinct. Semantics match [`Context::range_op`]. Requires GPU compute.
    pub fn cop_range(
        &self,
        src: &DeviceBuffer<'_>,
        dst: &DeviceBuffer<'_>,
        n: usize,
        lo: f32,
        hi: f32,
        mode: RangeMode,
    ) -> Result<()> {
        validate_n(n, "n")?;
        let bytes = n
            .checked_mul(4)
            .ok_or_else(|| Error::invalid_input("device range byte size overflows usize"))?;
        ensure_buffer(self, src, bytes, "source")?;
        ensure_buffer(self, dst, bytes, "destination")?;
        ensure_distinct(src, dst, "device range operation")?;
        // SAFETY: context/buffer ownership and capacities were validated.
        let rc = unsafe { sys::vp_cop_range(self.ptr, src.ptr, dst.ptr, n, lo, hi, mode.as_raw()) };
        check_rc(rc, self.ptr, "device range operation")
    }

    /// Device-resident non-NaN reduction for f32 data.
    ///
    /// `src` must contain at least `n * 4` bytes. Requires GPU compute.
    pub fn cop_reduce_f32(&self, src: &DeviceBuffer<'_>, n: usize) -> Result<ReduceStats> {
        validate_n(n, "n")?;
        let bytes = n
            .checked_mul(4)
            .ok_or_else(|| Error::invalid_input("device reduce f32 byte size overflows usize"))?;
        ensure_buffer(self, src, bytes, "source")?;
        let mut out = ReduceStats {
            count: 0.0,
            sum: 0.0,
            min: 0.0,
            max: 0.0,
        };
        // SAFETY: context/buffer ownership and capacity were validated.
        let rc = unsafe {
            sys::vp_cop_reduce_f32(
                self.ptr,
                src.ptr,
                n,
                &mut out.count,
                &mut out.sum,
                &mut out.min,
                &mut out.max,
            )
        };
        check_rc(rc, self.ptr, "device reduce f32")?;
        Ok(out)
    }

    /// Device-resident non-NaN reduction for f64 data.
    ///
    /// `src` must contain at least `n * 8` bytes. Requires GPU compute with
    /// fp64 support.
    pub fn cop_reduce_f64(&self, src: &DeviceBuffer<'_>, n: usize) -> Result<ReduceStats> {
        validate_n(n, "n")?;
        let bytes = n
            .checked_mul(8)
            .ok_or_else(|| Error::invalid_input("device reduce f64 byte size overflows usize"))?;
        ensure_buffer(self, src, bytes, "source")?;
        let mut out = ReduceStats {
            count: 0.0,
            sum: 0.0,
            min: 0.0,
            max: 0.0,
        };
        // SAFETY: context/buffer ownership and capacity were validated.
        let rc = unsafe {
            sys::vp_cop_reduce_f64(
                self.ptr,
                src.ptr,
                n,
                &mut out.count,
                &mut out.sum,
                &mut out.min,
                &mut out.max,
            )
        };
        check_rc(rc, self.ptr, "device reduce f64")?;
        Ok(out)
    }

    /// Device compaction phase one: compute exclusive output offsets.
    ///
    /// `mask` must contain at least `n * 4` bytes. On success this returns a
    /// newly allocated device buffer of `(n + 1) * 4` bytes containing the
    /// compaction offsets. Pair it with [`Context::cop_compact_apply_f32`] or
    /// [`Context::cop_compact_apply_f64`]. Requires GPU compute.
    pub fn cop_compact_offsets<'ctx>(
        &'ctx self,
        mask: &DeviceBuffer<'ctx>,
        n: usize,
    ) -> Result<DeviceBuffer<'ctx>> {
        validate_n(n, "n")?;
        let bytes = n
            .checked_mul(4)
            .ok_or_else(|| Error::invalid_input("compact offsets byte size overflows usize"))?;
        ensure_buffer(self, mask, bytes, "mask")?;
        let mut out = ptr::null_mut();
        // SAFETY: context/buffer ownership and capacity were validated. On
        // success the returned buffer is owned by the DeviceBuffer wrapper.
        let rc = unsafe { sys::vp_cop_compact_offsets(self.ptr, mask.ptr, n, &mut out) };
        check_rc(rc, self.ptr, "device compact offsets")?;
        if out.is_null() {
            return Err(Error::NoMemory(
                "device compact offsets returned no output buffer".to_string(),
            ));
        }
        let capacity = (n + 1)
            .checked_mul(4)
            .ok_or_else(|| Error::invalid_input("compact offsets capacity overflows usize"))?;
        // SAFETY: non-null buffer pointer returned by the C API and owned here.
        Ok(unsafe { DeviceBuffer::from_raw_owned(self, out, capacity) })
    }

    /// Apply precomputed compaction offsets to one device-resident f32 column.
    ///
    /// `src` and `dst` must have at least `n * 4` bytes; `mask` must have at
    /// least `n * 4` bytes; `offsets` must have at least `(n + 1) * 4` bytes.
    /// Only compacted elements are written to `dst`. Requires GPU compute.
    pub fn cop_compact_apply_f32(
        &self,
        src: &DeviceBuffer<'_>,
        dst: &DeviceBuffer<'_>,
        mask: &DeviceBuffer<'_>,
        offsets: &DeviceBuffer<'_>,
        n: usize,
    ) -> Result<()> {
        validate_n(n, "n")?;
        let bytes = n
            .checked_mul(4)
            .ok_or_else(|| Error::invalid_input("compact apply f32 byte size overflows usize"))?;
        let offset_bytes = (n + 1)
            .checked_mul(4)
            .ok_or_else(|| Error::invalid_input("compact offsets byte size overflows usize"))?;
        ensure_buffer(self, src, bytes, "source")?;
        ensure_buffer(self, dst, bytes, "destination")?;
        ensure_buffer(self, mask, bytes, "mask")?;
        ensure_buffer(self, offsets, offset_bytes, "offsets")?;
        ensure_distinct(src, dst, "device compact apply f32")?;
        // SAFETY: context/buffer ownership and capacities were validated.
        let rc = unsafe {
            sys::vp_cop_compact_apply_f32(self.ptr, src.ptr, dst.ptr, mask.ptr, offsets.ptr, n)
        };
        check_rc(rc, self.ptr, "device compact apply f32")
    }

    /// Apply precomputed compaction offsets to one device-resident f64 column.
    ///
    /// `src` and `dst` must have at least `n * 8` bytes; `mask` and `offsets`
    /// use u32 elements as in [`Context::cop_compact_apply_f32`]. Requires GPU
    /// compute with fp64 support.
    pub fn cop_compact_apply_f64(
        &self,
        src: &DeviceBuffer<'_>,
        dst: &DeviceBuffer<'_>,
        mask: &DeviceBuffer<'_>,
        offsets: &DeviceBuffer<'_>,
        n: usize,
    ) -> Result<()> {
        validate_n(n, "n")?;
        let data_bytes = n
            .checked_mul(8)
            .ok_or_else(|| Error::invalid_input("compact apply f64 byte size overflows usize"))?;
        let mask_bytes = n
            .checked_mul(4)
            .ok_or_else(|| Error::invalid_input("compact mask byte size overflows usize"))?;
        let offset_bytes = (n + 1)
            .checked_mul(4)
            .ok_or_else(|| Error::invalid_input("compact offsets byte size overflows usize"))?;
        ensure_buffer(self, src, data_bytes, "source")?;
        ensure_buffer(self, dst, data_bytes, "destination")?;
        ensure_buffer(self, mask, mask_bytes, "mask")?;
        ensure_buffer(self, offsets, offset_bytes, "offsets")?;
        ensure_distinct(src, dst, "device compact apply f64")?;
        // SAFETY: context/buffer ownership and capacities were validated.
        let rc = unsafe {
            sys::vp_cop_compact_apply_f64(self.ptr, src.ptr, dst.ptr, mask.ptr, offsets.ptr, n)
        };
        check_rc(rc, self.ptr, "device compact apply f64")
    }

    /// Device-resident sorted search over f64 keys.
    ///
    /// - `xs`: `n` f64 sorted keys
    /// - `queries`: `m` f64 query values
    /// - `out_idx`: `m` i32 output indices
    ///
    /// Buffer capacities are validated accordingly. Requires GPU compute with
    /// fp64 support.
    pub fn cop_searchsorted_f64(
        &self,
        xs: &DeviceBuffer<'_>,
        n: usize,
        queries: &DeviceBuffer<'_>,
        m: usize,
        side: SearchSide,
        out_idx: &DeviceBuffer<'_>,
    ) -> Result<()> {
        validate_len_u32(n, "n")?;
        validate_nonempty_len_u32(m, "m")?;
        ensure_buffer(
            self,
            xs,
            n.checked_mul(8)
                .ok_or_else(|| Error::invalid_input("searchsorted xs byte size overflows usize"))?,
            "xs",
        )?;
        ensure_buffer(
            self,
            queries,
            m.checked_mul(8).ok_or_else(|| {
                Error::invalid_input("searchsorted query byte size overflows usize")
            })?,
            "queries",
        )?;
        ensure_buffer(
            self,
            out_idx,
            m.checked_mul(4).ok_or_else(|| {
                Error::invalid_input("searchsorted output byte size overflows usize")
            })?,
            "output indices",
        )?;
        // SAFETY: context/buffer ownership and capacities were validated.
        let rc = unsafe {
            sys::vp_cop_searchsorted_f64(
                self.ptr,
                xs.ptr,
                n,
                queries.ptr,
                m,
                side.as_raw(),
                out_idx.ptr,
            )
        };
        check_rc(rc, self.ptr, "device searchsorted f64")
    }

    /// Device-resident nearest-key search over f64 keys.
    ///
    /// Buffer layouts match [`Context::cop_searchsorted_f64`]. Exact ties
    /// choose the even index. Requires GPU compute with fp64 support.
    pub fn cop_nearest_f64(
        &self,
        xs: &DeviceBuffer<'_>,
        n: usize,
        queries: &DeviceBuffer<'_>,
        m: usize,
        out_idx: &DeviceBuffer<'_>,
    ) -> Result<()> {
        validate_len_u32(n, "n")?;
        validate_nonempty_len_u32(m, "m")?;
        ensure_buffer(
            self,
            xs,
            n.checked_mul(8)
                .ok_or_else(|| Error::invalid_input("nearest xs byte size overflows usize"))?,
            "xs",
        )?;
        ensure_buffer(
            self,
            queries,
            m.checked_mul(8)
                .ok_or_else(|| Error::invalid_input("nearest query byte size overflows usize"))?,
            "queries",
        )?;
        ensure_buffer(
            self,
            out_idx,
            m.checked_mul(4)
                .ok_or_else(|| Error::invalid_input("nearest output byte size overflows usize"))?,
            "output indices",
        )?;
        // SAFETY: context/buffer ownership and capacities were validated.
        let rc =
            unsafe { sys::vp_cop_nearest_f64(self.ptr, xs.ptr, n, queries.ptr, m, out_idx.ptr) };
        check_rc(rc, self.ptr, "device nearest f64")
    }

    /// In-place stable LSD radix sort of f64 keys with u32 payloads.
    ///
    /// `keys` must contain at least `n * 8` bytes and `payloads` at least
    /// `n * 4` bytes. The sort operates in place and keeps each payload beside
    /// its key. Requires GPU compute with fp64 support and additional scratch
    /// memory inside the native implementation.
    pub fn cop_radix_sort_f64(
        &self,
        keys: &DeviceBuffer<'_>,
        payloads: &DeviceBuffer<'_>,
        n: usize,
    ) -> Result<()> {
        validate_n(n, "n")?;
        ensure_buffer(
            self,
            keys,
            n.checked_mul(8)
                .ok_or_else(|| Error::invalid_input("radix key byte size overflows usize"))?,
            "keys",
        )?;
        ensure_buffer(
            self,
            payloads,
            n.checked_mul(4)
                .ok_or_else(|| Error::invalid_input("radix payload byte size overflows usize"))?,
            "payloads",
        )?;
        // SAFETY: context/buffer ownership and capacities were validated.
        let rc = unsafe { sys::vp_cop_radix_sort_f64(self.ptr, keys.ptr, payloads.ptr, n) };
        check_rc(rc, self.ptr, "device radix sort f64")
    }

    /// Mark keep-last rows of equal-key runs after radix sorting.
    ///
    /// `keys` must contain `n` f64 keys, `payloads` `n` u32 payloads, and
    /// `keep_mask` space for `n` u32 outputs. NaN keys never group. Pair the
    /// mask with [`Context::cop_compact_offsets`] and the compact-apply methods
    /// to physically gather surviving rows. Requires GPU compute with fp64 support.
    pub fn cop_dedup_keep_last(
        &self,
        keys: &DeviceBuffer<'_>,
        payloads: &DeviceBuffer<'_>,
        n: usize,
        keep_mask: &DeviceBuffer<'_>,
    ) -> Result<()> {
        validate_n(n, "n")?;
        ensure_buffer(
            self,
            keys,
            n.checked_mul(8)
                .ok_or_else(|| Error::invalid_input("dedup key byte size overflows usize"))?,
            "keys",
        )?;
        ensure_buffer(
            self,
            payloads,
            n.checked_mul(4)
                .ok_or_else(|| Error::invalid_input("dedup payload byte size overflows usize"))?,
            "payloads",
        )?;
        ensure_buffer(
            self,
            keep_mask,
            n.checked_mul(4)
                .ok_or_else(|| Error::invalid_input("dedup mask byte size overflows usize"))?,
            "keep mask",
        )?;
        // SAFETY: context/buffer ownership and capacities were validated.
        let rc = unsafe {
            sys::vp_cop_dedup_keep_last(self.ptr, keys.ptr, payloads.ptr, n, keep_mask.ptr)
        };
        check_rc(rc, self.ptr, "device dedup keep-last")
    }

    /// Device-resident batched Levenberg-Marquardt fit.
    ///
    /// This is the fully device-resident counterpart of [`Context::lm_fit`].
    /// The buffers have the same logical layouts as the host arrays:
    ///
    /// - `xs`, `ys`, `weights`: `npts` f64 each
    /// - `point_offsets`: `nc + 1` u32
    /// - `model`: `nc` u32
    /// - `initial_params`, `lower_bounds`, `upper_bounds`: `nc * 5` f64 each
    /// - `params_out`: space for `nc * 5` f64
    /// - `cost_out`: space for `nc` f64
    ///
    /// Unlike the host-span method, this entry point is GPU-only.
    pub fn cop_lm_fit(&self, input: DeviceLmFitInput<'_, '_>) -> Result<()> {
        let DeviceLmFitInput {
            xs,
            npts,
            ys,
            weights,
            point_offsets,
            model,
            initial_params,
            lower_bounds,
            upper_bounds,
            nc,
            max_iter,
            params_out,
            cost_out,
        } = input;
        validate_n(npts, "npts")?;
        validate_n(nc, "nc")?;
        let point_bytes = npts
            .checked_mul(8)
            .ok_or_else(|| Error::invalid_input("LM point byte size overflows usize"))?;
        ensure_buffer(self, xs, point_bytes, "xs")?;
        ensure_buffer(self, ys, point_bytes, "ys")?;
        ensure_buffer(self, weights, point_bytes, "weights")?;
        ensure_buffer(
            self,
            point_offsets,
            (nc + 1)
                .checked_mul(4)
                .ok_or_else(|| Error::invalid_input("LM offsets byte size overflows usize"))?,
            "point offsets",
        )?;
        ensure_buffer(
            self,
            model,
            nc.checked_mul(4)
                .ok_or_else(|| Error::invalid_input("LM model byte size overflows usize"))?,
            "models",
        )?;
        let param_bytes = nc
            .checked_mul(5)
            .and_then(|v| v.checked_mul(8))
            .ok_or_else(|| Error::invalid_input("LM parameter byte size overflows usize"))?;
        ensure_buffer(self, initial_params, param_bytes, "initial parameters")?;
        ensure_buffer(self, lower_bounds, param_bytes, "lower bounds")?;
        ensure_buffer(self, upper_bounds, param_bytes, "upper bounds")?;
        ensure_buffer(self, params_out, param_bytes, "output parameters")?;
        ensure_buffer(
            self,
            cost_out,
            nc.checked_mul(8)
                .ok_or_else(|| Error::invalid_input("LM cost byte size overflows usize"))?,
            "output costs",
        )?;
        // SAFETY: context/buffer ownership and capacities were validated.
        let rc = unsafe {
            sys::vp_cop_lm_fit(
                self.ptr,
                xs.ptr,
                npts,
                ys.ptr,
                weights.ptr,
                point_offsets.ptr,
                model.ptr,
                initial_params.ptr,
                lower_bounds.ptr,
                upper_bounds.ptr,
                nc,
                max_iter,
                params_out.ptr,
                cost_out.ptr,
            )
        };
        check_rc(rc, self.ptr, "device batched LM fit")
    }

    /// Device-resident per-bucket statistics for f64 `(x, value)` pairs.
    ///
    /// Logical layouts:
    ///
    /// - `xs`: `n` f64 x coordinates
    /// - `values`: `n` f64 sample values
    /// - `edges`: `m + 1` f64 bucket boundaries
    /// - `stats_out`: `m * 4` f64 outputs in `{count,sum,min,max}` order
    ///
    /// Requires GPU compute with fp64 atomics. If the device lacks those
    /// features this operation fails instead of falling back, unlike the
    /// host-span [`Context::bucket_stats_f64`] in automatic mode.
    pub fn cop_bucket_stats_f64(
        &self,
        xs: &DeviceBuffer<'_>,
        n: usize,
        values: &DeviceBuffer<'_>,
        edges: &DeviceBuffer<'_>,
        m: usize,
        stats_out: &DeviceBuffer<'_>,
    ) -> Result<()> {
        validate_len_u32(n, "n")?;
        validate_nonempty_len_u32(m, "m")?;
        let data_bytes = n
            .checked_mul(8)
            .ok_or_else(|| Error::invalid_input("bucket stats data byte size overflows usize"))?;
        ensure_buffer(self, xs, data_bytes, "xs")?;
        ensure_buffer(self, values, data_bytes, "values")?;
        ensure_buffer(
            self,
            edges,
            (m + 1).checked_mul(8).ok_or_else(|| {
                Error::invalid_input("bucket stats edge byte size overflows usize")
            })?,
            "edges",
        )?;
        ensure_buffer(
            self,
            stats_out,
            m.checked_mul(4)
                .and_then(|v| v.checked_mul(8))
                .ok_or_else(|| {
                    Error::invalid_input("bucket stats output byte size overflows usize")
                })?,
            "statistics output",
        )?;
        // SAFETY: context/buffer ownership and capacities were validated.
        let rc = unsafe {
            sys::vp_cop_bucket_stats_f64(
                self.ptr,
                xs.ptr,
                n,
                values.ptr,
                edges.ptr,
                m,
                stats_out.ptr,
            )
        };
        check_rc(rc, self.ptr, "device bucket stats f64")
    }
}

//! PyO3 `volcanoplot` module — a matplotlib-style facade over
//! `libvolcanocapi` (the VolcanoPlot C ABI).
//!
//! `figure()`/`subplots()` return lightweight proxies that record plotting
//! calls; the native figure materializes lazily at the final pixel size on
//! first render (`savefig*`) or when tick positions/formatters are touched,
//! so `set_size_inches` may appear anywhere before saving.
//!
//! Datetime-aware numpy arrays (`datetime64`, object arrays of
//! `datetime`/`Timestamp`) are converted to days-since-epoch floats and
//! automatically switch the x axis to date mode, matching the pybind11
//! module's unit handling.

use pyo3::exceptions::PyRuntimeError;
use pyo3::prelude::*;
use pyo3::types::{PyBytes, PyDict, PyList, PyModule, PyTuple};
use std::cell::RefCell;
use std::collections::HashMap;
use std::ffi::{CStr, CString};
use std::os::raw::{c_char, c_int, c_void};
use std::ptr::NonNull;
use std::sync::Mutex;

// ── C ABI declarations (mirrors include/volcano/capi.h) ────────────

type VpContext = c_void;
type VpFigure = c_void;
type VpAxes = c_void;

#[repr(C)]
struct VpLineStyle {
    struct_size: usize,
    color: *const c_char,
    label: *const c_char,
    linewidth: f32,
    alpha: f32,
    linestyle: *const c_char,
    marker: *const c_char,
    markersize: f32,
    clip_on: i32,
}

#[repr(C)]
struct VpScatterStyle {
    struct_size: usize,
    color: *const c_char,
    facecolor: *const c_char,
    edgecolor: *const c_char,
    label: *const c_char,
    size: f32,
    edgewidth: f32,
    alpha: f32,
    marker: *const c_char,
    point_colors: *const *const c_char,
    clip_on: i32,
}

#[repr(C)]
struct VpLegendOptions {
    struct_size: usize,
    visible: i32,
    location: *const c_char,
    title: *const c_char,
    ncols: i32,
    framealpha: f32,
    fontsize: f32,
    facecolor: *const c_char,
    edgecolor: *const c_char,
    frameon: i32,
    reverse: i32,
    anchor_x: f32,
    anchor_y: f32,
    anchor_w: f32,
    anchor_h: f32,
    borderaxespad: f32,
}

#[repr(C)]
struct VpTextStyle {
    struct_size: usize,
    fontsize: f32,
    color: *const c_char,
    rotation: f32,
    ha: *const c_char,
    va: *const c_char,
    clip_on: i32,
    fontfamily: *const c_char,
    has_bbox: i32,
    bbox_facecolor: *const c_char,
    bbox_edgecolor: *const c_char,
    bbox_linewidth: f32,
    bbox_padding: f32,
    bbox_boxstyle: *const c_char,
}

#[repr(C)]
struct VpPatchStyle {
    struct_size: usize,
    facecolor: *const c_char,
    edgecolor: *const c_char,
    linewidth: f32,
    alpha: f32,
    hatch: *const c_char,
}

#[repr(C)]
struct VpSaveOptions {
    struct_size: usize,
    dpi: f32,
    transparent: i32,
    tight: i32,
    pad_inches: f32,
    quality: i32,
    compression_level: i32,
    format: i32,
    metadata: *const c_void,
    metadata_count: usize,
    has_facecolor: i32,
    facecolor: [f32; 4],
    has_edgecolor: i32,
    edgecolor: [f32; 4],
}

#[repr(C)]
struct VpSaveVariant {
    struct_size: usize,
    path: *const c_char,
    format: i32,
    scale: f32,
    width: u32,
    height: u32,
    filter: i32,
    quality: i32,
    compression_level: i32,
    backend: i32,
    metadata: *const c_void,
    metadata_count: usize,
}

#[repr(C)]
struct VpVariantResult {
    success: i32,
    width: u32,
    height: u32,
    bytes: usize,
    used_gpu: i32,
    path: *mut c_char,
    error: *mut c_char,
    data: *mut u8,
}

type TickFormatterFn = unsafe extern "C" fn(f64, *mut c_void, *mut c_char, usize);

unsafe extern "C" {
    fn vp_context_create(out: *mut *mut VpContext, w: u32, h: u32) -> c_int;
    fn vp_figure_create(ctx: *mut VpContext) -> *mut VpFigure;
    fn vp_figure_destroy(ctx: *mut VpContext, fig: *mut VpFigure);
    fn vp_figure_default_axes(fig: *mut VpFigure) -> *mut VpAxes;
    fn vp_subplots_create(
        fig: *mut VpFigure,
        rows: u32,
        cols: u32,
        sharex: i32,
        sharey: i32,
        out_axes: *mut *mut *mut VpAxes,
        count: *mut usize,
    ) -> c_int;
    fn vp_axes_array_destroy(axes: *mut *mut VpAxes);
    fn vp_axes_plot_line_styled(
        ax: *mut VpAxes,
        xs: *const f32,
        ys: *const f32,
        n: usize,
        style: *const VpLineStyle,
    ) -> c_int;
    fn vp_axes_plot_scatter_styled(
        ax: *mut VpAxes,
        xs: *const f32,
        ys: *const f32,
        n: usize,
        style: *const VpScatterStyle,
    ) -> c_int;
    fn vp_axes_set_title(ax: *mut VpAxes, text: *const c_char) -> c_int;
    fn vp_axes_set_xlabel(ax: *mut VpAxes, text: *const c_char) -> c_int;
    fn vp_axes_set_ylabel(ax: *mut VpAxes, text: *const c_char) -> c_int;
    fn vp_axes_set_grid(ax: *mut VpAxes, mask: i32, which: *const c_char, on: i32) -> c_int;
    fn vp_axes_set_legend_options(ax: *mut VpAxes, options: *const VpLegendOptions) -> c_int;
    fn vp_axes_set_xlim_d(ax: *mut VpAxes, lo: f64, hi: f64) -> c_int;
    fn vp_axes_set_ylim_d(ax: *mut VpAxes, lo: f64, hi: f64) -> c_int;
    fn vp_axes_set_xbound(ax: *mut VpAxes, has_lo: i32, lo: f64, has_hi: i32, hi: f64) -> c_int;
    fn vp_axes_set_ybound(ax: *mut VpAxes, has_lo: i32, lo: f64, has_hi: i32, hi: f64) -> c_int;
    fn vp_axes_date(ax: *mut VpAxes, axis: i32) -> c_int;
    fn vp_axes_set_date_formatter(ax: *mut VpAxes, axis: i32, fmt: *const c_char) -> c_int;
    fn vp_axes_set_auto_date_formatter(ax: *mut VpAxes, axis: i32) -> c_int;
    fn vp_axes_set_concise_date_formatter(ax: *mut VpAxes, axis: i32) -> c_int;
    fn vp_axes_set_tick_formatter(
        ax: *mut VpAxes,
        axis: i32,
        which: i32,
        f: Option<TickFormatterFn>,
        user_data: *mut c_void,
    ) -> c_int;
    fn vp_axes_set_tick_label_rotation(
        ax: *mut VpAxes,
        axis: i32,
        degrees: f32,
        halign: *const c_char,
    ) -> c_int;
    fn vp_axes_set_ticks(
        ax: *mut VpAxes,
        axis: i32,
        positions: *const f64,
        n: usize,
        labels: *const *const c_char,
        nbins: i32,
    ) -> c_int;
    fn vp_axes_get_ticks(
        ax: *mut VpAxes,
        axis: i32,
        out: *mut f64,
        capacity: usize,
        count: *mut usize,
    ) -> c_int;
    fn vp_axes_text(
        ax: *mut VpAxes,
        x: f32,
        y: f32,
        text: *const c_char,
        coord: *const c_char,
        style: *const VpTextStyle,
    ) -> c_int;
    fn vp_axes_add_polygon(
        ax: *mut VpAxes,
        xs: *const f32,
        ys: *const f32,
        n: usize,
        style: *const VpPatchStyle,
    ) -> c_int;
    fn vp_axes_axhspan(
        ax: *mut VpAxes,
        y1: f32,
        y2: f32,
        color: *const c_char,
        label: *const c_char,
    ) -> c_int;
    fn vp_autofmt_xdate(fig: *mut VpFigure, bottom: f32, rotation: f32, halign: *const c_char) -> c_int;
    fn vp_figure_subplots_adjust(
        fig: *mut VpFigure,
        left: f32,
        right: f32,
        bottom: f32,
        top: f32,
        wspace: f32,
        hspace: f32,
    ) -> c_int;
    fn vp_figure_set_tight_layout(fig: *mut VpFigure, on: i32) -> c_int;
    fn vp_savefig_variants(
        fig: *mut VpFigure,
        options: *const VpSaveOptions,
        variants: *const VpSaveVariant,
        nvariants: usize,
        results_out: *mut *mut VpVariantResult,
        results_count_out: *mut usize,
    ) -> c_int;
    fn vp_savefig_variants_memory(
        fig: *mut VpFigure,
        options: *const VpSaveOptions,
        variants: *const VpSaveVariant,
        nvariants: usize,
        results_out: *mut *mut VpVariantResult,
        results_count_out: *mut usize,
    ) -> c_int;
    fn vp_variant_results_destroy(results: *mut VpVariantResult, count: usize);
    fn vp_style_use(ax: *mut VpAxes, preset: *const c_char) -> c_int;
    fn vp_last_error(ctx: *const VpContext) -> *const c_char;
}

const VP_OK: c_int = 0;

fn last_error(ctx: *const VpContext) -> String {
    unsafe {
        let p = vp_last_error(ctx);
        if p.is_null() {
            String::new()
        } else {
            CStr::from_ptr(p).to_string_lossy().into_owned()
        }
    }
}

fn vp_err(ctx: *const VpContext, what: &str) -> PyErr {
    let e = last_error(ctx);
    if e.is_empty() {
        PyRuntimeError::new_err(format!("volcanoplot: {what}"))
    } else {
        PyRuntimeError::new_err(format!("volcanoplot: {what}: {e}"))
    }
}

// ── Context pool (one native context per pixel size) ───────────────

struct SendPtr(NonNull<VpContext>);
unsafe impl Send for SendPtr {}
unsafe impl Sync for SendPtr {}

static CONTEXTS: Mutex<Option<HashMap<(u32, u32), SendPtr>>> = Mutex::new(None);

fn ctx_for(w: u32, h: u32) -> PyResult<NonNull<VpContext>> {
    let mut guard = CONTEXTS.lock().unwrap();
    let map = guard.get_or_insert_with(HashMap::new);
    if let Some(p) = map.get(&(w, h)) {
        return Ok(p.0);
    }
    let mut raw: *mut VpContext = std::ptr::null_mut();
    let rc = unsafe { vp_context_create(&mut raw, w, h) };
    if rc != VP_OK || raw.is_null() {
        return Err(PyRuntimeError::new_err(format!(
            "volcanoplot: vp_context_create({w}x{h}) failed ({rc})"
        )));
    }
    let p = unsafe { NonNull::new_unchecked(raw) };
    map.insert((w, h), SendPtr(p));
    Ok(p)
}

static STYLE_PRESET: Mutex<Option<String>> = Mutex::new(None);
static CURRENT_FIG: Mutex<Option<Py<PyFigure>>> = Mutex::new(None);

// ── Small helpers ──────────────────────────────────────────────────

/// Owning buffer of CStrings; pointers stay valid while it lives (the
/// char buffers are heap-allocated per CString and don't move when the
/// Vec reallocates).
struct CStringPool {
    owned: Vec<CString>,
}

impl CStringPool {
    fn new() -> Self {
        CStringPool { owned: Vec::new() }
    }
    fn add(&mut self, s: &str) -> *const c_char {
        let cs = CString::new(s).unwrap_or_else(|_| CString::new("").unwrap());
        let p = cs.as_ptr();
        self.owned.push(cs);
        p
    }
    fn add_opt(&mut self, s: Option<&str>) -> *const c_char {
        match s {
            Some(v) if !v.is_empty() => self.add(v),
            _ => std::ptr::null(),
        }
    }
}

fn kw_get<'py>(
    kwargs: Option<&'py Bound<'py, PyDict>>,
    key: &str,
) -> Option<Bound<'py, PyAny>> {
    let k = kwargs?;
    match k.get_item(key) {
        Ok(Some(v)) => Some(v.clone()),
        _ => None,
    }
}

fn kw_str(kwargs: Option<&Bound<'_, PyDict>>, key: &str) -> PyResult<Option<String>> {
    match kw_get(kwargs, key) {
        None => Ok(None),
        Some(v) if v.is_none() => Ok(None),
        Some(v) => Ok(Some(v.str()?.to_str()?.to_string())),
    }
}

fn kw_f64(kwargs: Option<&Bound<'_, PyDict>>, key: &str) -> PyResult<Option<f64>> {
    match kw_get(kwargs, key) {
        None => Ok(None),
        Some(v) if v.is_none() => Ok(None),
        Some(v) => Ok(Some(v.extract::<f64>()?)),
    }
}

fn kw_bool(kwargs: Option<&Bound<'_, PyDict>>, key: &str) -> PyResult<Option<bool>> {
    match kw_get(kwargs, key) {
        None => Ok(None),
        Some(v) if v.is_none() => Ok(None),
        Some(v) => Ok(Some(v.extract::<bool>()?)),
    }
}

/// mpl color argument → "#rrggbbaa"/"#rrggbb" string or pass-through.
/// Accepts "#rgb/#rrggbb/#rrggbbaa", CSS names, "C0".."C9", "none",
/// grayscale strings, and (r,g,b[,a]) sequences.
fn color_string(v: &Bound<'_, PyAny>) -> PyResult<Option<String>> {
    if v.is_none() {
        return Ok(None);
    }
    if let Ok(s) = v.extract::<String>() {
        return Ok(Some(s));
    }
    // Sequence of 3–4 floats (tuple/list/ndarray).
    let seq: Vec<f64> = if let Ok(t) = v.downcast::<PyTuple>() {
        t.iter().map(|i| i.extract::<f64>()).collect::<Result<_, _>>()?
    } else if let Ok(l) = v.downcast::<PyList>() {
        l.iter().map(|i| i.extract::<f64>()).collect::<Result<_, _>>()?
    } else if v.hasattr("__array__")? {
        let flat: Vec<f64> = v
            .call_method0("__array__")?
            .call_method0("ravel")?
            .call_method0("tolist")?
            .extract()?;
        flat
    } else {
        return Err(pyo3::exceptions::PyTypeError::new_err(
            "volcanoplot: unsupported color argument",
        ));
    };
    if seq.len() == 3 || seq.len() == 4 {
        let mut s = String::from("#");
        for c in seq {
            s.push_str(&format!("{:02x}", (c.clamp(0.0, 1.0) * 255.0).round() as u8));
        }
        return Ok(Some(s));
    }
    Err(pyo3::exceptions::PyTypeError::new_err(
        "volcanoplot: unsupported color argument",
    ))
}

fn opt_color(v: Option<&Bound<'_, PyAny>>) -> PyResult<Option<String>> {
    match v {
        None => Ok(None),
        Some(v) if v.is_none() => Ok(None),
        Some(v) => color_string(v),
    }
}

// ── Series extraction (numpy-aware, datetime64 → days) ─────────────

fn is_datetime_obj(py: Python<'_>, obj: &Bound<'_, PyAny>) -> PyResult<bool> {
    let dt_mod = py.import("datetime")?;
    for name in ["datetime", "date"] {
        let cls = dt_mod.getattr(name)?;
        if obj.is_instance(&cls)? {
            return Ok(true);
        }
    }
    Ok(false)
}

fn datetime_obj_to_days(py: Python<'_>, obj: &Bound<'_, PyAny>) -> PyResult<f64> {
    let tzinfo = obj.getattr("tzinfo")?;
    let secs = if tzinfo.is_none() {
        // naive → assume UTC: (obj - epoch).total_seconds()
        let dt_mod = py.import("datetime")?;
        let epoch = dt_mod.getattr("datetime")?.call1((1970, 1, 1))?;
        let delta = obj.call_method1("__sub__", (epoch,))?;
        delta.call_method0("total_seconds")?.extract::<f64>()?
    } else {
        obj.call_method0("timestamp")?.extract::<f64>()?
    };
    Ok(secs / 86400.0)
}

fn unit_to_days(unit: &str) -> f64 {
    match unit {
        "D" => 1.0,
        "h" => 1.0 / 24.0,
        "m" => 1.0 / 1440.0,
        "s" => 1.0 / 86400.0,
        "ms" => 1e-3 / 86400.0,
        "us" => 1e-6 / 86400.0,
        "ns" => 1e-9 / 86400.0,
        "ps" => 1e-12 / 86400.0,
        _ => 1.0 / 86400.0,
    }
}

fn dtype_unit(dtype_str: &str) -> String {
    if let (Some(lb), Some(rb)) = (dtype_str.find('['), dtype_str.find(']')) {
        if rb > lb + 1 {
            return dtype_str[lb + 1..rb].to_string();
        }
    }
    "s".to_string()
}

fn raw_i64(obj: &Bound<'_, PyAny>) -> PyResult<Vec<i64>> {
    let b = obj.call_method0("tobytes")?;
    let bytes = b.extract::<&[u8]>()?;
    let n = bytes.len() / 8;
    let mut out = Vec::with_capacity(n);
    for chunk in bytes[..n * 8].chunks_exact(8) {
        out.push(i64::from_ne_bytes(chunk.try_into().unwrap()));
    }
    Ok(out)
}

fn raw_f64(obj: &Bound<'_, PyAny>) -> PyResult<Vec<f64>> {
    let b = obj.call_method0("tobytes")?;
    let bytes = b.extract::<&[u8]>()?;
    let n = bytes.len() / 8;
    let mut out = Vec::with_capacity(n);
    for chunk in bytes[..n * 8].chunks_exact(8) {
        out.push(f64::from_ne_bytes(chunk.try_into().unwrap()));
    }
    Ok(out)
}

/// ndarray → (values, is_date). `np` is the numpy module.
/// f64 throughout: datetime64 counts × unit-scale keeps sub-day
/// resolution at epoch-day magnitudes.
fn array_to_f64(
    py: Python<'_>,
    np: &Bound<'_, PyModule>,
    arr: &Bound<'_, PyAny>,
) -> PyResult<(Vec<f64>, bool)> {
    let dtype = arr.getattr("dtype")?;
    let kind = dtype.getattr("kind")?.extract::<String>()?;
    match kind.as_str() {
        "M" | "m" => {
            let is_date = kind == "M";
            let dtype_str = dtype.str()?.to_str()?.to_string();
            let scale = unit_to_days(&dtype_unit(&dtype_str));
            let raw = arr.call_method1("astype", (np.getattr("int64")?,))?;
            let counts = raw_i64(&raw)?;
            Ok((counts.into_iter().map(|c| c as f64 * scale).collect(), is_date))
        }
        "f" | "i" | "u" | "b" => {
            let f8 = arr.call_method1("astype", (np.getattr("float64")?,))?;
            Ok((raw_f64(&f8)?, false))
        }
        "O" => {
            if arr.len()? == 0 {
                let f8 = arr.call_method1("astype", (np.getattr("float64")?,))?;
                return Ok((raw_f64(&f8)?, false));
            }
            let first = arr.get_item(0)?;
            if is_datetime_obj(py, &first)? {
                let conv = arr.call_method1("astype", ("datetime64[ns]",))?;
                return array_to_f64(py, np, &conv);
            }
            let f8 = arr.call_method1("astype", (np.getattr("float64")?,))?;
            Ok((raw_f64(&f8)?, false))
        }
        _ => Err(pyo3::exceptions::PyTypeError::new_err(format!(
            "volcanoplot: unsupported dtype kind '{kind}'"
        ))),
    }
}

/// Any array-like → (f64 values, is_datetime).
fn series_data_f64(py: Python<'_>, obj: &Bound<'_, PyAny>) -> PyResult<(Vec<f64>, bool)> {
    let np = py.import("numpy")?;
    let arr = np.call_method1("asarray", (obj,))?;
    array_to_f64(py, &np, &arr)
}

/// Any array-like → (f32 values, is_datetime) — the C ABI plot entry
/// points take float buffers.
fn series_data(py: Python<'_>, obj: &Bound<'_, PyAny>) -> PyResult<(Vec<f32>, bool)> {
    let (vals, is_date) = series_data_f64(py, obj)?;
    Ok((vals.into_iter().map(|v| v as f32).collect(), is_date))
}

/// Scalar → f64 data value, or None for Python None (unbounded).
/// datetime/date/np.datetime64 scalars → days since 1970-01-01 UTC.
fn scalar_f64(py: Python<'_>, obj: &Bound<'_, PyAny>) -> PyResult<Option<f64>> {
    if obj.is_none() {
        return Ok(None);
    }
    if let Ok(f) = obj.extract::<f64>() {
        return Ok(Some(f));
    }
    if is_datetime_obj(py, obj)? {
        return Ok(Some(datetime_obj_to_days(py, obj)?));
    }
    if obj.hasattr("dtype")? {
        let (vals, _) = series_data_f64(py, obj)?;
        if vals.len() == 1 {
            return Ok(Some(vals[0]));
        }
    }
    Err(pyo3::exceptions::PyTypeError::new_err(
        "volcanoplot: cannot convert value to float",
    ))
}

// ── Recorded ops ───────────────────────────────────────────────────

#[derive(Clone, Default)]
struct LineKw {
    color: Option<String>,
    linewidth: Option<f32>,
    linestyle: Option<String>,
    label: Option<String>,
    marker: Option<String>,
    markersize: Option<f32>,
    alpha: Option<f32>,
    clip_on: Option<bool>,
}

#[derive(Clone, Default)]
struct ScatterKw {
    color: Option<String>,
    size: Option<f32>,
    point_colors: Option<Vec<String>>,
    marker: Option<String>,
    edgecolor: Option<String>,
    facecolor: Option<String>,
    edgewidth: Option<f32>,
    alpha: Option<f32>,
    label: Option<String>,
    clip_on: Option<bool>,
}

#[derive(Clone)]
struct LegendKw {
    location: Option<String>,
    title: Option<String>,
    ncols: Option<i32>,
    fontsize: Option<f32>,
    framealpha: Option<f32>,
    facecolor: Option<String>,
    edgecolor: Option<String>,
    frameon: Option<bool>,
    reverse: Option<bool>,
    /// (x, y, w, h); w/h < 0 → 2-tuple anchor form.
    anchor: Option<(f32, f32, f32, f32)>,
    borderaxespad: Option<f32>,
}

#[derive(Clone)]
struct BBoxKw {
    facecolor: Option<String>,
    edgecolor: Option<String>,
    linewidth: Option<f32>, // points (converted to px at apply time)
    boxstyle: Option<String>,
    pad: Option<f32>,
}

#[derive(Clone)]
struct TextKw {
    x: f32,
    y: f32,
    text: String,
    coord: String,
    fontsize: Option<f32>,
    color: Option<String>,
    rotation_deg: Option<f32>,
    ha: Option<String>,
    va: Option<String>,
    fontfamily: Option<String>,
    clip_on: Option<bool>,
    bbox: Option<BBoxKw>,
}

#[derive(Clone)]
struct PatchKw {
    xs: Vec<f32>,
    ys: Vec<f32>,
    facecolor: Option<String>,
    edgecolor: Option<String>,
    linewidth: Option<f32>,
    alpha: Option<f32>,
    hatch: Option<String>,
}

enum AxesOp {
    Plot { xs: Vec<f32>, ys: Vec<f32>, date_x: bool, kw: LineKw },
    Scatter { xs: Vec<f32>, ys: Vec<f32>, kw: ScatterKw },
    SetXLim { lo: Option<f64>, hi: Option<f64> },
    SetYLim { lo: Option<f64>, hi: Option<f64> },
    SetTitle(String),
    SetXLabel(String),
    SetYLabel(String),
    Legend(LegendKw),
    Text(TextKw),
    AddPatch(PatchKw),
    AxhSpan { y1: f32, y2: f32, color: Option<String> },
    Grid { on: bool },
    SetXTicks(Vec<f64>),
}

// ── Op application (replay against native axes) ────────────────────

fn check(rc: c_int, what: &str) -> Result<(), String> {
    if rc == VP_OK {
        Ok(())
    } else {
        Err(format!("{what} failed ({rc})"))
    }
}

fn apply_op(ax: *mut VpAxes, op: &AxesOp, dpi: f32) -> Result<(), String> {
    match op {
        AxesOp::Plot { xs, ys, date_x, kw } => {
            let mut pool = CStringPool::new();
            let style = VpLineStyle {
                struct_size: std::mem::size_of::<VpLineStyle>(),
                color: pool.add_opt(kw.color.as_deref()),
                label: pool.add_opt(kw.label.as_deref()),
                linewidth: kw.linewidth.unwrap_or(0.0),
                alpha: kw.alpha.unwrap_or(0.0),
                linestyle: pool.add_opt(kw.linestyle.as_deref()),
                marker: pool.add_opt(kw.marker.as_deref()),
                markersize: kw.markersize.unwrap_or(0.0),
                clip_on: kw.clip_on.map(|b| b as i32).unwrap_or(-1),
            };
            check(
                unsafe {
                    vp_axes_plot_line_styled(ax, xs.as_ptr(), ys.as_ptr(), xs.len(), &style)
                },
                "plot",
            )?;
            if *date_x {
                unsafe { vp_axes_date(ax, 0) };
            }
        }
        AxesOp::Scatter { xs, ys, kw } => {
            let mut pool = CStringPool::new();
            let mut color_ptrs: Vec<*const c_char> = Vec::new();
            let point_colors_ptr: *const *const c_char =
                if let Some(cs) = &kw.point_colors {
                    color_ptrs = cs.iter().map(|c| pool.add(c)).collect();
                    color_ptrs.as_ptr()
                } else {
                    std::ptr::null()
                };
            let style = VpScatterStyle {
                struct_size: std::mem::size_of::<VpScatterStyle>(),
                color: pool.add_opt(kw.color.as_deref()),
                facecolor: pool.add_opt(kw.facecolor.as_deref()),
                edgecolor: pool.add_opt(kw.edgecolor.as_deref()),
                label: pool.add_opt(kw.label.as_deref()),
                size: kw.size.unwrap_or(0.0),
                edgewidth: kw.edgewidth.unwrap_or(0.0),
                alpha: kw.alpha.unwrap_or(0.0),
                marker: pool.add_opt(kw.marker.as_deref()),
                point_colors: point_colors_ptr,
                clip_on: kw.clip_on.map(|b| b as i32).unwrap_or(-1),
            };
            check(
                unsafe {
                    vp_axes_plot_scatter_styled(ax, xs.as_ptr(), ys.as_ptr(), xs.len(), &style)
                },
                "scatter",
            )?;
        }
        AxesOp::SetXLim { lo, hi } => {
            let rc = match (lo, hi) {
                (Some(l), Some(h)) => unsafe { vp_axes_set_xlim_d(ax, *l, *h) },
                _ => unsafe {
                    vp_axes_set_xbound(
                        ax,
                        lo.is_some() as i32,
                        lo.unwrap_or(0.0),
                        hi.is_some() as i32,
                        hi.unwrap_or(0.0),
                    )
                },
            };
            check(rc, "set_xlim")?;
        }
        AxesOp::SetYLim { lo, hi } => {
            let rc = match (lo, hi) {
                (Some(l), Some(h)) => unsafe { vp_axes_set_ylim_d(ax, *l, *h) },
                _ => unsafe {
                    vp_axes_set_ybound(
                        ax,
                        lo.is_some() as i32,
                        lo.unwrap_or(0.0),
                        hi.is_some() as i32,
                        hi.unwrap_or(0.0),
                    )
                },
            };
            check(rc, "set_ylim")?;
        }
        AxesOp::SetTitle(s) => {
            let mut pool = CStringPool::new();
            check(unsafe { vp_axes_set_title(ax, pool.add(s)) }, "set_title")?;
        }
        AxesOp::SetXLabel(s) => {
            let mut pool = CStringPool::new();
            check(unsafe { vp_axes_set_xlabel(ax, pool.add(s)) }, "set_xlabel")?;
        }
        AxesOp::SetYLabel(s) => {
            let mut pool = CStringPool::new();
            check(unsafe { vp_axes_set_ylabel(ax, pool.add(s)) }, "set_ylabel")?;
        }
        AxesOp::Legend(kw) => {
            let mut pool = CStringPool::new();
            let (ax_, ay, aw, ah) = kw.anchor.unwrap_or((-1.0, -1.0, -1.0, -1.0));
            let opts = VpLegendOptions {
                struct_size: std::mem::size_of::<VpLegendOptions>(),
                visible: 1,
                location: pool.add_opt(kw.location.as_deref()),
                title: pool.add_opt(kw.title.as_deref()),
                ncols: kw.ncols.unwrap_or(0),
                framealpha: kw.framealpha.unwrap_or(-1.0),
                fontsize: kw.fontsize.unwrap_or(0.0),
                facecolor: pool.add_opt(kw.facecolor.as_deref()),
                edgecolor: pool.add_opt(kw.edgecolor.as_deref()),
                frameon: kw.frameon.map(|b| b as i32).unwrap_or(-1),
                reverse: kw.reverse.map(|b| b as i32).unwrap_or(-1),
                anchor_x: ax_,
                anchor_y: ay,
                anchor_w: aw,
                anchor_h: ah,
                borderaxespad: kw.borderaxespad.unwrap_or(-1.0),
            };
            check(unsafe { vp_axes_set_legend_options(ax, &opts) }, "legend")?;
        }
        AxesOp::Text(kw) => {
            let mut pool = CStringPool::new();
            let mut style = VpTextStyle {
                struct_size: std::mem::size_of::<VpTextStyle>(),
                fontsize: kw.fontsize.unwrap_or(0.0),
                color: pool.add_opt(kw.color.as_deref()),
                rotation: kw.rotation_deg.unwrap_or(0.0) * std::f32::consts::PI / 180.0,
                ha: pool.add_opt(kw.ha.as_deref()),
                va: pool.add_opt(kw.va.as_deref()),
                clip_on: kw.clip_on.map(|b| b as i32).unwrap_or(0),
                fontfamily: pool.add_opt(kw.fontfamily.as_deref()),
                has_bbox: 0,
                bbox_facecolor: std::ptr::null(),
                bbox_edgecolor: std::ptr::null(),
                bbox_linewidth: 0.0,
                bbox_padding: -1.0,
                bbox_boxstyle: std::ptr::null(),
            };
            if let Some(b) = &kw.bbox {
                style.has_bbox = 1;
                style.bbox_facecolor = pool.add_opt(b.facecolor.as_deref());
                style.bbox_edgecolor = pool.add_opt(b.edgecolor.as_deref());
                // mpl bbox lw is in points → px at figure dpi
                // (mirrors applyTextBbox in the pybind bindings).
                style.bbox_linewidth = b.linewidth.unwrap_or(0.0) * dpi / 72.0;
                style.bbox_padding = b.pad.unwrap_or(-1.0);
                if let Some(bs) = &b.boxstyle {
                    let mut s = bs.clone();
                    if let Some(p) = b.pad {
                        if !s.contains("pad") {
                            s.push_str(&format!(",pad={p:.2}"));
                        }
                    }
                    style.bbox_boxstyle = pool.add(&s);
                } else if let Some(p) = b.pad {
                    style.bbox_boxstyle = pool.add(&format!("square,pad={p:.2}"));
                }
            }
            let text_p = pool.add(&kw.text);
            let coord_p = pool.add(&kw.coord);
            check(
                unsafe { vp_axes_text(ax, kw.x, kw.y, text_p, coord_p, &style) },
                "text",
            )?;
        }
        AxesOp::AddPatch(kw) => {
            let mut pool = CStringPool::new();
            let style = VpPatchStyle {
                struct_size: std::mem::size_of::<VpPatchStyle>(),
                facecolor: pool.add_opt(kw.facecolor.as_deref()),
                edgecolor: pool.add_opt(kw.edgecolor.as_deref()),
                linewidth: kw.linewidth.unwrap_or(0.0),
                alpha: kw.alpha.unwrap_or(-1.0),
                hatch: pool.add_opt(kw.hatch.as_deref()),
            };
            check(
                unsafe {
                    vp_axes_add_polygon(ax, kw.xs.as_ptr(), kw.ys.as_ptr(), kw.xs.len(), &style)
                },
                "add_patch",
            )?;
        }
        AxesOp::AxhSpan { y1, y2, color } => {
            let mut pool = CStringPool::new();
            check(
                unsafe {
                    vp_axes_axhspan(ax, *y1, *y2, pool.add_opt(color.as_deref()), std::ptr::null())
                },
                "axhspan",
            )?;
        }
        AxesOp::Grid { on } => {
            check(
                unsafe { vp_axes_set_grid(ax, 3, c"major".as_ptr(), *on as i32) },
                "grid",
            )?;
        }
        AxesOp::SetXTicks(pos) => {
            check(
                unsafe {
                    vp_axes_set_ticks(ax, 0, pos.as_ptr(), pos.len(), std::ptr::null(), 0)
                },
                "set_xticks",
            )?;
        }
    }
    Ok(())
}

// ── Figure ─────────────────────────────────────────────────────────

enum Layout {
    Single,
    Grid { rows: u32, cols: u32, sharex: bool, sharey: bool },
}

#[pyclass(name = "Figure", unsendable)]
struct PyFigure {
    size: RefCell<(f64, f64)>,
    dpi: RefCell<f64>,
    layout: Layout,
    axes: RefCell<Vec<Py<PyAxes>>>,
    pending: RefCell<Vec<(usize, AxesOp)>>,
    adjust: RefCell<Option<[f32; 6]>>,
    autofmt: RefCell<Option<(f32, f32, String)>>, // bottom, rotation, halign
    tight: RefCell<bool>,
    inner: RefCell<Option<NonNull<VpFigure>>>,
    ctx: RefCell<Option<NonNull<VpContext>>>,
    materialized: RefCell<bool>,
}

impl PyFigure {
    fn new(size: (f64, f64), dpi: f64, layout: Layout) -> PyFigure {
        PyFigure {
            size: RefCell::new(size),
            dpi: RefCell::new(dpi),
            layout,
            axes: RefCell::new(Vec::new()),
            pending: RefCell::new(Vec::new()),
            adjust: RefCell::new(None),
            autofmt: RefCell::new(None),
            tight: RefCell::new(false),
            inner: RefCell::new(None),
            ctx: RefCell::new(None),
            materialized: RefCell::new(false),
        }
    }

    fn record(&self, slot: usize, op: AxesOp) {
        self.pending.borrow_mut().push((slot, op));
    }

    fn is_materialized(&self) -> bool {
        *self.materialized.borrow()
    }

    fn inner_ptr(&self) -> Option<*mut VpFigure> {
        self.inner.borrow().map(|p| p.as_ptr())
    }

    fn ctx_ptr(&self) -> Option<*mut VpContext> {
        self.ctx.borrow().map(|p| p.as_ptr())
    }

    /// Create the native figure + axes and replay recorded ops.
    /// Idempotent. Must be called with the GIL held.
    fn materialize(&self, py: Python<'_>) -> PyResult<()> {
        if *self.materialized.borrow() {
            return Ok(());
        }
        let (w_in, h_in) = *self.size.borrow();
        let dpi = *self.dpi.borrow();
        let w_px = (w_in * dpi).round().max(1.0) as u32;
        let h_px = (h_in * dpi).round().max(1.0) as u32;
        let ctx = ctx_for(w_px, h_px)?;
        let fig = unsafe { vp_figure_create(ctx.as_ptr()) };
        if fig.is_null() {
            return Err(vp_err(ctx.as_ptr(), "vp_figure_create"));
        }
        *self.ctx.borrow_mut() = Some(ctx);
        *self.inner.borrow_mut() = unsafe { NonNull::new(fig) };

        match self.layout {
            Layout::Single => {
                let ax = unsafe { vp_figure_default_axes(fig) };
                if ax.is_null() {
                    return Err(vp_err(ctx.as_ptr(), "vp_figure_default_axes"));
                }
                let axes_guard = self.axes.borrow();
                if let Some(pyax) = axes_guard.first() {
                    pyax.bind(py).borrow().set_raw(ax);
                }
            }
            Layout::Grid { rows, cols, sharex, sharey } => {
                let mut arr: *mut *mut VpAxes = std::ptr::null_mut();
                let mut count: usize = 0;
                let rc = unsafe {
                    vp_subplots_create(
                        fig, rows, cols, sharex as i32, sharey as i32,
                        &mut arr, &mut count,
                    )
                };
                if rc != VP_OK || arr.is_null() {
                    return Err(vp_err(ctx.as_ptr(), "vp_subplots_create"));
                }
                let axes_guard = self.axes.borrow();
                for i in 0..count {
                    let ax = unsafe { *arr.add(i) };
                    if let Some(pyax) = axes_guard.get(i) {
                        pyax.bind(py).borrow().set_raw(ax);
                    }
                }
                unsafe { vp_axes_array_destroy(arr) };
            }
        }

        if let Some(preset) = STYLE_PRESET.lock().unwrap().clone() {
            let pcs = CString::new(preset).unwrap();
            let axes_guard = self.axes.borrow();
            for pyax in axes_guard.iter() {
                if let Some(ax) = pyax.bind(py).borrow().raw_ptr() {
                    unsafe { vp_style_use(ax, pcs.as_ptr()) };
                }
            }
        }

        if let Some(a) = *self.adjust.borrow() {
            unsafe {
                vp_figure_subplots_adjust(fig, a[0], a[1], a[2], a[3], a[4], a[5]);
            }
        }
        if let Some((bottom, rotation, halign)) = self.autofmt.borrow().clone() {
            let ha = CString::new(halign).unwrap();
            unsafe { vp_autofmt_xdate(fig, bottom, rotation, ha.as_ptr()) };
        }
        if *self.tight.borrow() {
            unsafe { vp_figure_set_tight_layout(fig, 1) };
        }

        let ops = std::mem::take(&mut *self.pending.borrow_mut());
        for (slot, op) in ops {
            let pyax = {
                let axes_guard = self.axes.borrow();
                axes_guard.get(slot).map(|p| p.clone_ref(py))
            };
            if let Some(pyax) = pyax {
                let raw = pyax.bind(py).borrow().raw_ptr();
                if let Some(ax) = raw {
                    let dpi = *self.dpi.borrow() as f32;
                    apply_op(ax, &op, dpi)
                        .map_err(|e| PyRuntimeError::new_err(format!("volcanoplot: {e}")))?;
                }
            }
        }
        *self.materialized.borrow_mut() = true;
        Ok(())
    }

    fn gca(&self, py: Python<'_>) -> PyResult<Py<PyAxes>> {
        self.axes
            .borrow()
            .first()
            .map(|p| p.clone_ref(py))
            .ok_or_else(|| pyo3::exceptions::PyRuntimeError::new_err("volcanoplot: no axes"))
    }

fn _variants(
    &self,
    py: Python<'_>,
    specs: &Bound<'_, PyAny>,
    dpi: Option<f64>,
    bbox_inches: Option<&str>,
    to_memory: bool,
) -> PyResult<PyObject> {
    self.materialize(py)?;
    let fig = self
        .inner_ptr()
        .ok_or_else(|| pyo3::exceptions::PyRuntimeError::new_err("volcanoplot: not materialized"))?;

    let n = specs.len()?;
    if n == 0 {
        return Err(pyo3::exceptions::PyValueError::new_err(
            "savefig_variants requires at least one spec",
        ));
    }

    let mut pool = CStringPool::new();
    let mut variants: Vec<VpSaveVariant> = Vec::with_capacity(n);
    for i in 0..n {
        let spec = specs.get_item(i)?.downcast::<PyDict>()?.clone();
        let get = |k: &str| -> PyResult<Option<Bound<'_, PyAny>>> {
            Ok(spec.get_item(k)?)
        };
        let opt_str = |k: &str| -> PyResult<Option<String>> {
            match get(k)? {
                None => Ok(None),
                Some(v) if v.is_none() => Ok(None),
                Some(v) => Ok(Some(v.str()?.to_str()?.to_string())),
            }
        };
        let opt_i32 = |k: &str| -> PyResult<Option<i32>> {
            match get(k)? {
                None => Ok(None),
                Some(v) if v.is_none() => Ok(None),
                Some(v) => Ok(Some(v.extract::<i32>()?)),
            }
        };
        let opt_u32 = |k: &str| -> PyResult<Option<u32>> {
            match get(k)? {
                None => Ok(None),
                Some(v) if v.is_none() => Ok(None),
                Some(v) => Ok(Some(v.extract::<u32>()?)),
            }
        };
        let opt_f64 = |k: &str| -> PyResult<Option<f64>> {
            match get(k)? {
                None => Ok(None),
                Some(v) if v.is_none() => Ok(None),
                Some(v) => Ok(Some(v.extract::<f64>()?)),
            }
        };
        let path = opt_str("path")?;
        let fmt = match opt_str("format")? {
            None => 0,
            Some(s) => image_format(&s)?,
        };
        let filter = match opt_str("filter")? {
            None => 0,
            Some(s) => resize_filter(&s)?,
        };
        variants.push(VpSaveVariant {
            struct_size: std::mem::size_of::<VpSaveVariant>(),
            path: path.as_deref().map(|p| pool.add(p)).unwrap_or(std::ptr::null()),
            format: fmt,
            scale: opt_f64("scale")?.unwrap_or(0.0) as f32,
            width: opt_u32("width")?.unwrap_or(0),
            height: opt_u32("height")?.unwrap_or(0),
            filter,
            quality: opt_i32("quality")?.unwrap_or(-1),
            compression_level: opt_i32("compression_level")?.unwrap_or(-1),
            backend: 0,
            metadata: std::ptr::null(),
            metadata_count: 0,
        });
    }

    let options = VpSaveOptions {
        struct_size: std::mem::size_of::<VpSaveOptions>(),
        dpi: dpi.unwrap_or(0.0) as f32,
        transparent: 0,
        tight: if bbox_inches == Some("tight") { 1 } else { 0 },
        pad_inches: -1.0,
        quality: -1,
        compression_level: -1,
        format: 0,
        metadata: std::ptr::null(),
        metadata_count: 0,
        has_facecolor: 0,
        facecolor: [0.0; 4],
        has_edgecolor: 0,
        edgecolor: [0.0; 4],
    };

    let mut results: *mut VpVariantResult = std::ptr::null_mut();
    let mut count: usize = 0;
    let ctx = self.ctx_ptr().unwrap();
    let rc = unsafe {
        if to_memory {
            vp_savefig_variants_memory(
                fig,
                &options,
                variants.as_ptr(),
                variants.len(),
                &mut results,
                &mut count,
            )
        } else {
            vp_savefig_variants(
                fig,
                &options,
                variants.as_ptr(),
                variants.len(),
                &mut results,
                &mut count,
            )
        }
    };
    if rc != VP_OK {
        return Err(vp_err(ctx, "savefig_variants"));
    }

    let out = PyList::empty(py);
    for i in 0..count {
        let r = unsafe { &*results.add(i) };
        let d = PyDict::new(py);
        d.set_item("ok", r.success != 0)?;
        d.set_item("width", r.width)?;
        d.set_item("height", r.height)?;
        d.set_item("bytes", r.bytes)?;
        if r.path.is_null() {
            d.set_item("path", py.None())?;
        } else {
            let s = unsafe { CStr::from_ptr(r.path) }.to_string_lossy().into_owned();
            d.set_item("path", s)?;
        }
        if r.error.is_null() {
            d.set_item("error", py.None())?;
        } else {
            let e = unsafe { CStr::from_ptr(r.error) }.to_string_lossy().into_owned();
            d.set_item("error", e)?;
        }
        if to_memory && !r.data.is_null() {
            let slice = unsafe { std::slice::from_raw_parts(r.data, r.bytes) };
            d.set_item("data", PyBytes::new(py, slice))?;
        } else {
            d.set_item("data", py.None())?;
        }
        out.append(d)?;
    }
    unsafe { vp_variant_results_destroy(results, count) };
    Ok(out.into_any().unbind())
}
}

#[pymethods]
impl PyFigure {
    #[getter]
    fn get_size_inches(&self) -> (f64, f64) {
        *self.size.borrow()
    }

    #[pyo3(signature = (w, h=None))]
    fn set_size_inches(&self, w: f64, h: Option<f64>) -> PyResult<()> {
        if *self.materialized.borrow() {
            return Err(pyo3::exceptions::PyRuntimeError::new_err(
                "volcanoplot: set_size_inches after render is not supported",
            ));
        }
        *self.size.borrow_mut() = (w, h.unwrap_or(w));
        Ok(())
    }

    #[pyo3(signature = (**kwargs))]
    fn subplots_adjust(&self, kwargs: Option<&Bound<'_, PyDict>>) -> PyResult<()> {
        let get = |k: &str| -> f32 {
            kw_get(kwargs, k)
                .and_then(|v| v.extract::<f64>().ok())
                .map(|x| x as f32)
                .unwrap_or(-1.0)
        };
        *self.adjust.borrow_mut() = Some([
            get("left"),
            get("right"),
            get("bottom"),
            get("top"),
            get("wspace"),
            get("hspace"),
        ]);
        Ok(())
    }

    #[pyo3(signature = (*, bottom=0.2, rotation=30.0, ha="right", **_kwargs))]
    fn autofmt_xdate(
        &self,
        bottom: f64,
        rotation: f64,
        ha: &str,
        _kwargs: Option<&Bound<'_, PyDict>>,
    ) -> PyResult<()> {
        *self.autofmt.borrow_mut() =
            Some((bottom as f32, rotation as f32, ha.to_string()));
        Ok(())
    }

    fn tight_layout(&self) -> PyResult<()> {
        *self.tight.borrow_mut() = true;
        Ok(())
    }

    #[getter]
    fn axes(&self, py: Python<'_>) -> PyResult<PyObject> {
        let l = PyList::empty(py);
        for a in self.axes.borrow().iter() {
            l.append(a.clone_ref(py))?;
        }
        Ok(l.into_any().unbind())
    }

    fn _materialize_for_test(&self, py: Python<'_>) -> PyResult<()> {
        self.materialize(py)
    }

    // ── savefig variants ──

    #[pyo3(signature = (specs, *, dpi=None, bbox_inches="tight"))]
    fn savefig_variants(
        &self,
        py: Python<'_>,
        specs: &Bound<'_, PyAny>,
        dpi: Option<f64>,
        bbox_inches: &str,
    ) -> PyResult<PyObject> {
        self._variants(py, specs, dpi, Some(bbox_inches), false)
    }

    #[pyo3(signature = (specs, *, dpi=None, bbox_inches="tight"))]
    fn savefig_variants_memory(
        &self,
        py: Python<'_>,
        specs: &Bound<'_, PyAny>,
        dpi: Option<f64>,
        bbox_inches: &str,
    ) -> PyResult<PyObject> {
        self._variants(py, specs, dpi, Some(bbox_inches), true)
    }
}

fn image_format(s: &str) -> PyResult<i32> {
    Ok(match s.to_ascii_lowercase().as_str() {
        "auto" => 0,
        "png" => 1,
        "webp" => 2,
        "bmp" => 3,
        "raw" => 4,
        "jpg" | "jpeg" => 5,
        "tiff" | "tif" => 6,
        "pdf" => 7,
        "svg" => 8,
        "eps" => 9,
        "pgf" => 10,
        other => {
            return Err(pyo3::exceptions::PyValueError::new_err(format!(
                "volcanoplot: unknown image format '{other}'"
            )))
        }
    })
}

fn resize_filter(s: &str) -> PyResult<i32> {
    Ok(match s.to_ascii_lowercase().as_str() {
        "bilinear" => 0,
        "nearest" => 1,
        "box" => 2,
        "hamming" => 3,
        "bicubic" => 4,
        "lanczos" => 5,
        other => {
            return Err(pyo3::exceptions::PyValueError::new_err(format!(
                "volcanoplot: unknown resize filter '{other}'"
            )))
        }
    })
}


/// mpl set_xlim/set_ylim arg resolution: positional scalars, a single
/// (lo, hi) iterable, or left=/right= (x) / bottom=/top= (y) kwargs.
/// `lo_kw`/`hi_kw` are the kwarg names for this axis.
fn lim_pair(
    py: Python<'_>,
    args: &Bound<'_, PyTuple>,
    kwargs: Option<&Bound<'_, PyDict>>,
    lo_kw: &str,
    hi_kw: &str,
) -> PyResult<(Option<f64>, Option<f64>)> {
    let mut vals: Vec<Option<f64>> = Vec::new();
    let mut seq_obj: Option<Bound<'_, PyAny>> = None;
    for i in 0..args.len().min(2) {
        let a = args.get_item(i)?;
        match scalar_f64(py, &a) {
            Ok(v) => vals.push(v),
            Err(_) => {
                seq_obj = Some(a);
                break;
            }
        }
    }
    if let Some(obj) = seq_obj {
        // single iterable arg → (lo, hi) sequence (list/tuple/ndarray)
        let mut pair: Option<(f64, f64)> = None;
        if let Ok(seq) = obj.downcast::<PyList>() {
            let items: Vec<Bound<'_, PyAny>> = seq.iter().collect();
            if items.len() == 2 {
                pair = Some((
                    scalar_f64(py, &items[0])?.unwrap_or(f64::NAN),
                    scalar_f64(py, &items[1])?.unwrap_or(f64::NAN),
                ));
            }
        } else if let Ok(t) = obj.downcast::<PyTuple>() {
            if t.len() == 2 {
                pair = Some((
                    scalar_f64(py, &t.get_item(0)?)?.unwrap_or(f64::NAN),
                    scalar_f64(py, &t.get_item(1)?)?.unwrap_or(f64::NAN),
                ));
            }
        } else {
            // numpy array / other sequence
            if let Ok(np) = py.import("numpy") {
                if let Ok(arr) = np.call_method1("asarray", (&obj,)) {
                    if let Ok(flat) = arr.call_method0("ravel") {
                        if let Ok(tl) = flat.call_method0("tolist") {
                            if let Ok(v) = tl.extract::<Vec<f64>>() {
                                if v.len() == 2 {
                                    pair = Some((v[0], v[1]));
                                }
                            }
                        }
                    }
                }
            }
        }
        match pair {
            Some((lo, hi)) => vals = vec![Some(lo), Some(hi)],
            None => {
                return Err(pyo3::exceptions::PyTypeError::new_err(
                    "volcanoplot: set lim args must be scalars or a (lo, hi) sequence",
                ))
            }
        }
    }
    let lo = match kw_get(kwargs, lo_kw) {
        Some(v) => scalar_f64(py, &v)?,
        None => vals.get(0).copied().flatten(),
    };
    let hi = match kw_get(kwargs, hi_kw) {
        Some(v) => scalar_f64(py, &v)?,
        None => vals.get(1).copied().flatten(),
    };
    Ok((lo, hi))
}

// ── Axes ───────────────────────────────────────────────────────────

#[pyclass(name = "Axes", unsendable)]
struct PyAxes {
    this: RefCell<Option<Py<PyAxes>>>,
    fig: Py<PyFigure>,
    slot: usize,
    raw: RefCell<Option<NonNull<VpAxes>>>,
}

impl PyAxes {
    fn this(&self, py: Python<'_>) -> PyResult<Py<PyAxes>> {
        self.this
            .borrow()
            .as_ref()
            .map(|p| p.clone_ref(py))
            .ok_or_else(|| pyo3::exceptions::PyRuntimeError::new_err("volcanoplot: axes not bound"))
    }

    fn raw_ptr(&self) -> Option<*mut VpAxes> {
        self.raw.borrow().map(|p| p.as_ptr())
    }

    fn set_raw(&self, ax: *mut VpAxes) {
        *self.raw.borrow_mut() = unsafe { NonNull::new(ax) };
    }

    /// Record op for deferred replay (pre-materialization).
    fn push(&self, fig: &PyFigure, op: AxesOp) -> PyResult<()> {
        if fig.is_materialized() {
            return Err(pyo3::exceptions::PyRuntimeError::new_err(
                "volcanoplot: internal op ordering error",
            ));
        }
        fig.record(self.slot, op);
        Ok(())
    }

    /// Dispatch: defer before materialization, apply after.
    fn dispatch(&self, py: Python<'_>, op: AxesOp) -> PyResult<()> {
        let fig_bound = self.fig.bind(py);
        let materialized = fig_bound.borrow().is_materialized();
        if materialized {
            let raw = self.raw_ptr().ok_or_else(|| {
                pyo3::exceptions::PyRuntimeError::new_err("volcanoplot: axes has no native handle")
            })?;
            let dpi = *self.fig.bind(py).borrow().dpi.borrow() as f32;
            apply_op(raw, &op, dpi)
                .map_err(|e| PyRuntimeError::new_err(format!("volcanoplot: {e}")))
        } else {
            let fig = fig_bound.borrow();
            self.push(&fig, op)
        }
    }
}

#[pymethods]
impl PyAxes {

    #[pyo3(signature = (x, y, **kwargs))]
    fn plot(
        &self,
        py: Python<'_>,
        x: &Bound<'_, PyAny>,
        y: &Bound<'_, PyAny>,
        kwargs: Option<&Bound<'_, PyDict>>,
    ) -> PyResult<()> {
        let (xs, x_is_date) = series_data(py, x)?;
        let (ys, _) = series_data(py, y)?;
        if xs.len() != ys.len() {
            return Err(pyo3::exceptions::PyValueError::new_err(
                "volcanoplot: x and y must have the same length",
            ));
        }
        let kw = LineKw {
            color: opt_color(kw_get(kwargs, "color").as_ref())?,
            linewidth: kw_f64(kwargs, "linewidth")?.map(|v| v as f32),
            linestyle: kw_str(kwargs, "linestyle")?,
            label: kw_str(kwargs, "label")?,
            marker: kw_str(kwargs, "marker")?,
            markersize: kw_f64(kwargs, "markersize")?.map(|v| v as f32),
            alpha: kw_f64(kwargs, "alpha")?.map(|v| v as f32),
            clip_on: kw_bool(kwargs, "clip_on")?,
        };
        self.dispatch(py, AxesOp::Plot { xs, ys, date_x: x_is_date, kw })
    }

    #[pyo3(signature = (x, y, **kwargs))]
    fn scatter(
        &self,
        py: Python<'_>,
        x: &Bound<'_, PyAny>,
        y: &Bound<'_, PyAny>,
        kwargs: Option<&Bound<'_, PyDict>>,
    ) -> PyResult<()> {
        let (xs, _) = series_data(py, x)?;
        let (ys, _) = series_data(py, y)?;
        if xs.len() != ys.len() {
            return Err(pyo3::exceptions::PyValueError::new_err(
                "volcanoplot: x and y must have the same length",
            ));
        }
        let mut point_colors = None;
        let mut color = opt_color(kw_get(kwargs, "color").as_ref())?;
        if let Some(cobj) = kw_get(kwargs, "c") {
            if !cobj.is_none() {
                if let Ok(s) = cobj.extract::<String>() {
                    if color.is_none() {
                        color = Some(s);
                    }
                } else {
                    let np = py.import("numpy")?;
                    let arr = np.call_method1("asarray", (&cobj,))?;
                    let n = arr.len()?;
                    let mut cols = Vec::with_capacity(n);
                    for i in 0..n {
                        let item = arr.get_item(i)?;
                        let cs = color_string(&item)?.ok_or_else(|| {
                            pyo3::exceptions::PyValueError::new_err(
                                "volcanoplot: invalid point color",
                            )
                        })?;
                        cols.push(cs);
                    }
                    point_colors = Some(cols);
                }
            }
        }
        let kw = ScatterKw {
            color,
            size: kw_f64(kwargs, "s")?
                .or_else(|| kw_f64(kwargs, "size").unwrap_or(None))
                .map(|v| v as f32),
            point_colors,
            marker: kw_str(kwargs, "marker")?,
            edgecolor: opt_color(kw_get(kwargs, "edgecolors").as_ref())?,
            facecolor: opt_color(kw_get(kwargs, "facecolors").as_ref())?,
            edgewidth: kw_f64(kwargs, "linewidths")?
                .or_else(|| kw_f64(kwargs, "linewidth").unwrap_or(None))
                .map(|v| v as f32),
            alpha: kw_f64(kwargs, "alpha")?.map(|v| v as f32),
            label: kw_str(kwargs, "label")?,
            clip_on: kw_bool(kwargs, "clip_on")?,
        };
        self.dispatch(py, AxesOp::Scatter { xs, ys, kw })
    }

    #[pyo3(signature = (*args, **kwargs))]
    fn set_xlim(
        &self,
        py: Python<'_>,
        args: &Bound<'_, PyTuple>,
        kwargs: Option<&Bound<'_, PyDict>>,
    ) -> PyResult<()> {
        let (lo, hi) = lim_pair(py, args, kwargs, "left", "right")?;
        self.dispatch(py, AxesOp::SetXLim { lo, hi })
    }

    #[pyo3(signature = (*args, **kwargs))]
    fn set_ylim(
        &self,
        py: Python<'_>,
        args: &Bound<'_, PyTuple>,
        kwargs: Option<&Bound<'_, PyDict>>,
    ) -> PyResult<()> {
        let (lo, hi) = lim_pair(py, args, kwargs, "bottom", "top")?;
        self.dispatch(py, AxesOp::SetYLim { lo, hi })
    }

    fn set_title(&self, py: Python<'_>, text: &Bound<'_, PyAny>) -> PyResult<()> {
        let s = text.str()?.to_str()?.to_string();
        self.dispatch(py, AxesOp::SetTitle(s))
    }

    fn set_xlabel(&self, py: Python<'_>, text: &Bound<'_, PyAny>) -> PyResult<()> {
        let s = text.str()?.to_str()?.to_string();
        self.dispatch(py, AxesOp::SetXLabel(s))
    }

    fn set_ylabel(&self, py: Python<'_>, text: &Bound<'_, PyAny>) -> PyResult<()> {
        let s = text.str()?.to_str()?.to_string();
        self.dispatch(py, AxesOp::SetYLabel(s))
    }

    #[pyo3(signature = (**kwargs))]
    fn legend(&self, py: Python<'_>, kwargs: Option<&Bound<'_, PyDict>>) -> PyResult<()> {
        let mut anchor = None;
        if let Some(b) = kw_get(kwargs, "bbox_to_anchor") {
            if !b.is_none() {
                let np = py.import("numpy")?;
                let arr = np.call_method1("asarray", (&b,))?;
                let flat: Vec<f64> = arr
                    .call_method0("ravel")?
                    .call_method0("tolist")?
                    .extract()?;
                match flat.len() {
                    2 => anchor = Some((flat[0] as f32, flat[1] as f32, -1.0, -1.0)),
                    4 => anchor = Some((
                        flat[0] as f32,
                        flat[1] as f32,
                        flat[2] as f32,
                        flat[3] as f32,
                    )),
                    _ => {
                        return Err(pyo3::exceptions::PyValueError::new_err(
                            "volcanoplot: bbox_to_anchor must have 2 or 4 elements",
                        ))
                    }
                }
            }
        }
        let kw = LegendKw {
            location: kw_str(kwargs, "loc")?,
            title: kw_str(kwargs, "title")?,
            ncols: kw_f64(kwargs, "ncol")?.map(|v| v as i32),
            fontsize: kw_f64(kwargs, "fontsize")?.map(|v| v as f32),
            framealpha: kw_f64(kwargs, "framealpha")?.map(|v| v as f32),
            facecolor: opt_color(kw_get(kwargs, "facecolor").as_ref())?,
            edgecolor: opt_color(kw_get(kwargs, "edgecolor").as_ref())?,
            frameon: kw_bool(kwargs, "frameon")?,
            reverse: kw_bool(kwargs, "reverse")?,
            anchor,
            borderaxespad: kw_f64(kwargs, "borderaxespad")?.map(|v| v as f32),
        };
        self.dispatch(py, AxesOp::Legend(kw))
    }

    #[pyo3(signature = (x, y, s, **kwargs))]
    fn text(
        &self,
        py: Python<'_>,
        x: f64,
        y: f64,
        s: &Bound<'_, PyAny>,
        kwargs: Option<&Bound<'_, PyDict>>,
    ) -> PyResult<()> {
        let mut coord = "data".to_string();
        if let Some(t) = kw_get(kwargs, "transform") {
            if !t.is_none() {
                if let Ok(c) = t.getattr("_vp_coord") {
                    coord = c.str()?.to_str()?.to_string();
                }
            }
        }
        let mut bbox = None;
        if let Some(b) = kw_get(kwargs, "bbox") {
            if !b.is_none() {
                let d = b.downcast::<PyDict>()?;
                let bget = |k: &str| -> PyResult<Option<Bound<'_, PyAny>>> {
                    Ok(d.get_item(k)?)
                };
                let bs = match bget("boxstyle")? {
                    Some(v) if !v.is_none() => Some(v.str()?.to_str()?.to_string()),
                    _ => None,
                };
                let pad = match bget("pad")? {
                    Some(v) if !v.is_none() => Some(v.extract::<f64>()?),
                    _ => None,
                };
                let lw_pt = match bget("linewidth")?.or(bget("lw")?) {
                    Some(v) if !v.is_none() => Some(v.extract::<f64>()?),
                    _ => None,
                };
                let lw_px = lw_pt.map(|v| v as f32);
                bbox = Some(BBoxKw {
                    facecolor: opt_color(bget("facecolor")?.as_ref())?,
                    edgecolor: opt_color(bget("edgecolor")?.as_ref())?,
                    linewidth: lw_px,
                    boxstyle: bs,
                    pad: pad.map(|v| v as f32),
                });
            }
        }
        let ha = kw_str(kwargs, "ha")?.or_else(|| kw_str(kwargs, "horizontalalignment").unwrap_or(None));
        let va = kw_str(kwargs, "va")?.or_else(|| kw_str(kwargs, "verticalalignment").unwrap_or(None));
        let kw = TextKw {
            x: x as f32,
            y: y as f32,
            text: s.str()?.to_str()?.to_string(),
            coord,
            fontsize: kw_f64(kwargs, "fontsize")?.map(|v| v as f32),
            color: opt_color(kw_get(kwargs, "color").as_ref())?,
            rotation_deg: kw_f64(kwargs, "rotation")?.map(|v| v as f32),
            ha,
            va,
            fontfamily: kw_str(kwargs, "fontfamily")?,
            clip_on: kw_bool(kwargs, "clip_on")?,
            bbox,
        };
        self.dispatch(py, AxesOp::Text(kw))
    }

    fn add_patch(&self, py: Python<'_>, patch: &Bound<'_, PyAny>) -> PyResult<()> {
        // Reads the _vp_* attributes exposed by patches.Polygon.
        let xs: Vec<f32> = patch.getattr("_vp_xs")?.extract()?;
        let ys: Vec<f32> = patch.getattr("_vp_ys")?.extract()?;
        let get_opt_str = |k: &str| -> PyResult<Option<String>> {
            let v = patch.getattr(k)?;
            if v.is_none() {
                Ok(None)
            } else {
                Ok(Some(v.str()?.to_str()?.to_string()))
            }
        };
        let get_opt_f32 = |k: &str| -> PyResult<Option<f32>> {
            let v = patch.getattr(k)?;
            if v.is_none() {
                Ok(None)
            } else {
                Ok(Some(v.extract::<f32>()?))
            }
        };
        let kw = PatchKw {
            xs,
            ys,
            facecolor: get_opt_str("_vp_facecolor")?,
            edgecolor: get_opt_str("_vp_edgecolor")?,
            linewidth: get_opt_f32("_vp_linewidth")?,
            alpha: get_opt_f32("_vp_alpha")?,
            hatch: get_opt_str("_vp_hatch")?,
        };
        self.dispatch(py, AxesOp::AddPatch(kw))
    }

    #[pyo3(signature = (ymin, ymax, **kwargs))]
    fn axhspan(
        &self,
        py: Python<'_>,
        ymin: f64,
        ymax: f64,
        kwargs: Option<&Bound<'_, PyDict>>,
    ) -> PyResult<()> {
        let color = opt_color(kw_get(kwargs, "color").as_ref())?;
        self.dispatch(py, AxesOp::AxhSpan { y1: ymin as f32, y2: ymax as f32, color })
    }

    #[pyo3(signature = (flag=true, **_kwargs))]
    fn grid(&self, py: Python<'_>, flag: bool, _kwargs: Option<&Bound<'_, PyDict>>) -> PyResult<()> {
        self.dispatch(py, AxesOp::Grid { on: flag })
    }

    fn set_xticks(&self, py: Python<'_>, ticks: &Bound<'_, PyAny>) -> PyResult<()> {
        let (vals, _) = series_data_f64(py, ticks)?;
        self.dispatch(py, AxesOp::SetXTicks(vals))
    }

    fn _ticks(&self, py: Python<'_>, axis: i32) -> PyResult<Vec<f64>> {
        self.fig.bind(py).borrow().materialize(py)?;
        let raw = self.raw_ptr().ok_or_else(|| {
            pyo3::exceptions::PyRuntimeError::new_err("volcanoplot: axes has no native handle")
        })?;
        let mut count: usize = 0;
        unsafe { vp_axes_get_ticks(raw, axis, std::ptr::null_mut(), 0, &mut count) };
        let mut buf = vec![0.0f64; count.max(1)];
        unsafe { vp_axes_get_ticks(raw, axis, buf.as_mut_ptr(), buf.len(), &mut count) };
        buf.truncate(count);
        Ok(buf)
    }

    fn get_xticks(&self, py: Python<'_>) -> PyResult<PyObject> {
        let buf = self._ticks(py, 0)?;
        Ok(PyList::new(py, buf)?.into_any().unbind())
    }

    fn get_yticks(&self, py: Python<'_>) -> PyResult<PyObject> {
        let buf = self._ticks(py, 1)?;
        Ok(PyList::new(py, buf)?.into_any().unbind())
    }

    fn _ticklabels(&self, py: Python<'_>, axis: i32) -> PyResult<PyObject> {
        self.fig.bind(py).borrow().materialize(py)?;
        let n = self._ticks(py, axis)?.len().max(1);
        let this = self.this(py)?;
        let l = PyList::empty(py);
        for _ in 0..n {
            l.append(Py::new(
                py,
                TickLabelRef {
                    axes: this.clone_ref(py),
                    axis,
                },
            )?)?;
        }
        Ok(l.into_any().unbind())
    }

    fn get_xticklabels(&self, py: Python<'_>) -> PyResult<PyObject> {
        self._ticklabels(py, 0)
    }

    fn get_yticklabels(&self, py: Python<'_>) -> PyResult<PyObject> {
        self._ticklabels(py, 1)
    }

    #[getter]
    fn xaxis(&self, py: Python<'_>) -> PyResult<Py<AxisRef>> {
        Py::new(
            py,
            AxisRef {
                axes: self.this(py)?,
                axis: 0,
            },
        )
        .map_err(Into::into)
    }

    #[getter]
    fn yaxis(&self, py: Python<'_>) -> PyResult<Py<AxisRef>> {
        Py::new(
            py,
            AxisRef {
                axes: self.this(py)?,
                axis: 1,
            },
        )
        .map_err(Into::into)
    }

    #[getter]
    fn transAxes(&self, py: Python<'_>) -> PyResult<Py<TransformRef>> {
        Py::new(py, TransformRef { coord: "axes" }).map_err(Into::into)
    }

    #[getter]
    fn transData(&self, py: Python<'_>) -> PyResult<Py<TransformRef>> {
        Py::new(py, TransformRef { coord: "data" }).map_err(Into::into)
    }
}

// ── Axis proxy (xaxis/yaxis) ───────────────────────────────────────

#[pyclass(name = "_Axis", unsendable)]
struct AxisRef {
    axes: Py<PyAxes>,
    axis: i32, // 0=x, 1=y
}

#[pymethods]
impl AxisRef {
    fn set_major_formatter(&self, py: Python<'_>, fmt: &Bound<'_, PyAny>) -> PyResult<()> {
        let kind = fmt
            .getattr("_vp_kind")
            .and_then(|k| k.extract::<String>())
            .map_err(|_| {
                pyo3::exceptions::PyTypeError::new_err(
                    "volcanoplot: unsupported formatter",
                )
            })?;
        // Materialize now: formatter installation needs the native axes.
        // All VolcanoPlots call sites set the final size before formatters.
        self.axes.bind(py).borrow().fig.bind(py).borrow().materialize(py)?;
        let ax = self.axes.bind(py);
        let raw = ax.borrow().raw_ptr().ok_or_else(|| {
            pyo3::exceptions::PyRuntimeError::new_err("volcanoplot: axes has no native handle")
        })?;
        let mut pool = CStringPool::new();
        match kind.as_str() {
            "date" => {
                let s: String = fmt.getattr("_vp_date_fmt")?.extract()?;
                let p = pool.add(&s);
                let rc = unsafe { vp_axes_set_date_formatter(raw, self.axis, p) };
                if rc != VP_OK {
                    return Err(pyo3::exceptions::PyRuntimeError::new_err(
                        "volcanoplot: set_date_formatter failed",
                    ));
                }
            }
            "auto" => {
                unsafe { vp_axes_set_auto_date_formatter(raw, self.axis) };
            }
            "concise" => {
                unsafe { vp_axes_set_concise_date_formatter(raw, self.axis) };
            }
            "func" => {
                let callable: Py<PyAny> = fmt.getattr("_vp_callable")?.extract()?;
                let boxed = Box::new(callable);
                let ud = Box::into_raw(boxed) as *mut c_void;
                // The boxed Py<PyAny> is intentionally leaked: the C++
                // formatter may outlive this call (it lives with the
                // axes). Formatters are few per figure.
                unsafe {
                    vp_axes_set_tick_formatter(
                        raw,
                        self.axis,
                        0,
                        Some(tick_formatter_trampoline),
                        ud,
                    )
                };
            }
            _ => {
                return Err(pyo3::exceptions::PyTypeError::new_err(
                    "volcanoplot: unsupported formatter kind",
                ))
            }
        }
        Ok(())
    }

    fn set_minor_formatter(&self, _py: Python<'_>, _fmt: &Bound<'_, PyAny>) -> PyResult<()> {
        Ok(())
    }
}

/// mpl tick-label proxy returned by get_xticklabels; carries the axes +
/// axis index so `vp.setp` can apply rotation/alignment.
#[pyclass(name = "_TickLabel", unsendable)]
struct TickLabelRef {
    #[pyo3(get)]
    axes: Py<PyAxes>,
    #[pyo3(get)]
    axis: i32,
}

#[pyclass(name = "_Transform", unsendable)]
struct TransformRef {
    #[pyo3(get, name = "_vp_coord")]
    coord: &'static str,
}

// ── FuncFormatter trampoline ───────────────────────────────────────

unsafe extern "C" fn tick_formatter_trampoline(
    value: f64,
    user_data: *mut c_void,
    buf: *mut c_char,
    buf_len: usize,
) {
    if buf.is_null() || buf_len == 0 {
        return;
    }
    unsafe { *buf = 0 };
    let pyobj = unsafe { &*(user_data as *const Py<PyAny>) };
    Python::with_gil(|py| {
        let bound = pyobj.bind(py);
        if let Ok(v) = bound.call1((value,)) {
            if let Ok(s) = v.str() {
                if let Ok(st) = s.to_str() {
                    let bytes = st.as_bytes();
                    let n = bytes.len().min(buf_len - 1);
                    unsafe {
                        std::ptr::copy_nonoverlapping(bytes.as_ptr(), buf as *mut u8, n);
                        *buf.add(n) = 0;
                    }
                }
            }
        }
    });
}

// ── Formatter / patch classes ──────────────────────────────────────

#[pyclass(name = "DateFormatter", module = "volcanoplot_capi.dates")]
struct DateFormatter {
    fmt: String,
}

#[pymethods]
impl DateFormatter {
    #[new]
    fn py_new(fmt: &str) -> Self {
        DateFormatter { fmt: fmt.to_string() }
    }

    #[getter]
    fn _vp_kind(&self) -> &'static str {
        "date"
    }
    #[getter]
    fn _vp_date_fmt(&self) -> &str {
        &self.fmt
    }
}

#[pyclass(name = "AutoDateFormatter", module = "volcanoplot_capi.dates")]
struct AutoDateFormatter;

#[pymethods]
impl AutoDateFormatter {
    #[new]
    fn py_new() -> Self {
        AutoDateFormatter
    }
    #[getter]
    fn _vp_kind(&self) -> &'static str {
        "auto"
    }
}

#[pyclass(name = "ConciseDateFormatter", module = "volcanoplot_capi.dates")]
struct ConciseDateFormatter;

#[pymethods]
impl ConciseDateFormatter {
    #[new]
    fn py_new() -> Self {
        ConciseDateFormatter
    }
    #[getter]
    fn _vp_kind(&self) -> &'static str {
        "concise"
    }
}

#[pyclass(name = "FuncFormatter", module = "volcanoplot_capi.ticker")]
struct FuncFormatter {
    callable: Py<PyAny>,
}

#[pymethods]
impl FuncFormatter {
    #[new]
    fn py_new(callable: Py<PyAny>) -> Self {
        FuncFormatter { callable }
    }

    #[getter]
    fn _vp_kind(&self) -> &'static str {
        "func"
    }
    #[getter]
    fn _vp_callable(&self) -> Py<PyAny> {
        // Caller binds with py; Py<PyAny> clone needs GIL — use
        // Python::with_gil inside getter instead.
        Python::with_gil(|py| self.callable.clone_ref(py))
    }
}

#[pyclass(name = "Polygon", module = "volcanoplot_capi.patches")]
struct Polygon {
    xs: Vec<f32>,
    ys: Vec<f32>,
    facecolor: Option<String>,
    edgecolor: Option<String>,
    linewidth: Option<f32>,
    alpha: Option<f32>,
    hatch: Option<String>,
}

#[pymethods]
impl Polygon {
    #[new]
    #[pyo3(signature = (xy, *, closed=true, **kwargs))]
    fn py_new(
        py: Python<'_>,
        xy: &Bound<'_, PyAny>,
        closed: bool,
        kwargs: Option<&Bound<'_, PyDict>>,
    ) -> PyResult<Self> {
        let _ = closed;
        let np = py.import("numpy")?;
        let arr = np.call_method1("asarray", (xy,))?;
        let shape = arr.getattr("shape")?;
        let dims: Vec<usize> = shape.extract()?;
        let (mut xs, mut ys) = (Vec::new(), Vec::new());
        if dims.len() == 2 && dims[1] == 2 {
            let flat: Vec<f64> = arr
                .call_method0("ravel")?
                .call_method0("tolist")?
                .extract()?;
            for pair in flat.chunks_exact(2) {
                xs.push(pair[0] as f32);
                ys.push(pair[1] as f32);
            }
        } else {
            return Err(pyo3::exceptions::PyValueError::new_err(
                "volcanoplot: Polygon xy must have shape (n, 2)",
            ));
        }
        // mpl `color=` sets both face and edge.
        let color = opt_color(kw_get(kwargs, "color").as_ref())?;
        let fc_obj = kw_get(kwargs, "facecolor").or_else(|| kw_get(kwargs, "fc"));
        let ec_obj = kw_get(kwargs, "edgecolor").or_else(|| kw_get(kwargs, "ec"));
        let facecolor = match fc_obj {
            Some(v) if !v.is_none() => color_string(&v)?,
            _ => color.clone(),
        };
        let edgecolor = match ec_obj {
            Some(v) if !v.is_none() => color_string(&v)?,
            _ => color,
        };
        Ok(Polygon {
            xs,
            ys,
            facecolor,
            edgecolor,
            linewidth: kw_f64(kwargs, "linewidth")?
                .or_else(|| kw_f64(kwargs, "lw").unwrap_or(None))
                .map(|v| v as f32),
            alpha: kw_f64(kwargs, "alpha")?.map(|v| v as f32),
            hatch: kw_str(kwargs, "hatch")?,
        })
    }

    #[getter]
    fn _vp_xs(&self) -> Vec<f32> {
        self.xs.clone()
    }
    #[getter]
    fn _vp_ys(&self) -> Vec<f32> {
        self.ys.clone()
    }
    #[getter]
    fn _vp_facecolor(&self) -> Option<&str> {
        self.facecolor.as_deref()
    }
    #[getter]
    fn _vp_edgecolor(&self) -> Option<&str> {
        self.edgecolor.as_deref()
    }
    #[getter]
    fn _vp_linewidth(&self) -> Option<f32> {
        self.linewidth
    }
    #[getter]
    fn _vp_alpha(&self) -> Option<f32> {
        self.alpha
    }
    #[getter]
    fn _vp_hatch(&self) -> Option<&str> {
        self.hatch.as_deref()
    }
}

// ── Module-level functions ─────────────────────────────────────────

fn parse_figsize(v: Option<&Bound<'_, PyAny>>) -> PyResult<(f64, f64)> {
    match v {
        None => Ok((6.4, 4.8)),
        Some(v) => {
            let t = v.downcast::<PyTuple>()?;
            if t.len() != 2 {
                return Err(pyo3::exceptions::PyValueError::new_err(
                    "figsize must be (w, h)",
                ));
            }
            Ok((
                t.get_item(0)?.extract::<f64>()?,
                t.get_item(1)?.extract::<f64>()?,
            ))
        }
    }
}

fn make_figure(
    py: Python<'_>,
    size: (f64, f64),
    dpi: f64,
    layout: Layout,
) -> PyResult<(Py<PyFigure>, Vec<Py<PyAxes>>)> {
    let n = match layout {
        Layout::Single => 1usize,
        Layout::Grid { rows, cols, .. } => (rows * cols) as usize,
    };
    let fig = Py::new(py, PyFigure::new(size, dpi, layout))?;
    let mut axes = Vec::with_capacity(n);
    for i in 0..n {
        let ax = Py::new(
            py,
            PyAxes {
                this: RefCell::new(None),
                fig: fig.clone_ref(py),
                slot: i,
                raw: RefCell::new(None),
            },
        )?;
        *ax.borrow(py).this.borrow_mut() = Some(ax.clone_ref(py));
        axes.push(ax);
    }
    {
        let fig_ref = fig.borrow(py);
        let mut slot = fig_ref.axes.borrow_mut();
        for a in axes.iter() {
            slot.push(a.clone_ref(py));
        }
    }
    Ok((fig, axes))
}

#[pyfunction]
#[pyo3(signature = (*, figsize=None, dpi=None, **_kwargs))]
fn figure(
    py: Python<'_>,
    figsize: Option<&Bound<'_, PyAny>>,
    dpi: Option<f64>,
    _kwargs: Option<&Bound<'_, PyDict>>,
) -> PyResult<Py<PyFigure>> {
    let size = parse_figsize(figsize)?;
    let (fig, _axes) = make_figure(py, size, dpi.unwrap_or(100.0), Layout::Single)?;
    *CURRENT_FIG.lock().unwrap() = Some(fig.clone_ref(py));
    Ok(fig)
}

#[pyfunction]
#[pyo3(signature = (rows=1, cols=1, *, sharex=false, sharey=false, figsize=None, dpi=None, **_kwargs))]
fn subplots(
    py: Python<'_>,
    rows: u32,
    cols: u32,
    sharex: bool,
    sharey: bool,
    figsize: Option<&Bound<'_, PyAny>>,
    dpi: Option<f64>,
    _kwargs: Option<&Bound<'_, PyDict>>,
) -> PyResult<PyObject> {
    let size = parse_figsize(figsize)?;
    let (fig, axes) = make_figure(
        py,
        size,
        dpi.unwrap_or(100.0),
        Layout::Grid { rows, cols, sharex, sharey },
    )?;
    *CURRENT_FIG.lock().unwrap() = Some(fig.clone_ref(py));
    let second: PyObject = if rows * cols == 1 {
        axes.into_iter().next().unwrap().into_any()
    } else {
        let list = PyList::empty(py);
        for a in axes {
            list.append(a)?;
        }
        list.into_any().unbind()
    };
    Ok(PyTuple::new(py, [fig.into_any(), second])?.into_any().unbind())
}

#[pyfunction]
fn gca(py: Python<'_>) -> PyResult<Py<PyAxes>> {
    let guard = CURRENT_FIG.lock().unwrap();
    let fig = guard.as_ref().ok_or_else(|| {
        pyo3::exceptions::PyRuntimeError::new_err("volcanoplot: no current figure")
    })?;
    fig.bind(py).borrow().gca(py)
}

#[pyfunction]
#[pyo3(signature = (obj, **kwargs))]
fn setp(
    py: Python<'_>,
    obj: &Bound<'_, PyAny>,
    kwargs: Option<&Bound<'_, PyDict>>,
) -> PyResult<()> {
    // Supports lists of _TickLabel (from get_xticklabels) — applies
    // tick-label rotation/alignment to the underlying axes.
    let rotation = kw_f64(kwargs, "rotation")?;
    let ha = kw_str(kwargs, "ha")?;
    if rotation.is_none() && ha.is_none() {
        return Ok(());
    }
    let items: Vec<Bound<'_, PyAny>> = if let Ok(l) = obj.downcast::<PyList>() {
        l.iter().collect()
    } else if let Ok(t) = obj.downcast::<PyTuple>() {
        t.iter().collect()
    } else {
        vec![obj.clone()]
    };
    let mut seen: Vec<(usize, i32)> = Vec::new();
    for item in items {
        let axes_obj = item.getattr("axes")?;
        let axis: i32 = item.getattr("axis")?.extract()?;
        let key = (axes_obj.as_ptr() as usize, axis);
        if seen.contains(&key) {
            continue;
        }
        seen.push(key);
        let ax_py: Py<PyAxes> = axes_obj.extract()?;
        let ax = ax_py.bind(py);
        ax.borrow().fig.bind(py).borrow().materialize(py)?;
        let raw = ax.borrow().raw_ptr().ok_or_else(|| {
            pyo3::exceptions::PyRuntimeError::new_err("volcanoplot: axes has no native handle")
        })?;
        if let Some(deg) = rotation {
            let ha_c = ha.as_deref().unwrap_or("right");
            let mut pool = CStringPool::new();
            let p = pool.add(ha_c);
            unsafe { vp_axes_set_tick_label_rotation(raw, axis, deg as f32, p) };
        }
    }
    Ok(())
}

#[pyfunction]
fn close(fig: &Bound<'_, PyFigure>) -> PyResult<()> {
    let fref = fig.borrow();
    if let (Some(figp), Some(ctx)) = (fref.inner_ptr(), fref.ctx_ptr()) {
        unsafe { vp_figure_destroy(ctx, figp) };
        *fref.inner.borrow_mut() = None;
        *fref.ctx.borrow_mut() = None;
        *fref.materialized.borrow_mut() = false;
    }
    Ok(())
}

#[pyfunction]
fn use_style(name: &str) -> PyResult<()> {
    *STYLE_PRESET.lock().unwrap() = Some(name.to_string());
    Ok(())
}

#[pyfunction]
fn style_reset() -> PyResult<()> {
    *STYLE_PRESET.lock().unwrap() = None;
    Ok(())
}

#[pymodule]
fn volcanoplot_capi(m: &Bound<'_, PyModule>) -> PyResult<()> {
    m.add_class::<PyFigure>()?;
    m.add_class::<PyAxes>()?;
    m.add_class::<AxisRef>()?;
    m.add_class::<TickLabelRef>()?;
    m.add_class::<TransformRef>()?;

    let dates = PyModule::new(m.py(), "dates")?;
    dates.add_class::<DateFormatter>()?;
    dates.add_class::<AutoDateFormatter>()?;
    dates.add_class::<ConciseDateFormatter>()?;
    m.add_submodule(&dates)?;

    let ticker = PyModule::new(m.py(), "ticker")?;
    ticker.add_class::<FuncFormatter>()?;
    m.add_submodule(&ticker)?;

    let patches = PyModule::new(m.py(), "patches")?;
    patches.add_class::<Polygon>()?;
    m.add_submodule(&patches)?;

    let style = PyModule::new(m.py(), "style")?;
    {
        let f = wrap_pyfunction!(use_style, &style)?;
        style.add("use", f)?;
    }
    {
        let f = wrap_pyfunction!(style_reset, &style)?;
        style.add("reset", f)?;
    }
    m.add_submodule(&style)?;

    let sys = m.py().import("sys")?;
    let modules = sys.getattr("modules")?;
    for (name, sub) in [
        ("volcanoplot_capi.dates", &dates),
        ("volcanoplot_capi.ticker", &ticker),
        ("volcanoplot_capi.patches", &patches),
        ("volcanoplot_capi.style", &style),
    ] {
        modules.set_item(name, sub)?;
    }

    m.add_function(wrap_pyfunction!(figure, m)?)?;
    m.add_function(wrap_pyfunction!(subplots, m)?)?;
    m.add_function(wrap_pyfunction!(gca, m)?)?;
    m.add_function(wrap_pyfunction!(setp, m)?)?;
    m.add_function(wrap_pyfunction!(close, m)?)?;
    Ok(())
}

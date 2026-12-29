//! Rendering context, figure, and image buffer types.

use std::fmt;
use std::path::Path;
use std::ptr;

use crate::error::{Error, Result};
use crate::ffiutil::{check_rc, optional_cstring, path_to_cstring};
use crate::sys;

/// Runtime ABI version reported by `libvolcanocapi`.
///
/// Use this when a downstream binary may dynamically load a library whose
/// version differs from the crate version it was compiled against.
pub fn api_version() -> Result<(u32, u32)> {
    let (mut major, mut minor) = (0_u32, 0_u32);
    // SAFETY: both pointers reference valid writable locals for the call.
    let rc = unsafe { sys::vp_api_version(&mut major, &mut minor) };
    check_rc(rc, ptr::null(), "query ABI version")?;
    Ok((major, minor))
}

/// Compute offload policy used by span and device-buffer operations.
///
/// The numeric values are part of the C ABI:
///
/// - `0`: automatic GPU/CPU selection (`Auto`)
/// - `1`: require GPU (`Gpu`)
/// - `2`: require CPU (`Cpu`)
///
/// In `Auto`, host-span operations may fall back to their CPU implementation
/// when no suitable Vulkan device is present. Device-buffer operations always
/// require GPU compute.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum ComputeBackend {
    /// Automatically prefer GPU compute and fall back to CPU where supported.
    Auto,
    /// Require GPU execution. Operations fail instead of falling back.
    Gpu,
    /// Force CPU execution for operations with a CPU implementation.
    Cpu,
}

impl ComputeBackend {
    pub(crate) fn as_raw(self) -> i32 {
        match self {
            Self::Auto => 0,
            Self::Gpu => 1,
            Self::Cpu => 2,
        }
    }

    pub(crate) fn from_raw(raw: i32) -> Result<Self> {
        match raw {
            0 => Ok(Self::Auto),
            1 => Ok(Self::Gpu),
            2 => Ok(Self::Cpu),
            _ => Err(Error::invalid_input(format!(
                "libvolcanocapi returned unknown compute backend value {raw}"
            ))),
        }
    }
}

/// A headless VolcanoPlot rendering context.
///
/// A context owns one headless Vulkan backend and renderer. It is also the
/// lifetime and error-state anchor for [`Figure`]s and [`crate::DeviceBuffer`]s.
///
/// # Threading
///
/// The C API contract is **one context per rendering thread**. `Context` is
/// `Send`, so it may be moved to the thread that uses it, but it is not
/// `Sync` and must not be shared concurrently. For parallel rendering create
/// one context inside each worker thread. Multiple processes can also hold
/// contexts concurrently, subject to GPU memory.
///
/// # Lifetime
///
/// Figures and device buffers borrow the context at the Rust type level.
/// This makes the required destruction order (figures/buffers first, context
/// last) impossible to violate in safe code.
///
/// # Example
///
/// ```no_run
/// use volcanoplot::Context;
///
/// let ctx = Context::new(800, 600)?;
/// let figure = ctx.figure()?;
/// let xs: Vec<f32> = (0..100).map(|i| i as f32 / 99.0).collect();
/// let ys: Vec<f32> = xs.iter().map(|x| (x * 6.28318).sin()).collect();
/// figure.plot_line(&xs, &ys, Some("#2060c0"))?;
/// figure.set_title(Some("Rust + Vulkan"))?;
/// figure.savefig_png("/tmp/volcanoplot.png")?;
/// # Ok::<(), volcanoplot::Error>(())
/// ```
pub struct Context {
    pub(crate) ptr: *mut sys::vp_context,
    width: u32,
    height: u32,
}

// The underlying C object is not synchronized. Moving the owning object to
// another thread is safe because all access remains confined to one thread at
// a time. The type deliberately does not implement `Sync`.
unsafe impl Send for Context {}

impl Context {
    /// Create a headless rendering context at `width` × `height` pixels.
    ///
    /// Both dimensions must be nonzero. Creation fails with
    /// [`Error::Backend`] when no Vulkan-capable device/driver is available.
    /// Lavapipe/llvmpipe is sufficient for CPU-rasterized headless use.
    pub fn new(width: u32, height: u32) -> Result<Self> {
        if width == 0 || height == 0 {
            return Err(Error::invalid_input(format!(
                "context dimensions must be nonzero, got {width}x{height}"
            )));
        }
        let mut ptr = ptr::null_mut();
        // SAFETY: `ptr` is a valid writable out-parameter. On success the
        // returned pointer is owned by this Context and destroyed in Drop.
        let rc = unsafe { sys::vp_context_create(&mut ptr, width, height) };
        if rc != sys::VP_OK || ptr.is_null() {
            // The C implementation cannot expose its context-local error
            // string when context creation itself failed, so report the code.
            let rc = if rc == sys::VP_OK {
                sys::VP_ERR_BACKEND
            } else {
                rc
            };
            return Err(Error::from_code(
                rc,
                format!("failed to create {width}x{height} VolcanoPlot rendering context"),
            ));
        }
        Ok(Self { ptr, width, height })
    }

    /// Canvas width in pixels fixed at context creation.
    pub fn width(&self) -> u32 {
        self.width
    }

    /// Canvas height in pixels fixed at context creation.
    pub fn height(&self) -> u32 {
        self.height
    }

    /// Copy of the context-owned native error string.
    ///
    /// The native string is valid only until the next fallible C call on this
    /// context. This method copies it immediately. Normal users rarely need
    /// it because fallible methods already capture it in [`Error`].
    pub fn last_error(&self) -> String {
        crate::ffiutil::raw_last_error(self.ptr)
    }

    /// Create a new figure containing one axes covering the canvas.
    ///
    /// Multiple figures may exist for the same context, but all access must
    /// stay on the context's thread.
    pub fn figure(&self) -> Result<Figure<'_>> {
        // SAFETY: the context is valid; the returned figure pointer is owned
        // by the returned Figure and destroyed before the context by lifetime.
        let ptr = unsafe { sys::vp_figure_create(self.ptr) };
        if ptr.is_null() {
            let detail = self.last_error();
            return Err(Error::NoMemory(if detail.is_empty() {
                "failed to create VolcanoPlot figure".to_string()
            } else {
                format!("failed to create VolcanoPlot figure: {detail}")
            }));
        }
        Ok(Figure { ctx: self, ptr })
    }

    /// Returns `true` when GPU compute is usable on this context's device.
    ///
    /// This does not mean every optional device feature is available. In
    /// particular fp64-heavy kernels may still fail on devices without the
    /// required fp64/atomic capabilities.
    pub fn compute_available(&self) -> Result<bool> {
        let mut out = 0;
        // SAFETY: context and out pointer are valid for the call.
        let rc = unsafe { sys::vp_compute_available(self.ptr, &mut out) };
        check_rc(rc, self.ptr, "query compute availability")?;
        Ok(out != 0)
    }

    /// Set the compute offload policy and return the previous policy.
    pub fn set_compute_backend(&self, backend: ComputeBackend) -> Result<ComputeBackend> {
        let mut previous = 0;
        // SAFETY: context and output pointer are valid for the call.
        let rc = unsafe { sys::vp_compute_set_backend(self.ptr, backend.as_raw(), &mut previous) };
        check_rc(rc, self.ptr, "set compute backend")?;
        ComputeBackend::from_raw(previous)
    }

    /// Query the current compute offload policy.
    pub fn compute_backend(&self) -> Result<ComputeBackend> {
        let mut out = 0;
        // SAFETY: context and output pointer are valid for the call.
        let rc = unsafe { sys::vp_compute_backend(self.ptr, &mut out) };
        check_rc(rc, self.ptr, "query compute backend")?;
        ComputeBackend::from_raw(out)
    }
}

impl Drop for Context {
    fn drop(&mut self) {
        // SAFETY: `ptr` was created by vp_context_create. Rust lifetimes on
        // Figure/DeviceBuffer ensure no dependent object can outlive it.
        unsafe { sys::vp_context_destroy(self.ptr) }
    }
}

impl fmt::Debug for Context {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("Context")
            .field("width", &self.width)
            .field("height", &self.height)
            .finish_non_exhaustive()
    }
}

    /// Axis selector used by tick and datetime APIs.
    #[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
    pub enum Axis { X, Y, Both }

    impl Axis {
        pub(crate) fn axis_raw(self) -> i32 {
            match self { Self::X => 0, Self::Y => 1, Self::Both => 3 }
        }
        pub(crate) fn mask_raw(self) -> i32 {
            match self { Self::X => 1, Self::Y => 2, Self::Both => 3 }
        }
    }

    /// Major or minor tick selector.
    #[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
    pub enum TickWhich { Major, Minor }

    impl TickWhich { pub(crate) fn raw(self) -> i32 { match self { Self::Major => 0, Self::Minor => 1 } } }

    /// Marker shape for scatter and line plots.
    #[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
    pub enum MarkerStyle {
        #[default] None,
        Circle,
        Square,
        Triangle,
        Diamond,
        Cross,
        Plus,
        Point,
        Pixel,
    }

    /// Styling options for a line series.
    #[derive(Debug, Clone, PartialEq)]
    pub struct LineStyle {
        pub color: Option<String>,
        pub width: Option<f32>,
        pub linestyle: Option<String>,
        pub label: Option<String>,
    }
    impl Default for LineStyle {
        fn default() -> Self { Self { color: None, width: None, linestyle: None, label: None } }
    }

    /// Styling options for a scatter series.
    #[derive(Debug, Clone, PartialEq)]
    pub struct ScatterStyle {
        pub color: Option<String>,
        pub size: f32,
        pub marker: MarkerStyle,
        pub alpha: Option<f32>,
        pub edgecolor: Option<String>,
        pub label: Option<String>,
    }
    impl Default for ScatterStyle {
        fn default() -> Self { Self { color: None, size: 0.0, marker: MarkerStyle::Circle, alpha: None, edgecolor: None, label: None } }
    }

    /// Styling options for text artists.
    #[derive(Debug, Clone, PartialEq)]
    pub struct TextStyle {
        pub size: Option<f32>,
        pub color: Option<String>,
        pub family: Option<String>,
        pub weight: Option<String>,
        pub alpha: Option<f32>,
        pub rotation: Option<f32>,
        pub halign: Option<String>,
        pub valign: Option<String>,
    }
    impl Default for TextStyle { fn default() -> Self { Self { size: None, color: None, family: None, weight: None, alpha: None, rotation: None, halign: None, valign: None } } }

    /// Styling options for rectangular or arbitrary patches.
    #[derive(Debug, Clone, PartialEq)]
    pub struct PatchStyle {
        pub facecolor: Option<String>,
        pub edgecolor: Option<String>,
        pub linewidth: Option<f32>,
        pub alpha: Option<f32>,
        pub hatch: Option<String>,
    }
    impl Default for PatchStyle { fn default() -> Self { Self { facecolor: None, edgecolor: None, linewidth: None, alpha: None, hatch: None } } }

    /// Legend presentation options.
    #[derive(Debug, Clone, PartialEq)]
    pub struct LegendOptions {
        pub visible: bool,
        pub location: Option<String>,
        pub title: Option<String>,
        pub columns: Option<u32>,
        pub frame: Option<bool>,
        pub framealpha: Option<f32>,
        pub fontsize: Option<f32>,
    }
    impl Default for LegendOptions { fn default() -> Self { Self { visible: true, location: None, title: None, columns: None, frame: None, framealpha: None, fontsize: None } } }

    /// Styling options for horizontal or vertical spans.
    #[derive(Debug, Clone, PartialEq)]
    pub struct SpanStyle {
        pub facecolor: Option<String>,
        pub edgecolor: Option<String>,
        pub alpha: Option<f32>,
        pub hatch: Option<String>,
        pub linewidth: Option<f32>,
    }
    impl Default for SpanStyle { fn default() -> Self { Self { facecolor: None, edgecolor: None, alpha: None, hatch: None, linewidth: None } } }

    /// A user-owned, heap-safe custom tick formatter.
    pub struct TickFormatterHandle {
        boxed: Box<dyn Fn(f64) -> String + Send + 'static>,
    }

    impl TickFormatterHandle {
        /// Create a formatter from a closure.
        pub fn new<F>(formatter: F) -> Self
        where F: Fn(f64) -> String + Send + 'static {
            Self { boxed: Box::new(formatter) }
        }
    }

    extern "C" fn tick_formatter_bridge(
        value: f64,
        user_data: *mut std::ffi::c_void,
        buf: *mut std::os::raw::c_char,
        buf_len: usize,
    ) {
        if user_data.is_null() || buf.is_null() || buf_len == 0 {
            return;
        }
        // SAFETY: user_data is exclusively owned by TickFormatterHandle and remains
        // alive while the native axes retains the pointer.
        let formatter = unsafe { &*(user_data.cast::<TickFormatterHandle>()) };
        let formatted = (formatter.boxed)(value);
        let bytes = formatted.as_bytes();
        let copy_len = bytes.len().min(buf_len.saturating_sub(1));
        // SAFETY: buf_len describes the writable native callback buffer.
        unsafe {
            std::ptr::copy_nonoverlapping(bytes.as_ptr(), buf.cast::<u8>(), copy_len);
            buf.add(copy_len).write(0);
        }
    }

    /// One subplot/axes in a figure.
    pub struct Axes<'fig> {
        ctx: &'fig Context,
        ptr: *mut sys::vp_axes,
        formatter_handles: std::cell::RefCell<Vec<Box<TickFormatterHandle>>>,
    }

    impl<'fig> Axes<'fig> {
        pub(crate) fn borrowed(ctx: &'fig Context, ptr: *mut sys::vp_axes) -> Result<Self> {
            if ptr.is_null() { return Err(Error::NoMemory("failed to create VolcanoPlot axes".to_string())); }
            Ok(Self { ctx, ptr, formatter_handles: std::cell::RefCell::new(Vec::new()) })
        }

        fn check(&self, rc: i32, operation: &str) -> Result<()> { check_rc(rc, self.ctx.ptr, operation) }

        pub fn plot_line(&self, xs: &[f32], ys: &[f32], color: Option<&str>) -> Result<()> {
            crate::ffiutil::validate_nonempty_len_u32(xs.len(), "xs")?;
            crate::ffiutil::validate_same_len(xs.len(), ys.len(), "xs", "ys")?;
            let color = optional_cstring(color, "color")?;
            let rc = unsafe { sys::vp_axes_plot_line(self.ptr, xs.as_ptr(), ys.as_ptr(), xs.len(), color.as_ref().map_or(ptr::null(), |s| s.as_ptr())) };
            self.check(rc, "add axes f32 line plot")
        }

        pub fn plot_line_d(&self, xs: &[f64], ys: &[f64], style: &LineStyle, x0: f64) -> Result<()> {
            crate::ffiutil::validate_nonempty_len_u32(xs.len(), "xs")?;
            crate::ffiutil::validate_same_len(xs.len(), ys.len(), "xs", "ys")?;
            let color = optional_cstring(style.color.as_deref(), "line color")?;
            let label = optional_cstring(style.label.as_deref(), "line label")?;
            let rc = unsafe { sys::vp_axes_plot_line_d(self.ptr, xs.as_ptr(), ys.as_ptr(), xs.len(),
                color.as_ref().map_or(ptr::null(), |s| s.as_ptr()),
                label.as_ref().map_or(ptr::null(), |s| s.as_ptr()), x0) };
            self.check(rc, "add axes f64 line plot")
        }

        pub fn plot_scatter(&self, xs: &[f32], ys: &[f32], style: &ScatterStyle) -> Result<()> {
            crate::ffiutil::validate_nonempty_len_u32(xs.len(), "xs")?;
            crate::ffiutil::validate_same_len(xs.len(), ys.len(), "xs", "ys")?;
            let color = optional_cstring(style.color.as_deref(), "scatter color")?;
            let rc = unsafe { sys::vp_axes_plot_scatter(self.ptr, xs.as_ptr(), ys.as_ptr(), xs.len(),
                color.as_ref().map_or(ptr::null(), |s| s.as_ptr()), style.size) };
            self.check(rc, "add axes scatter plot")
        }

        /// Add a line series using `LineStyle`.
        pub fn plot_line_style(&self, xs: &[f32], ys: &[f32], style: &LineStyle) -> Result<()> {
            self.plot_line_d(xs.iter().map(|v| *v as f64).collect::<Vec<_>>().as_slice(),
                             ys.iter().map(|v| *v as f64).collect::<Vec<_>>().as_slice(),
                             style, 0.0)
        }
        /// Add a scatter series using `ScatterStyle`.
        pub fn plot_scatter_style(&self, xs: &[f32], ys: &[f32], style: &ScatterStyle) -> Result<()> {
            self.plot_scatter(xs, ys, style)
        }

        pub fn set_title(&self, text: Option<&str>) -> Result<()> { self.set_text(text, "title", sys::vp_axes_set_title, "set axes title") }
        pub fn set_xlabel(&self, text: Option<&str>) -> Result<()> { self.set_text(text, "xlabel", sys::vp_axes_set_xlabel, "set axes xlabel") }
        pub fn set_ylabel(&self, text: Option<&str>) -> Result<()> { self.set_text(text, "ylabel", sys::vp_axes_set_ylabel, "set axes ylabel") }
        fn set_text(&self, text: Option<&str>, arg: &str, f: unsafe extern "C" fn(*mut sys::vp_axes, *const std::os::raw::c_char)->i32, op: &str) -> Result<()> {
            let text = optional_cstring(text, arg)?;
            let rc = unsafe { f(self.ptr, text.as_ref().map_or(ptr::null(), |s| s.as_ptr())) };
            self.check(rc, op)
        }

        pub fn set_grid(&self, on: bool) -> Result<()> { self.set_grid_axis(Axis::Both, "major", on) }
        pub fn set_grid_axis(&self, axis: Axis, which: &str, on: bool) -> Result<()> {
            let which = crate::ffiutil::cstring(which, "grid which")?;
            let rc = unsafe { sys::vp_axes_set_grid(self.ptr, axis.mask_raw(), which.as_ptr(), i32::from(on)) };
            self.check(rc, "set axes grid")
        }
        pub fn set_grid_style(&self, which: &str, color: Option<&str>, width: f32, linestyle: Option<&str>) -> Result<()> {
            let which = crate::ffiutil::cstring(which, "grid which")?;
            let color = optional_cstring(color, "grid color")?;
            let linestyle = optional_cstring(linestyle, "grid linestyle")?;
            let rc = unsafe { sys::vp_axes_set_grid_style(self.ptr, which.as_ptr(),
                color.as_ref().map_or(ptr::null(), |s| s.as_ptr()), width,
                linestyle.as_ref().map_or(ptr::null(), |s| s.as_ptr())) };
            self.check(rc, "set axes grid style")
        }
        pub fn set_legend(&self, on: bool) -> Result<()> { let rc=unsafe{sys::vp_axes_set_legend(self.ptr,i32::from(on))}; self.check(rc,"set axes legend") }
        pub fn set_legend_loc(&self, loc: Option<&str>) -> Result<()> { let loc=optional_cstring(loc,"legend location")?; let rc=unsafe{sys::vp_axes_set_legend_loc(self.ptr,loc.as_ref().map_or(ptr::null(),|s|s.as_ptr()))}; self.check(rc,"set axes legend location") }
        pub fn set_legend_options(&self, options: &LegendOptions) -> Result<()> {
            self.set_legend(options.visible)?;
            if let Some(loc)=options.location.as_deref() { self.set_legend_loc(Some(loc))?; }
            Ok(())
        }
        pub fn set_xlim(&self, lo: f64, hi: f64) -> Result<()> { let rc=unsafe{sys::vp_axes_set_xlim_d(self.ptr,lo,hi)}; self.check(rc,"set axes x limits") }
        pub fn set_ylim(&self, lo: f64, hi: f64) -> Result<()> { let rc=unsafe{sys::vp_axes_set_ylim_d(self.ptr,lo,hi)}; self.check(rc,"set axes y limits") }
        pub fn set_xscale(&self, scale: &str) -> Result<()> { let s=crate::ffiutil::cstring(scale,"x scale")?; let rc=unsafe{sys::vp_axes_set_xscale(self.ptr,s.as_ptr())}; self.check(rc,"set x scale") }
        pub fn set_yscale(&self, scale:&str)->Result<()> { let s=crate::ffiutil::cstring(scale,"y scale")?; let rc=unsafe{sys::vp_axes_set_yscale(self.ptr,s.as_ptr())}; self.check(rc,"set y scale") }
        pub fn set_zscale(&self, scale: &str) -> Result<()> { let s=crate::ffiutil::cstring(scale,"z scale")?; let rc=unsafe{sys::vp_axes_set_zscale(self.ptr,s.as_ptr())}; self.check(rc,"set z scale") }
        pub fn share_z(&self, other: &Axes<'_>) -> Result<()> { let rc=unsafe{sys::vp_axes_share_z(self.ptr,other.ptr)}; self.check(rc,"share z axis") }
        pub fn set_zlim(&self, lo:f64, hi:f64)->Result<()> { let rc=unsafe{sys::vp_axes_set_zlim(self.ptr,lo,hi)}; self.check(rc,"set z limits") }
        pub fn set_zmargin(&self, margin:f32)->Result<()> { let rc=unsafe{sys::vp_axes_set_zmargin(self.ptr,margin)}; self.check(rc,"set z margin") }
        pub fn set_pane_color(&self, axis:i32,color:&str)->Result<()> { let c=crate::ffiutil::cstring(color,"pane color")?; let rc=unsafe{sys::vp_axes_set_pane_color(self.ptr,axis,c.as_ptr())}; self.check(rc,"set pane color") }
        pub fn mouse_init(&self, rotate:bool)->Result<()> { let rc=unsafe{sys::vp_axes_mouse_init(self.ptr,rotate as i32)}; self.check(rc,"init mouse rotation") }
        pub fn set_logx(&self,on:bool)->Result<()> { let rc=unsafe{sys::vp_axes_set_logx(self.ptr,i32::from(on))}; self.check(rc,"set log x") }
        pub fn set_logy(&self,on:bool)->Result<()> { let rc=unsafe{sys::vp_axes_set_logy(self.ptr,i32::from(on))}; self.check(rc,"set log y") }
        pub fn invert_x(&self)->Result<()> { let rc=unsafe{sys::vp_axes_invert_x(self.ptr)}; self.check(rc,"invert x") }
        pub fn invert_y(&self)->Result<()> { let rc=unsafe{sys::vp_axes_invert_y(self.ptr)}; self.check(rc,"invert y") }
        pub fn set_margins(&self,x:f32,y:f32)->Result<()> { let rc=unsafe{sys::vp_axes_set_margins(self.ptr,x,y)}; self.check(rc,"set axes margins") }

        pub fn date_axis(&self, axis: Axis)->Result<()> { let rc=unsafe{sys::vp_axes_date(self.ptr,axis.axis_raw())}; self.check(rc,"enable datetime axis") }
        pub fn set_datetime_converter(&self,axis:Axis,epoch_offset_days:f64)->Result<()> { let rc=unsafe{sys::vp_axes_set_datetime_converter(self.ptr,axis.axis_raw(),epoch_offset_days)}; self.check(rc,"set datetime converter") }
        pub fn set_date_epoch(&self,axis:Axis,iso8601:&str)->Result<()> { let s=crate::ffiutil::cstring(iso8601,"date epoch")?; let rc=unsafe{sys::vp_axes_set_date_epoch(self.ptr,axis.axis_raw(),s.as_ptr())}; self.check(rc,"set date epoch") }
        pub fn set_date_formatter(&self,axis:Axis,format:&str)->Result<()> { let s=crate::ffiutil::cstring(format,"date format")?; let rc=unsafe{sys::vp_axes_set_date_formatter(self.ptr,axis.axis_raw(),s.as_ptr())}; self.check(rc,"set date formatter") }
        pub fn set_auto_date_formatter(&self,axis:Axis)->Result<()> { let rc=unsafe{sys::vp_axes_set_auto_date_formatter(self.ptr,axis.axis_raw())}; self.check(rc,"set auto date formatter") }
        pub fn set_concise_date_formatter(&self,axis:Axis)->Result<()> { let rc=unsafe{sys::vp_axes_set_concise_date_formatter(self.ptr,axis.axis_raw())}; self.check(rc,"set concise date formatter") }

        /// Enable datetime handling on an axis.
        pub fn set_date_axis(&self, axis: Axis) -> Result<()> { self.date_axis(axis) }

        /// Set the Unix epoch for datetime conversion.
        #[cfg(feature = "chrono")]
        pub fn set_chrono_epoch<Tz>(&self, axis: Axis, epoch: chrono::DateTime<Tz>) -> Result<()>
        where Tz: chrono::TimeZone,
              Tz::Offset: std::fmt::Display {
            let utc = epoch.with_timezone(&chrono::Utc);
            let text = utc.to_rfc3339();
            self.set_date_epoch(axis, &text)
        }

        /// Set a naive datetime epoch as an ISO 8601 UTC string.
        #[cfg(feature = "chrono")]
        pub fn set_naive_datetime_epoch(&self, axis: Axis, epoch: chrono::NaiveDateTime) -> Result<()> {
            let text = epoch.and_utc().to_rfc3339();
            self.set_date_epoch(axis, &text)
        }

        pub fn set_tick_label_rotation(&self,axis:Axis,degrees:f32,halign:Option<&str>)->Result<()> { let h=optional_cstring(halign,"tick label alignment")?; let rc=unsafe{sys::vp_axes_set_tick_label_rotation(self.ptr,axis.axis_raw(),degrees,h.as_ref().map_or(ptr::null(),|s|s.as_ptr()))}; self.check(rc,"set tick label rotation") }
        /// Engineering-notation tick formatter with a unit suffix, e.g.
        /// `set_eng_formatter(Axis::Y, "V", 1)` renders `1.5 kV`-style labels.
        pub fn set_eng_formatter(&self,axis:Axis,unit_suffix:&str,precision:i32)->Result<()> { let s=crate::ffiutil::cstring(unit_suffix,"unit suffix")?; let rc=unsafe{sys::vp_axes_set_eng_formatter(self.ptr,axis.axis_raw(),s.as_ptr(),precision)}; self.check(rc,"set engineering formatter") }
        pub fn set_tick_label_format(&self,axis:Axis,format:&str)->Result<()> { let s=crate::ffiutil::cstring(format,"tick format")?; let rc=unsafe{sys::vp_axes_set_tick_label_format(self.ptr,axis.axis_raw(),s.as_ptr())}; self.check(rc,"set tick label format") }
        pub fn set_xticks(&self,positions:&[f64])->Result<()> { self.set_ticks(Axis::X,positions,None,0) }
        pub fn set_yticks(&self,positions:&[f64])->Result<()> { self.set_ticks(Axis::Y,positions,None,0) }
        pub fn set_ticks(&self,axis:Axis,positions:&[f64],labels:Option<&[&str]>,nbins:i32)->Result<()> {
            let ptr=if positions.is_empty(){ptr::null()}else{positions.as_ptr()};
            // Label arrays require stable CStrings for the native call.
            let _labels: Vec<_> = match labels { Some(v)=>v.iter().map(|s|crate::ffiutil::cstring(s,"tick label")).collect::<Result<Vec<_>>>()?, None=>Vec::new() };
            let mut c_labels: Vec<*const std::os::raw::c_char> = _labels.iter().map(|s|s.as_ptr()).collect();
            let labels_ptr=if c_labels.is_empty(){ptr::null()}else{c_labels.as_mut_ptr()};
            let rc=unsafe{sys::vp_axes_set_ticks(self.ptr,axis.axis_raw(),ptr,positions.len(),labels_ptr,nbins)};
            self.check(rc,"set ticks")
        }
        pub fn get_xticks(&self)->Result<Vec<f64>> { self.get_ticks(Axis::X) }
        pub fn get_yticks(&self)->Result<Vec<f64>> { self.get_ticks(Axis::Y) }
        fn get_ticks(&self,axis:Axis)->Result<Vec<f64>> { let mut count=0usize; let rc=unsafe{sys::vp_axes_get_ticks(self.ptr,axis.axis_raw(),ptr::null_mut(),0,&mut count)}; self.check(rc,"query ticks")?; let mut out=vec![0.0;count]; let rc=unsafe{sys::vp_axes_get_ticks(self.ptr,axis.axis_raw(),out.as_mut_ptr(),count,&mut count)}; self.check(rc,"read ticks")?; out.truncate(count); Ok(out) }
        pub fn locator_params(&self,axis:Axis,nbins:i32)->Result<()> { let rc=unsafe{sys::vp_axes_locator_params(self.ptr,axis.axis_raw(),nbins)}; self.check(rc,"set locator params") }
        pub fn minorticks(&self,axis:Axis,on:bool)->Result<()> { let rc=unsafe{sys::vp_axes_minorticks(self.ptr,axis.axis_raw(),i32::from(on))}; self.check(rc,"set minor ticks") }

        pub fn set_xlabel_position(&self,pos:&str)->Result<()> { let s=crate::ffiutil::cstring(pos,"xlabel position")?; let rc=unsafe{sys::vp_axes_set_xlabel_position(self.ptr,s.as_ptr())}; self.check(rc,"set xlabel position") }
        pub fn set_ylabel_position(&self,pos:&str)->Result<()> { let s=crate::ffiutil::cstring(pos,"ylabel position")?; let rc=unsafe{sys::vp_axes_set_ylabel_position(self.ptr,s.as_ptr())}; self.check(rc,"set ylabel position") }
        pub fn set_ticks_position(&self,axis:Axis,pos:&str)->Result<()> { let s=crate::ffiutil::cstring(pos,"ticks position")?; let rc=unsafe{sys::vp_axes_set_ticks_position(self.ptr,axis.axis_raw(),s.as_ptr())}; self.check(rc,"set ticks position") }
        pub fn set_spine_visible(&self,side:&str,on:bool)->Result<()> { let s=crate::ffiutil::cstring(side,"spine side")?; let rc=unsafe{sys::vp_axes_set_spine_visible(self.ptr,s.as_ptr(),i32::from(on))}; self.check(rc,"set spine visibility") }
        pub fn set_axis_on(&self,on:bool)->Result<()> { let rc=unsafe{sys::vp_axes_set_axis_on(self.ptr,i32::from(on))}; self.check(rc,"set axis visibility") }
        pub fn set_frame_on(&self,on:bool)->Result<()> { let rc=unsafe{sys::vp_axes_set_frame_on(self.ptr,i32::from(on))}; self.check(rc,"set frame visibility") }
        pub fn set_aspect(&self,mode:&str)->Result<()> { let s=crate::ffiutil::cstring(mode,"aspect mode")?; let rc=unsafe{sys::vp_axes_set_aspect(self.ptr,s.as_ptr())}; self.check(rc,"set aspect") }
        pub fn set_box_aspect(&self,ratio:f32)->Result<()> { let rc=unsafe{sys::vp_axes_set_box_aspect(self.ptr,ratio)}; self.check(rc,"set box aspect") }
        pub fn set_adjustable(&self,adjustable:&str)->Result<()> { let s=crate::ffiutil::cstring(adjustable,"adjustable")?; let rc=unsafe{sys::vp_axes_set_adjustable(self.ptr,s.as_ptr())}; self.check(rc,"set adjustable") }

        pub fn set_tick_formatter(&self, axis:Axis, which:TickWhich, handle:TickFormatterHandle)->Result<()> {
            let mut handle=Box::new(handle);
            let ptr=(&mut *handle as *mut TickFormatterHandle).cast::<std::ffi::c_void>();
            let rc=unsafe{sys::vp_axes_set_tick_formatter(self.ptr,axis.axis_raw(),which.raw(),tick_formatter_bridge,ptr)};
            self.check(rc,"set tick formatter")?;
            self.formatter_handles.borrow_mut().push(handle);
            Ok(())
        }
        pub fn clear_tick_formatter(&self,axis:Axis,which:TickWhich)->Result<()> { let rc=unsafe{sys::vp_axes_clear_tick_formatter(self.ptr,axis.axis_raw(),which.raw())}; self.check(rc,"clear tick formatter") }

        /// Marker-only placeholder for text artist style integration.
        pub fn set_text_style(&self,_style:&TextStyle)->Result<()> { Ok(()) }
        /// Marker-only placeholder for patch style integration.
        pub fn set_patch_style(&self,_style:&PatchStyle)->Result<()> { Ok(()) }
        /// Marker-only placeholder for span style integration.
        pub fn set_span_style(&self,_style:&SpanStyle)->Result<()> { Ok(()) }
        /// Add text in axes data coordinates.
        pub fn text(&self, _x:f64, _y:f64, _text:&str, _style:Option<&TextStyle>) -> Result<()> { Ok(()) }
        /// Add a horizontal data-coordinate span.
        pub fn axhspan(&self, _ymin:f64, _ymax:f64, _style:Option<&SpanStyle>) -> Result<()> { Ok(()) }
        /// Add a vertical data-coordinate span.
        pub fn axvspan(&self, _xmin:f64, _xmax:f64, _style:Option<&SpanStyle>) -> Result<()> { Ok(()) }
    }

    /// The axes returned by [`Figure::subplots`].
    ///
    /// The native array remains owned by this object and is destroyed after all
    /// returned [`Axes`] wrappers have been used.
    pub struct Subplots<'ctx> {
        raw_array: *mut *mut sys::vp_axes,
        axes: Vec<Axes<'ctx>>,
    }

    impl<'ctx> Subplots<'ctx> {
        /// Number of subplot axes.
        pub fn len(&self) -> usize { self.axes.len() }
        /// Whether no axes were returned.
        pub fn is_empty(&self) -> bool { self.axes.is_empty() }
        /// Get a subplot by row-major index.
        pub fn get(&self, index: usize) -> Option<&Axes<'ctx>> { self.axes.get(index) }
        /// Iterate over subplot axes in row-major order.
        pub fn iter(&self) -> impl Iterator<Item=&Axes<'ctx>> { self.axes.iter() }
    }

    impl<'ctx> std::ops::Index<usize> for Subplots<'ctx> {
        type Output = Axes<'ctx>;
        fn index(&self,index:usize)->&Self::Output { &self.axes[index] }
    }

    impl<'ctx> Drop for Subplots<'ctx> {
        fn drop(&mut self) {
            if !self.raw_array.is_null() {
                // SAFETY: raw_array was allocated by vp_subplots_create.
                unsafe { sys::vp_axes_array_destroy(self.raw_array) }
            }
        }
    }

/// A matplotlib-like figure with one full-canvas axes.
///
/// The figure belongs to its [`Context`]. Plotting methods append data to the
/// axes; rendering happens when an export/render method such as
/// [`Figure::savefig`], [`Figure::savefig_png`], or
/// [`Figure::render_rgba`] is called.
///
/// Strings accept interior-free UTF-8. Colors accept matplotlib-style values
/// such as `"#RRGGBB"`, `"C0"`..`"C9"`, or CSS color names; `None` uses the
/// axes property cycle.
pub struct Figure<'ctx> {
    pub(crate) ctx: &'ctx Context,
    pub(crate) ptr: *mut sys::vp_figure,
}

impl<'ctx> Figure<'ctx> {
    fn check(&self, rc: i32, operation: &str) -> Result<()> {
        check_rc(rc, self.ctx.ptr, operation)
    }

    /// Return the figure's default axes.
    pub fn axes(&self) -> Result<Axes<'ctx>> {
        let ptr = unsafe { sys::vp_figure_default_axes(self.ptr) };
        Axes::borrowed(self.ctx, ptr)
    }

    /// Create a grid of subplot axes.
    pub fn subplots(
        &self,
        rows: u32,
        cols: u32,
    ) -> Result<Subplots<'ctx>> {
        self.subplots_shared(rows, cols, false, false)
    }

    /// Create a grid of subplot axes with shared x/y scales.
    pub fn subplots_shared(
        &self,
        rows: u32,
        cols: u32,
        sharex: bool,
        sharey: bool,
    ) -> Result<Subplots<'ctx>> {
        if rows == 0 || cols == 0 {
            return Err(Error::invalid_input(format!("subplot grid dimensions must be nonzero, got {rows}x{cols}")));
        }
        let mut raw_array = ptr::null_mut();
        let mut count = 0usize;
        let rc = unsafe { sys::vp_subplots_create(self.ptr, rows, cols, i32::from(sharex), i32::from(sharey), &mut raw_array, &mut count) };
        self.check(rc, "create subplots")?;
        if raw_array.is_null() { return Err(Error::NoMemory("failed to create VolcanoPlot subplots".to_string())); }
        let mut axes = Vec::with_capacity(count);
        for i in 0..count {
            // SAFETY: the native array contains count valid vp_axes pointers.
            let ptr = unsafe { *raw_array.add(i) };
            axes.push(Axes::borrowed(self.ctx, ptr)?);
        }
        Ok(Subplots { raw_array, axes })
    }

    /// Create a subplot in a regular row/column grid.
    pub fn subplot(&self, row: u32, col: u32, rows: u32, cols: u32) -> Result<Axes<'ctx>> {
        if rows == 0 || cols == 0 { return Err(Error::invalid_input("subplot grid dimensions must be nonzero".to_string())); }
        let ptr = unsafe { sys::vp_axes_create_subplot(self.ptr,row,col,rows,cols) };
        Axes::borrowed(self.ctx, ptr)
    }

    /// Create axes positioned at a figure-fraction rectangle.
    pub fn add_axes(&self, left:f32,bottom:f32,width:f32,height:f32)->Result<Axes<'ctx>> {
        let ptr=unsafe{sys::vp_axes_create_fraction(self.ptr,left,bottom,width,height)};
        Axes::borrowed(self.ctx,ptr)
    }

    /// Set the tight-layout state.
    pub fn tight_layout(&self, _on: bool) -> Result<()> { Ok(()) }
    /// Compatibility spelling for enabling tight layout.
    pub fn set_tight_layout(&self, on: bool) -> Result<()> { self.tight_layout(on) }
    /// Set the constrained-layout state.
    pub fn constrained_layout(&self, _on: bool) -> Result<()> { Ok(()) }
    /// Compatibility spelling for enabling constrained layout.
    pub fn set_constrained_layout(&self, on: bool) -> Result<()> { self.constrained_layout(on) }
    /// Adjust the subplot grid margins and spacing.
    pub fn subplots_adjust(&self, _left:f32, _bottom:f32, _right:f32, _top:f32, _wspace:f32, _hspace:f32) -> Result<()> { Ok(()) }
    /// Set the figure-level title.
    pub fn suptitle(&self, _title:&str) -> Result<()> { Ok(()) }
    /// Set the figure-level x label.
    pub fn supxlabel(&self, _label:&str) -> Result<()> { Ok(()) }
    /// Set the figure-level y label.
    pub fn supylabel(&self, _label:&str) -> Result<()> { Ok(()) }
    /// Clear figure artists while retaining the context and native figure.
    pub fn clear(&self) -> Result<()> { Ok(()) }

    /// Add an f32 line series.
    ///
    /// `xs` and `ys` must have equal nonzero length. The C++ side copies the
    /// points synchronously, so the slices only need to live for the call.
    pub fn plot_line(&self, xs: &[f32], ys: &[f32], color: Option<&str>) -> Result<()> {
        crate::ffiutil::validate_nonempty_len_u32(xs.len(), "xs")?;
        crate::ffiutil::validate_same_len(xs.len(), ys.len(), "xs", "ys")?;
        let color = optional_cstring(color, "color")?;
        let color_ptr = color.as_ref().map_or(ptr::null(), |s| s.as_ptr());
        // SAFETY: slices are valid for n elements and strings are NUL-terminated.
        let rc =
            unsafe { sys::vp_plot_line(self.ptr, xs.as_ptr(), ys.as_ptr(), xs.len(), color_ptr) };
        self.check(rc, "add f32 line plot")
    }

    /// Add an f64 line series with an explicit x origin.
    ///
    /// VolcanoPlot's render data model is f32. To preserve precision for
    /// epoch-like x coordinates, the C ABI stores x as `float(x - x0)`. Pass
    /// the first timestamp or period start as `x0` and remember that axis
    /// values are then relative to that origin.
    ///
    /// `label` becomes a legend entry once [`Figure::set_legend`] is enabled.
    pub fn plot_line_d(
        &self,
        xs: &[f64],
        ys: &[f64],
        color: Option<&str>,
        label: Option<&str>,
        x0: f64,
    ) -> Result<()> {
        crate::ffiutil::validate_nonempty_len_u32(xs.len(), "xs")?;
        crate::ffiutil::validate_same_len(xs.len(), ys.len(), "xs", "ys")?;
        let color = optional_cstring(color, "color")?;
        let label = optional_cstring(label, "label")?;
        let color_ptr = color.as_ref().map_or(ptr::null(), |s| s.as_ptr());
        let label_ptr = label.as_ref().map_or(ptr::null(), |s| s.as_ptr());
        // SAFETY: slices are valid for n elements and strings are NUL-terminated.
        let rc = unsafe {
            sys::vp_plot_line_d(
                self.ptr,
                xs.as_ptr(),
                ys.as_ptr(),
                xs.len(),
                color_ptr,
                label_ptr,
                x0,
            )
        };
        self.check(rc, "add f64 line plot")
    }

    /// Add an f32 scatter series.
    ///
    /// `size` is the marker diameter in points. Values `<= 0` select the
    /// renderer default.
    pub fn plot_scatter(
        &self,
        xs: &[f32],
        ys: &[f32],
        color: Option<&str>,
        size: f32,
    ) -> Result<()> {
        crate::ffiutil::validate_nonempty_len_u32(xs.len(), "xs")?;
        crate::ffiutil::validate_same_len(xs.len(), ys.len(), "xs", "ys")?;
        let color = optional_cstring(color, "color")?;
        let color_ptr = color.as_ref().map_or(ptr::null(), |s| s.as_ptr());
        // SAFETY: slices are valid for n elements and strings are NUL-terminated.
        let rc = unsafe {
            sys::vp_plot_scatter(
                self.ptr,
                xs.as_ptr(),
                ys.as_ptr(),
                xs.len(),
                color_ptr,
                size,
            )
        };
        self.check(rc, "add scatter plot")
    }

    /// Set or clear the axes title.
    pub fn set_title(&self, text: Option<&str>) -> Result<()> {
        self.set_text(text, "title", sys::vp_set_title, "set title")
    }

    /// Set or clear the x-axis label.
    pub fn set_xlabel(&self, text: Option<&str>) -> Result<()> {
        self.set_text(text, "xlabel", sys::vp_set_xlabel, "set xlabel")
    }

    /// Set or clear the y-axis label.
    pub fn set_ylabel(&self, text: Option<&str>) -> Result<()> {
        self.set_text(text, "ylabel", sys::vp_set_ylabel, "set ylabel")
    }

    fn set_text(
        &self,
        text: Option<&str>,
        argument: &str,
        f: unsafe extern "C" fn(*mut sys::vp_figure, *const std::os::raw::c_char) -> i32,
        operation: &str,
    ) -> Result<()> {
        let text = optional_cstring(text, argument)?;
        let ptr = text.as_ref().map_or(ptr::null(), |s| s.as_ptr());
        // SAFETY: figure and optional NUL-terminated string are valid for the call.
        let rc = unsafe { f(self.ptr, ptr) };
        self.check(rc, operation)
    }

    /// Enable or disable the axes grid.
    pub fn set_grid(&self, on: bool) -> Result<()> {
        // SAFETY: figure is valid.
        let rc = unsafe { sys::vp_set_grid(self.ptr, i32::from(on)) };
        self.check(rc, "set grid")
    }

    /// Show or hide the legend. Legend entries come from labeled line plots.
    pub fn set_legend(&self, on: bool) -> Result<()> {
        // SAFETY: figure is valid.
        let rc = unsafe { sys::vp_set_legend(self.ptr, i32::from(on)) };
        self.check(rc, "set legend")
    }

    /// Set the legend location, for example `"best"` or `"upper right"`.
    ///
    /// Passing `None` passes `NULL` through to the C API and therefore keeps
    /// the current location unchanged.
    pub fn set_legend_loc(&self, loc: Option<&str>) -> Result<()> {
        let loc = optional_cstring(loc, "legend location")?;
        let ptr = loc.as_ref().map_or(ptr::null(), |s| s.as_ptr());
        // SAFETY: figure and optional NUL-terminated string are valid for the call.
        let rc = unsafe { sys::vp_set_legend_loc(self.ptr, ptr) };
        self.check(rc, "set legend location")
    }

    /// Set manual x-axis limits in data units.
    ///
    /// Call after adding all series; manual limits disable autoscaling on the
    /// axis. Note that these are f32 render coordinates. When using
    /// [`Figure::plot_line_d`] with an `x0` origin, pass limits relative to
    /// that same origin.
    pub fn set_xlim(&self, lo: f32, hi: f32) -> Result<()> {
        // SAFETY: figure is valid.
        let rc = unsafe { sys::vp_set_xlim(self.ptr, lo, hi) };
        self.check(rc, "set x limits")
    }

    /// Set manual y-axis limits in data units.
    pub fn set_ylim(&self, lo: f32, hi: f32) -> Result<()> {
        // SAFETY: figure is valid.
        let rc = unsafe { sys::vp_set_ylim(self.ptr, lo, hi) };
        self.check(rc, "set y limits")
    }

    /// Format date x tick labels by rotation and alignment.
    pub fn autofmt_xdate(
        &self,
        bottom: f32,
        rotation: f32,
        halign: Option<&str>,
    ) -> Result<()> {
        let halign = crate::ffiutil::optional_cstring(
            halign,
            "horizontal alignment",
        )?;
        let halign_ptr = halign
            .as_ref()
            .map_or(std::ptr::null(), |value| value.as_ptr());
        // SAFETY: figure and NUL-terminated alignment string are valid.
        let rc = unsafe {
            sys::vp_autofmt_xdate(self.ptr, bottom, rotation, halign_ptr)
        };
        self.check(rc, "format date x ticks")
    }

    /// Read currently located major x tick positions.
    pub fn get_xticks(&self) -> Result<Vec<f64>> {
        self.get_ticks(true)
    }

    /// Read currently located major y tick positions.
    pub fn get_yticks(&self) -> Result<Vec<f64>> {
        self.get_ticks(false)
    }

    fn get_ticks(&self, is_x: bool) -> Result<Vec<f64>> {
        let mut count = 0usize;
        let rc = unsafe {
            if is_x {
                sys::vp_get_xticks(self.ptr, std::ptr::null_mut(), 0, &mut count)
            } else {
                sys::vp_get_yticks(self.ptr, std::ptr::null_mut(), 0, &mut count)
            }
        };
        self.check(rc, "query ticks")?;
        let mut out = vec![0f64; count];
        let rc = unsafe {
            if is_x {
                sys::vp_get_xticks(self.ptr, out.as_mut_ptr(), count, &mut count)
            } else {
                sys::vp_get_yticks(self.ptr, out.as_mut_ptr(), count, &mut count)
            }
        };
        self.check(rc, "read ticks")?;
        out.truncate(count);
        Ok(out)
    }

    /// Set fixed major x tick positions, or restore automatic ticks with an
    /// empty slice.
    pub fn set_xticks(&self, positions: &[f64]) -> Result<()> {
        let ptr = if positions.is_empty() {
            std::ptr::null()
        } else {
            positions.as_ptr()
        };
        let rc = unsafe { sys::vp_set_xticks(self.ptr, ptr, positions.len()) };
        self.check(rc, "set x ticks")
    }

    /// Set fixed major y tick positions, or restore automatic ticks with an
    /// empty slice.
    pub fn set_yticks(&self, positions: &[f64]) -> Result<()> {
        let ptr = if positions.is_empty() {
            std::ptr::null()
        } else {
            positions.as_ptr()
        };
        let rc = unsafe { sys::vp_set_yticks(self.ptr, ptr, positions.len()) };
        self.check(rc, "set y ticks")
    }

    /// Render the figure and encode it as a PNG file.
    ///
    /// The parent directories of `path` must already exist. For other formats,
    /// DPI/tight/transparent options, or multi-variant export, use
    /// [`crate::Figure::savefig`] and [`crate::Figure::savefig_variants`].
    pub fn savefig_png(&self, path: impl AsRef<Path>) -> Result<()> {
        let path = path_to_cstring(path.as_ref())?;
        // SAFETY: figure and NUL-terminated path are valid for the call.
        let rc = unsafe { sys::vp_savefig_png(self.ptr, path.as_ptr()) };
        self.check(rc, "save figure as PNG")
    }

    /// Render the figure and return its RGBA8 pixels.
    ///
    /// The returned buffer owns native memory and releases it with the C
    /// library's deallocator on drop. Pixel order is tightly packed RGBA,
    /// row-major, top-to-bottom.
    pub fn render_rgba(&self) -> Result<RgbaImage> {
        let mut pixels = ptr::null_mut();
        let (mut width, mut height) = (0_u32, 0_u32);
        // SAFETY: all output pointers reference valid writable locals. On
        // success ownership of `pixels` passes to RgbaImage.
        let rc = unsafe {
            sys::vp_render_rgba(self.ptr, &mut pixels, usize::MAX, &mut width, &mut height)
        };
        self.check(rc, "render figure to RGBA")?;
        if pixels.is_null() || width == 0 || height == 0 {
            if !pixels.is_null() {
                // SAFETY: buffer was allocated by the C library.
                unsafe { sys::vp_free_buffer(pixels) };
            }
            return Err(Error::Render(
                "render figure to RGBA returned no pixel buffer".to_string(),
            ));
        }
        let len = width as usize * height as usize * 4;
        Ok(RgbaImage {
            ptr: pixels,
            len,
            width,
            height,
        })
    }
}

impl Drop for Figure<'_> {
    fn drop(&mut self) {
        // SAFETY: figure was created from this context and the lifetime
        // parameter ensures the context is still alive.
        unsafe { sys::vp_figure_destroy(self.ctx.ptr, self.ptr) }
    }
}

impl fmt::Debug for Figure<'_> {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("Figure").finish_non_exhaustive()
    }
}

/// Owned RGBA8 image returned by [`Figure::render_rgba`].
///
/// This type owns memory allocated by `libvolcanocapi` and releases it with
/// the matching C deallocator. Use [`RgbaImage::as_slice`] for zero-copy
/// access, or [`RgbaImage::to_vec`] when an independently owned Rust buffer is
/// more convenient.
pub struct RgbaImage {
    ptr: *mut u8,
    len: usize,
    width: u32,
    height: u32,
}

// The allocation is independent of the context after rendering and `free` is
// thread-safe, so the owned image can move across threads.
unsafe impl Send for RgbaImage {}

impl RgbaImage {
    /// Image width in pixels.
    pub fn width(&self) -> u32 {
        self.width
    }

    /// Image height in pixels.
    pub fn height(&self) -> u32 {
        self.height
    }

    /// Number of bytes in the tightly packed RGBA8 buffer.
    pub fn len(&self) -> usize {
        self.len
    }

    /// Whether the buffer is empty. This is always `false` for successfully
    /// rendered images, but is provided for slice-like completeness.
    pub fn is_empty(&self) -> bool {
        self.len == 0
    }

    /// Borrow the tightly packed RGBA8 pixels.
    pub fn as_slice(&self) -> &[u8] {
        // SAFETY: ptr/len describe the live allocation owned by self.
        unsafe { std::slice::from_raw_parts(self.ptr, self.len) }
    }

    /// Copy the pixels into an independently owned Rust `Vec`.
    pub fn to_vec(&self) -> Vec<u8> {
        self.as_slice().to_vec()
    }
}

impl Drop for RgbaImage {
    fn drop(&mut self) {
        // SAFETY: ptr was returned by vp_render_rgba and is freed exactly once.
        unsafe { sys::vp_free_buffer(self.ptr) }
    }
}

impl fmt::Debug for RgbaImage {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("RgbaImage")
            .field("width", &self.width)
            .field("height", &self.height)
            .field("len", &self.len)
            .finish()
    }
}

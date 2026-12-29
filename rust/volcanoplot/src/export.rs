//! Safe wrappers for VolcanoPlot's image export C ABI.

use std::ffi::{CStr, CString};
use std::path::{Path, PathBuf};
use std::ptr;
use std::slice;

use crate::context::Figure;
use crate::error::{Error, Result};
use crate::ffiutil::{check_rc, path_to_cstring};
use crate::sys;

/// Raster/vector output format for [`Figure::savefig`] and export variants.
///
/// `savefig` uses VolcanoPlot's native vector pipeline for PDF/SVG/EPS/PGF.
/// In variant exports, PDF/SVG/EPS selectors produce raster-backed documents
/// and PGF has no variant encoder.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq, Hash)]
pub enum ImageFormat {
    /// Infer the format from the file extension or base save options.
    #[default]
    Auto,
    /// PNG image.
    Png,
    /// WebP image.
    Webp,
    /// BMP image.
    Bmp,
    /// Raw RGBA bytes.
    Raw,
    /// JPEG image.
    Jpeg,
    /// TIFF image.
    Tiff,
    /// PDF document.
    Pdf,
    /// SVG document.
    Svg,
    /// Encapsulated PostScript.
    Eps,
    /// PGF output.
    Pgf,
}

impl ImageFormat {
    fn as_raw(self) -> i32 {
        match self {
            Self::Auto => sys::VP_IMAGE_FORMAT_AUTO,
            Self::Png => sys::VP_IMAGE_FORMAT_PNG,
            Self::Webp => sys::VP_IMAGE_FORMAT_WEBP,
            Self::Bmp => sys::VP_IMAGE_FORMAT_BMP,
            Self::Raw => sys::VP_IMAGE_FORMAT_RAW,
            Self::Jpeg => sys::VP_IMAGE_FORMAT_JPEG,
            Self::Tiff => sys::VP_IMAGE_FORMAT_TIFF,
            Self::Pdf => sys::VP_IMAGE_FORMAT_PDF,
            Self::Svg => sys::VP_IMAGE_FORMAT_SVG,
            Self::Eps => sys::VP_IMAGE_FORMAT_EPS,
            Self::Pgf => sys::VP_IMAGE_FORMAT_PGF,
        }
    }
}

/// Resize filter used when a variant's pixel size differs from the master.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq, Hash)]
pub enum ResizeFilter {
    /// Pillow-compatible bilinear filter. This is the default.
    #[default]
    Bilinear,
    /// Nearest-neighbor sampling.
    Nearest,
    /// Pillow-compatible box filter.
    Box,
    /// Pillow-compatible Hamming filter.
    Hamming,
    /// Pillow-compatible bicubic filter.
    Bicubic,
    /// Pillow-compatible Lanczos filter.
    Lanczos,
}

impl ResizeFilter {
    fn as_raw(self) -> i32 {
        match self {
            Self::Bilinear => sys::VP_RESIZE_FILTER_BILINEAR,
            Self::Nearest => sys::VP_RESIZE_FILTER_NEAREST,
            Self::Box => sys::VP_RESIZE_FILTER_BOX,
            Self::Hamming => sys::VP_RESIZE_FILTER_HAMMING,
            Self::Bicubic => sys::VP_RESIZE_FILTER_BICUBIC,
            Self::Lanczos => sys::VP_RESIZE_FILTER_LANCZOS,
        }
    }
}

/// Backend selection for variant resize/encoding.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq, Hash)]
pub enum VariantBackend {
    /// Prefer the GPU path when available and beneficial.
    #[default]
    Auto,
    /// Force CPU resize/encoding.
    Cpu,
    /// Prefer GPU resize/encoding; the native implementation may fall back to
    /// CPU on failure.
    Gpu,
}

impl VariantBackend {
    fn as_raw(self) -> i32 {
        match self {
            Self::Auto => sys::VP_VARIANT_BACKEND_AUTO,
            Self::Cpu => sys::VP_VARIANT_BACKEND_CPU,
            Self::Gpu => sys::VP_VARIANT_BACKEND_GPU,
        }
    }
}

/// Shared options for [`Figure::savefig`] and variant exports.
///
/// `None` fields select VolcanoPlot's defaults: figure DPI, non-transparent
/// background, no tight crop, native encoder defaults, and no explicit
/// format/metadata/colors.
#[derive(Debug, Clone, Default)]
pub struct SaveOptions {
    /// Output DPI. When omitted, the figure's current DPI is used.
    pub dpi: Option<f32>,
    /// Render with a transparent background.
    pub transparent: bool,
    /// Crop to the drawn content bounding box (`bbox_inches="tight"`).
    pub tight: bool,
    /// Padding around a tight bounding box, in inches.
    pub pad_inches: Option<f32>,
    /// Lossy quality for formats that support it, in `0..=100`.
    pub quality: Option<i32>,
    /// PNG zlib compression level in `0..=9`.
    pub compression_level: Option<i32>,
    /// Explicit output format. When omitted, the path extension decides.
    pub format: Option<ImageFormat>,
    /// Metadata inherited by variants that do not define their own metadata.
    pub metadata: Vec<(String, String)>,
    /// RGBA facecolor override, components in `[0.0, 1.0]`.
    pub facecolor: Option<[f32; 4]>,
    /// RGBA edgecolor override, components in `[0.0, 1.0]`.
    pub edgecolor: Option<[f32; 4]>,
}

impl SaveOptions {
    fn validate(&self) -> Result<()> {
        if let Some(dpi) = self.dpi {
            if !dpi.is_finite() || dpi <= 0.0 {
                return Err(Error::invalid_input("save dpi must be finite and > 0"));
            }
        }
        if let Some(pad) = self.pad_inches {
            if !pad.is_finite() || pad < 0.0 {
                return Err(Error::invalid_input(
                    "save pad_inches must be finite and >= 0",
                ));
            }
        }
        if let Some(quality) = self.quality {
            if !(0..=100).contains(&quality) {
                return Err(Error::invalid_input("save quality must be in 0..=100"));
            }
        }
        if let Some(level) = self.compression_level {
            if !(0..=9).contains(&level) {
                return Err(Error::invalid_input(
                    "save compression_level must be in 0..=9",
                ));
            }
        }
        for (name, color) in [("facecolor", self.facecolor), ("edgecolor", self.edgecolor)] {
            if let Some(color) = color {
                if color
                    .iter()
                    .any(|v| !v.is_finite() || !(0.0..=1.0).contains(v))
                {
                    return Err(Error::invalid_input(format!(
                        "save {name} components must be finite values in [0, 1]"
                    )));
                }
            }
        }
        validate_metadata(&self.metadata)
    }
}

/// One output variant in a single-render export.
///
/// Use [`SaveVariant::file`] for [`Figure::savefig_variants`] and
/// [`SaveVariant::memory`] for [`Figure::savefig_variants_memory`]. All fields
/// are public, so struct literals are also supported.
#[derive(Debug, Clone, Default)]
pub struct SaveVariant {
    /// Output path for file variants; optional result label for memory
    /// variants.
    pub path: Option<PathBuf>,
    /// Explicit format. `None` infers from the path/base options.
    pub format: Option<ImageFormat>,
    /// Relative scale to the prepared master image. `None` means `1.0`;
    /// non-positive values also select `1.0`, matching the native API.
    pub scale: Option<f32>,
    /// Explicit output width. `None` derives it from height/scale.
    pub width: Option<u32>,
    /// Explicit output height. `None` derives it from width/scale.
    pub height: Option<u32>,
    /// Resize filter for size changes.
    pub filter: ResizeFilter,
    /// Per-variant quality in `0..=100`; `None` inherits [`SaveOptions`].
    pub quality: Option<i32>,
    /// Per-variant PNG compression level in `0..=9`; `None` inherits
    /// [`SaveOptions`].
    pub compression_level: Option<i32>,
    /// CPU/GPU resize/encoder backend.
    pub backend: VariantBackend,
    /// Per-variant metadata. When empty, [`SaveOptions::metadata`] is used.
    pub metadata: Vec<(String, String)>,
}

impl SaveVariant {
    /// File-output variant.
    pub fn file(path: impl Into<PathBuf>) -> Self {
        Self {
            path: Some(path.into()),
            ..Self::default()
        }
    }

    /// In-memory variant without a result label.
    pub fn memory() -> Self {
        Self::default()
    }

    /// In-memory variant with a label exposed in [`VariantResult::path`].
    pub fn memory_labeled(label: impl Into<PathBuf>) -> Self {
        Self {
            path: Some(label.into()),
            ..Self::default()
        }
    }

    /// Set the explicit output format.
    pub fn with_format(mut self, format: ImageFormat) -> Self {
        self.format = Some(format);
        self
    }

    /// Set a relative output scale.
    pub fn with_scale(mut self, scale: f32) -> Self {
        self.scale = Some(scale);
        self
    }

    /// Set an explicit output size. Passing `None` for a dimension derives it
    /// from the other dimension or the scale.
    pub fn with_size(mut self, width: Option<u32>, height: Option<u32>) -> Self {
        self.width = width;
        self.height = height;
        self
    }

    /// Set the resize filter.
    pub fn with_filter(mut self, filter: ResizeFilter) -> Self {
        self.filter = filter;
        self
    }

    /// Set per-variant quality.
    pub fn with_quality(mut self, quality: i32) -> Self {
        self.quality = Some(quality);
        self
    }

    /// Set per-variant compression level.
    pub fn with_compression_level(mut self, compression_level: i32) -> Self {
        self.compression_level = Some(compression_level);
        self
    }

    /// Set the CPU/GPU backend.
    pub fn with_backend(mut self, backend: VariantBackend) -> Self {
        self.backend = backend;
        self
    }

    /// Set per-variant metadata, replacing any existing entries.
    pub fn with_metadata(mut self, metadata: Vec<(String, String)>) -> Self {
        self.metadata = metadata;
        self
    }

    fn validate(&self, require_path: bool) -> Result<()> {
        if require_path && self.path.as_ref().is_none_or(|p| p.as_os_str().is_empty()) {
            return Err(Error::invalid_input(
                "file export variants require a non-empty path",
            ));
        }
        if let Some(scale) = self.scale {
            if !scale.is_finite() {
                return Err(Error::invalid_input("variant scale must be finite"));
            }
        }
        if let Some(quality) = self.quality {
            if !(0..=100).contains(&quality) {
                return Err(Error::invalid_input("variant quality must be in 0..=100"));
            }
        }
        if let Some(level) = self.compression_level {
            if !(0..=9).contains(&level) {
                return Err(Error::invalid_input(
                    "variant compression_level must be in 0..=9",
                ));
            }
        }
        validate_metadata(&self.metadata)
    }
}

/// Per-variant result returned by [`Figure::savefig_variants`] and
/// [`Figure::savefig_variants_memory`].
///
/// Individual variant failures are reported in this struct; the surrounding
/// `Result` is reserved for invalid arguments, allocation failures, and
/// catastrophic render/backend failures.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct VariantResult {
    /// Whether this variant was encoded/written successfully.
    pub success: bool,
    /// Output width in pixels.
    pub width: u32,
    /// Output height in pixels.
    pub height: u32,
    /// Encoded byte count.
    pub bytes: usize,
    /// Whether the GPU variant path was used.
    pub used_gpu: bool,
    /// Output path or memory-variant label.
    pub path: String,
    /// Per-variant error message on failure.
    pub error: Option<String>,
    /// Encoded bytes for memory variants; `None` for file variants.
    pub data: Option<Vec<u8>>,
}

fn validate_metadata(metadata: &[(String, String)]) -> Result<()> {
    for (index, (key, value)) in metadata.iter().enumerate() {
        if key.is_empty() {
            return Err(Error::invalid_input(format!(
                "metadata key {index} must not be empty"
            )));
        }
        if key.contains('\0') || value.contains('\0') {
            return Err(Error::invalid_input(format!(
                "metadata entry {index} contains an interior NUL byte"
            )));
        }
    }
    Ok(())
}

/// Owns the `CString` allocations and C pair array for one metadata map.
///
/// The raw pointers inside `pairs` refer to heap allocations owned by `keys`
/// and `values`; moving this struct moves the `Vec`/`Box` handles but not the
/// allocations they point to, so the pointers remain valid while the struct is
/// alive.
#[derive(Default)]
struct MetadataSet {
    keys: Vec<CString>,
    values: Vec<CString>,
    pairs: Vec<sys::vp_string_pair>,
}

impl MetadataSet {
    fn from_metadata(metadata: &[(String, String)]) -> Result<Self> {
        validate_metadata(metadata)?;
        let mut set = Self::default();
        let key_base = set.keys.len();
        let value_base = set.values.len();
        for (key, value) in metadata {
            set.keys.push(
                CString::new(key.as_str()).map_err(|_| {
                    Error::invalid_input("metadata key contains an interior NUL byte")
                })?,
            );
            set.values.push(CString::new(value.as_str()).map_err(|_| {
                Error::invalid_input("metadata value contains an interior NUL byte")
            })?);
        }
        for index in 0..metadata.len() {
            set.pairs.push(sys::vp_string_pair {
                key: set.keys[key_base + index].as_c_str().as_ptr(),
                value: set.values[value_base + index].as_c_str().as_ptr(),
            });
        }
        Ok(set)
    }

    fn as_ptr(&self) -> *const sys::vp_string_pair {
        if self.pairs.is_empty() {
            ptr::null()
        } else {
            self.pairs.as_ptr()
        }
    }

    fn len(&self) -> usize {
        self.pairs.len()
    }
}

struct VariantCallData {
    options_metadata: MetadataSet,
    variant_metadata: Vec<MetadataSet>,
    paths: Vec<Option<CString>>,
    variants: Vec<sys::vp_save_variant>,
}

impl VariantCallData {
    fn new(
        variants: &[SaveVariant],
        options: Option<&SaveOptions>,
        require_paths: bool,
    ) -> Result<Self> {
        if let Some(options) = options {
            options.validate()?;
        }
        for variant in variants {
            variant.validate(require_paths)?;
        }

        let options_metadata = match options {
            Some(options) => MetadataSet::from_metadata(&options.metadata)?,
            None => MetadataSet::default(),
        };
        let mut variant_metadata = Vec::with_capacity(variants.len());
        let mut paths = Vec::with_capacity(variants.len());
        for variant in variants {
            variant_metadata.push(MetadataSet::from_metadata(&variant.metadata)?);
            paths.push(variant.path.as_deref().map(path_to_cstring).transpose()?);
        }

        let mut ffi_variants = Vec::with_capacity(variants.len());
        for (index, variant) in variants.iter().enumerate() {
            let metadata = &variant_metadata[index];
            ffi_variants.push(sys::vp_save_variant {
                struct_size: size_of::<sys::vp_save_variant>(),
                path: paths[index]
                    .as_ref()
                    .map_or(ptr::null(), |path| path.as_ptr()),
                format: variant
                    .format
                    .map_or(sys::VP_IMAGE_FORMAT_AUTO, ImageFormat::as_raw),
                scale: variant.scale.unwrap_or(1.0),
                width: variant.width.unwrap_or(0),
                height: variant.height.unwrap_or(0),
                filter: variant.filter.as_raw(),
                quality: variant.quality.unwrap_or(-1),
                compression_level: variant.compression_level.unwrap_or(-1),
                backend: variant.backend.as_raw(),
                metadata: metadata.as_ptr(),
                metadata_count: metadata.len(),
            });
        }

        Ok(Self {
            options_metadata,
            variant_metadata,
            paths,
            variants: ffi_variants,
        })
    }
}

fn save_options_ffi(options: Option<&SaveOptions>, metadata: &MetadataSet) -> sys::vp_save_options {
    let Some(options) = options else {
        return sys::vp_save_options {
            struct_size: size_of::<sys::vp_save_options>(),
            dpi: 0.0,
            transparent: 0,
            tight: 0,
            pad_inches: -1.0,
            quality: -1,
            compression_level: -1,
            format: sys::VP_IMAGE_FORMAT_AUTO,
            metadata: ptr::null(),
            metadata_count: 0,
            has_facecolor: 0,
            facecolor: [0.0; 4],
            has_edgecolor: 0,
            edgecolor: [0.0; 4],
        };
    };
    sys::vp_save_options {
        struct_size: size_of::<sys::vp_save_options>(),
        dpi: options.dpi.unwrap_or(0.0),
        transparent: i32::from(options.transparent),
        tight: i32::from(options.tight),
        pad_inches: options.pad_inches.unwrap_or(-1.0),
        quality: options.quality.unwrap_or(-1),
        compression_level: options.compression_level.unwrap_or(-1),
        format: options
            .format
            .map_or(sys::VP_IMAGE_FORMAT_AUTO, ImageFormat::as_raw),
        metadata: metadata.as_ptr(),
        metadata_count: metadata.len(),
        has_facecolor: i32::from(options.facecolor.is_some()),
        facecolor: options.facecolor.unwrap_or([0.0; 4]),
        has_edgecolor: i32::from(options.edgecolor.is_some()),
        edgecolor: options.edgecolor.unwrap_or([0.0; 4]),
    }
}

struct RawVariantResults {
    ptr: *mut sys::vp_variant_result,
    count: usize,
}

impl Drop for RawVariantResults {
    fn drop(&mut self) {
        // SAFETY: the pointer/count pair was returned by the C ABI and is
        // released exactly once here.
        unsafe { sys::vp_variant_results_destroy(self.ptr, self.count) }
    }
}

fn c_string(ptr: *const std::os::raw::c_char) -> String {
    if ptr.is_null() {
        String::new()
    } else {
        // SAFETY: the C ABI guarantees NUL-terminated result strings for the
        // lifetime of the result array.
        unsafe { CStr::from_ptr(ptr) }
            .to_string_lossy()
            .into_owned()
    }
}

fn variant_results(raw: &RawVariantResults, to_memory: bool) -> Result<Vec<VariantResult>> {
    if raw.ptr.is_null() || raw.count == 0 {
        return Err(Error::Backend(
            "variant export returned no result array".to_string(),
        ));
    }
    // SAFETY: ptr/count came directly from the C ABI result out-parameters.
    let native = unsafe { slice::from_raw_parts(raw.ptr, raw.count) };
    let mut results = Vec::with_capacity(native.len());
    for result in native {
        let data = if to_memory && result.success != 0 {
            if result.data.is_null() {
                if result.bytes == 0 {
                    Some(Vec::new())
                } else {
                    return Err(Error::Backend(
                        "memory variant reported bytes but returned a null data pointer"
                            .to_string(),
                    ));
                }
            } else {
                // SAFETY: data is valid for `bytes` bytes on success.
                let bytes =
                    unsafe { slice::from_raw_parts(result.data.cast::<u8>(), result.bytes) };
                Some(bytes.to_vec())
            }
        } else {
            None
        };
        results.push(VariantResult {
            success: result.success != 0,
            width: result.width,
            height: result.height,
            bytes: result.bytes,
            used_gpu: result.used_gpu != 0,
            path: c_string(result.path),
            error: (!result.error.is_null()).then(|| c_string(result.error)),
            data,
        });
    }
    Ok(results)
}

impl<'ctx> Figure<'ctx> {
    /// Render the figure and write one image to `path`.
    ///
    /// Unlike [`Figure::savefig_png`], this supports every format understood by
    /// VolcanoPlot's save pipeline, explicit DPI/tight/transparent options,
    /// metadata, and colors. The format is inferred from the path extension
    /// unless [`SaveOptions::format`] is set.
    pub fn savefig(&self, path: impl AsRef<Path>, options: Option<&SaveOptions>) -> Result<()> {
        let path = path_to_cstring(path.as_ref())?;
        let mut options_metadata = MetadataSet::default();
        if let Some(options) = options {
            options_metadata = MetadataSet::from_metadata(&options.metadata)?;
        }
        let ffi_options = save_options_ffi(options, &options_metadata);
        let options_ptr = if options.is_some() {
            &ffi_options as *const sys::vp_save_options
        } else {
            ptr::null()
        };
        // SAFETY: figure/path/options pointers are valid for the call; metadata
        // CStrings and pair arrays outlive it in this stack frame.
        let rc = unsafe { sys::vp_savefig(self.ptr, path.as_ptr(), options_ptr) };
        check_rc(rc, self.ctx.ptr, "save figure")
    }

    /// Render once and export every variant to its file path.
    ///
    /// This mirrors the native single-render multi-variant pipeline: all
    /// variants share one rendered master image, then independently choose
    /// format, scale/size, filter, quality, compression, backend, and metadata.
    ///
    /// The returned `Vec` has one entry per input variant, in order. A variant
    /// failure is reported in [`VariantResult::success`]/`error` and does not
    /// necessarily make this method return `Err`.
    pub fn savefig_variants(
        &self,
        variants: &[SaveVariant],
        options: Option<&SaveOptions>,
    ) -> Result<Vec<VariantResult>> {
        self.export_variants(variants, options, false)
    }

    /// Render once and return encoded variant bytes without writing files.
    ///
    /// This is the in-memory counterpart of [`Figure::savefig_variants`].
    /// Variant paths are labels only; use [`SaveVariant::memory`] or
    /// [`SaveVariant::memory_labeled`].
    pub fn savefig_variants_memory(
        &self,
        variants: &[SaveVariant],
        options: Option<&SaveOptions>,
    ) -> Result<Vec<VariantResult>> {
        self.export_variants(variants, options, true)
    }

    fn export_variants(
        &self,
        variants: &[SaveVariant],
        options: Option<&SaveOptions>,
        to_memory: bool,
    ) -> Result<Vec<VariantResult>> {
        if variants.is_empty() {
            return Err(Error::invalid_input(
                "at least one export variant is required",
            ));
        }
        let call_data = VariantCallData::new(variants, options, !to_memory)?;
        let ffi_options = save_options_ffi(options, &call_data.options_metadata);
        // These bindings document that the FFI structs contain borrowed
        // pointers into `variant_metadata`/`paths`; `call_data` must remain
        // alive through result conversion below.
        let _variant_metadata_keepalive = &call_data.variant_metadata;
        let _paths_keepalive = &call_data.paths;
        let options_ptr = if options.is_some() {
            &ffi_options as *const sys::vp_save_options
        } else {
            ptr::null()
        };
        let mut raw_ptr = ptr::null_mut();
        let mut raw_count = 0_usize;
        // SAFETY: figure/options/variant arrays are valid for the call. The
        // VariantCallData owner keeps every path CString, metadata CString,
        // pair array, and FFI struct alive until after the call and result
        // conversion.
        let rc = unsafe {
            if to_memory {
                sys::vp_savefig_variants_memory(
                    self.ptr,
                    options_ptr,
                    call_data.variants.as_ptr(),
                    call_data.variants.len(),
                    &mut raw_ptr,
                    &mut raw_count,
                )
            } else {
                sys::vp_savefig_variants(
                    self.ptr,
                    options_ptr,
                    call_data.variants.as_ptr(),
                    call_data.variants.len(),
                    &mut raw_ptr,
                    &mut raw_count,
                )
            }
        };
        check_rc(rc, self.ctx.ptr, "export figure variants")?;
        let raw = RawVariantResults {
            ptr: raw_ptr,
            count: raw_count,
        };
        if raw_count != variants.len() {
            return Err(Error::Backend(format!(
                "variant export returned {raw_count} results for {} variants",
                variants.len()
            )));
        }
        variant_results(&raw, to_memory)
    }
}

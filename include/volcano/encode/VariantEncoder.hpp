// volcano/encode/VariantEncoder.hpp — flexible multi-variant image export
//
// One render / one readback feeds a list of variants (PNG, JPEG, preview,
// ...). Each variant independently chooses output path, format, scale or
// explicit pixel size, resize filter, quality, compression, metadata and
// CPU/GPU backend. GPU variants share one upload of the master image and
// run compute-shader resize + compute-shader encoding where available.
#pragma once

#include "volcano/encode/ImageEncoder.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace volcano::encode {

class GpuVariantEncoder;

/// Resize filter for variant scaling. The names mirror Pillow's filters;
/// the separable implementation is bit-exact with Pillow's Resample.c
/// (see src/encode/ResizeInternal.hpp).
enum class ResizeFilter { Nearest, Box, Bilinear, Hamming, Bicubic, Lanczos };

std::optional<ResizeFilter> resizeFilterFromString(std::string_view name);
std::string_view resizeFilterName(ResizeFilter filter);

/// How a variant's pixels are produced/encoded.
enum class VariantBackend {
    /// Use the GPU compute path when available and beneficial; CPU otherwise.
    Auto,
    /// Force the CPU encoders / CPU resize.
    Cpu,
    /// Prefer compute-shader resize + encoding; fall back to CPU on failure.
    Gpu,
};

std::optional<VariantBackend> variantBackendFromString(std::string_view name);
std::string_view variantBackendName(VariantBackend backend);

/// One output variant produced from the same rendered master image.
struct SaveVariant {
    /// Output file path. The format is inferred from the extension unless
    /// `format` is set.
    std::filesystem::path path;
    std::optional<ImageFormat> format;

    /// Size relative to the master image (after tight crop / dpi / pad).
    /// Ignored when `width` or `height` is set.
    float scale = 1.0f;
    /// Explicit output size. If only one dimension is set, the other
    /// follows the master aspect ratio.
    std::optional<uint32_t> width;
    std::optional<uint32_t> height;
    /// Resize filter used when the target size differs from the master.
    ResizeFilter filter = ResizeFilter::Bilinear;

    /// JPEG/WebP quality (0-100). -1 inherits SaveOptions::quality.
    int quality = -1;
    /// PNG zlib level (0-9). -1 inherits SaveOptions::compressionLevel.
    int compressionLevel = -1;
    /// Encoder/resize backend selection.
    VariantBackend backend = VariantBackend::Auto;
    /// Per-variant metadata. When empty, inherits SaveOptions::metadata.
    std::map<std::string, std::string> metadata;
};

struct VariantResult {
    bool success = false;
    std::string error;
    std::filesystem::path path;
    uint32_t width = 0;
    uint32_t height = 0;
    size_t bytes = 0;
    bool usedGpu = false;
    /// Encoded image bytes — only populated by the in-memory variant
    /// entry points (saveImageVariantsToMemory / encodeVariantBytes).
    std::vector<uint8_t> data;
};

/// Master image after applying SaveOptions::tight / dpi / pad once.
struct PreparedImage {
    std::vector<uint8_t> rgba;
    uint32_t width = 0;
    uint32_t height = 0;
};

/// Apply SaveOptions::tight, dpi scaling and pad_inches to a raw render
/// readback. Used by both saveImage() and saveImageVariants().
PreparedImage prepareImage(std::span<const uint8_t> rgba, uint32_t width,
                           uint32_t height, const SaveOptions& opts);

/// Resize RGBA8 with the selected separable filter (CPU reference path;
/// bit-identical to the compute-shader implementation).
std::vector<uint8_t> resizeRgba(std::span<const uint8_t> rgba, uint32_t width,
                                uint32_t height, uint32_t outWidth,
                                uint32_t outHeight,
                                ResizeFilter filter = ResizeFilter::Bilinear);

/// Resolve a variant's output dimensions from the master dimensions.
std::pair<uint32_t, uint32_t> variantTargetSize(const SaveVariant& variant,
                                                uint32_t masterWidth,
                                                uint32_t masterHeight);

/// Encode one already-sized RGBA image through the CPU encoder path.
VariantResult encodeVariantCpu(std::span<const uint8_t> rgba, uint32_t width,
                               uint32_t height, const SaveVariant& variant,
                               const SaveOptions& base);

/// Same as encodeVariantCpu but returns the encoded bytes in
/// VariantResult::data instead of writing to variant.path. The variant
/// path may be empty when `format` (or base.format) selects the encoder.
VariantResult encodeVariantBytes(std::span<const uint8_t> rgba,
                                 uint32_t width, uint32_t height,
                                 const SaveVariant& variant,
                                 const SaveOptions& base);

/// Encode all variants from one raw render readback. `baseOptions` applies
/// to the shared master (dpi/tight/pad/transparent already handled by the
/// caller's render). When `gpu` is supplied, GPU-eligible variants use the
/// compute-shader resize/encoder path; CPU variants still run on the CPU.
std::vector<VariantResult> saveImageVariants(
    std::span<const uint8_t> masterRgba, uint32_t width, uint32_t height,
    std::span<const SaveVariant> variants,
    const SaveOptions& baseOptions = {}
#if !defined(VOLCANO_WEB) && defined(VOLCANO_GPU_ENCODE)
    , GpuVariantEncoder* gpu = nullptr
#endif
);

/// In-memory variant of saveImageVariants: identical sizing/resizing and
/// encoder selection, but results carry encoded bytes in VariantResult::data
/// and nothing is written to disk. Variant paths act as labels only.
std::vector<VariantResult> saveImageVariantsToMemory(
    std::span<const uint8_t> masterRgba, uint32_t width, uint32_t height,
    std::span<const SaveVariant> variants,
    const SaveOptions& baseOptions = {}
#if !defined(VOLCANO_WEB) && defined(VOLCANO_GPU_ENCODE)
    , GpuVariantEncoder* gpu = nullptr
#endif
);

#if !defined(VOLCANO_WEB) && defined(VOLCANO_GPU_ENCODE)
/// GPU variant pipeline entry point (defined in GpuVariantEncoder.cpp).
std::vector<VariantResult> savePreparedVariantsGpu(
    GpuVariantEncoder& gpu, std::span<const uint8_t> masterRgba,
    uint32_t width, uint32_t height,
    std::span<const SaveVariant> variants, const SaveOptions& base,
    bool toMemory = false);
#endif

} // namespace volcano::encode

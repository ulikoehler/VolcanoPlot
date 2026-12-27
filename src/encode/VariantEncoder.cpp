// volcano/encode/VariantEncoder.cpp — flexible multi-variant export (CPU)
#include "volcano/encode/VariantEncoder.hpp"

#include "ResizeInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <string>

#if !defined(VOLCANO_WEB) && defined(VOLCANO_GPU_ENCODE)
#include "volcano/encode/GpuVariantEncoder.hpp"
#endif

namespace volcano::encode {

namespace {

std::string lowerAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

ImageFormat resolveVariantFormat(const SaveVariant& v,
                                 const SaveOptions& base) {
    if (v.format) return *v.format;
    if (auto f = formatFromPath(v.path)) return *f;
    return base.format.value_or(ImageFormat::Png);
}

bool writeBytes(const std::filesystem::path& path,
                const std::vector<uint8_t>& bytes) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(bytes.data()),
            std::streamsize(bytes.size()));
    return f.good();
}

int clampByteShift(int32_t v) {
    int x = v >> detail::kResizePrecisionBits;
    return std::clamp(x, 0, 255);
}

} // namespace

std::optional<ResizeFilter> resizeFilterFromString(std::string_view name) {
    std::string s = lowerAscii(name);
    if (s == "nearest") return ResizeFilter::Nearest;
    if (s == "box") return ResizeFilter::Box;
    if (s == "bilinear") return ResizeFilter::Bilinear;
    if (s == "hamming") return ResizeFilter::Hamming;
    if (s == "bicubic") return ResizeFilter::Bicubic;
    if (s == "lanczos") return ResizeFilter::Lanczos;
    return std::nullopt;
}

std::string_view resizeFilterName(ResizeFilter filter) {
    switch (filter) {
        case ResizeFilter::Nearest: return "nearest";
        case ResizeFilter::Box: return "box";
        case ResizeFilter::Hamming: return "hamming";
        case ResizeFilter::Bicubic: return "bicubic";
        case ResizeFilter::Lanczos: return "lanczos";
        case ResizeFilter::Bilinear:
        default: return "bilinear";
    }
}

std::optional<VariantBackend> variantBackendFromString(std::string_view name) {
    std::string s = lowerAscii(name);
    if (s == "auto") return VariantBackend::Auto;
    if (s == "cpu") return VariantBackend::Cpu;
    if (s == "gpu") return VariantBackend::Gpu;
    return std::nullopt;
}

std::string_view variantBackendName(VariantBackend backend) {
    switch (backend) {
        case VariantBackend::Cpu: return "cpu";
        case VariantBackend::Gpu: return "gpu";
        case VariantBackend::Auto:
        default: return "auto";
    }
}

std::pair<uint32_t, uint32_t> variantTargetSize(const SaveVariant& variant,
                                                uint32_t masterWidth,
                                                uint32_t masterHeight) {
    if (masterWidth == 0 || masterHeight == 0) return {0, 0};
    auto roundDim = [](double v) -> uint32_t {
        return std::max(1u, uint32_t(std::lround(v)));
    };
    if (variant.width || variant.height) {
        if (variant.width && variant.height)
            return {std::max(1u, *variant.width),
                    std::max(1u, *variant.height)};
        if (variant.width) {
            uint32_t w = std::max(1u, *variant.width);
            double h = double(masterHeight) * double(w) / double(masterWidth);
            return {w, roundDim(h)};
        }
        uint32_t h = std::max(1u, *variant.height);
        double w = double(masterWidth) * double(h) / double(masterHeight);
        return {roundDim(w), h};
    }
    float scale = variant.scale > 0.0f ? variant.scale : 1.0f;
    return {roundDim(double(masterWidth) * scale),
            roundDim(double(masterHeight) * scale)};
}

std::vector<uint8_t> resizeRgba(std::span<const uint8_t> rgba, uint32_t width,
                                uint32_t height, uint32_t outWidth,
                                uint32_t outHeight, ResizeFilter filter) {
    if (width == 0 || height == 0 || outWidth == 0 || outHeight == 0)
        return {};
    if (rgba.size() < size_t(width) * height * 4) return {};
    if (outWidth == width && outHeight == height)
        return std::vector<uint8_t>(rgba.begin(), rgba.end());

    auto ax = detail::computeResizeAxis(width, outWidth, filter);
    auto ay = detail::computeResizeAxis(height, outHeight, filter);
    if (ax.ksize == 0 || ay.ksize == 0) return {};

    // Horizontal pass: width x height -> outWidth x height (u8 RGBA temp,
    // matching Pillow's UINT8 intermediate).
    std::vector<uint8_t> tmp(size_t(outWidth) * height * 4);
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t ox = 0; ox < outWidth; ++ox) {
            int32_t ss[4] = {1 << 21, 1 << 21, 1 << 21, 1 << 21};
            int xmin = ax.bounds[size_t(ox) * 2];
            int cnt = ax.bounds[size_t(ox) * 2 + 1];
            const int32_t* cf = &ax.coefs[size_t(ox) * ax.ksize];
            for (int i = 0; i < cnt; ++i) {
                int32_t k = cf[i];
                const uint8_t* p =
                    &rgba[(size_t(y) * width + size_t(xmin + i)) * 4];
                ss[0] += int32_t(p[0]) * k;
                ss[1] += int32_t(p[1]) * k;
                ss[2] += int32_t(p[2]) * k;
                ss[3] += int32_t(p[3]) * k;
            }
            uint8_t* q = &tmp[(size_t(y) * outWidth + ox) * 4];
            q[0] = uint8_t(clampByteShift(ss[0]));
            q[1] = uint8_t(clampByteShift(ss[1]));
            q[2] = uint8_t(clampByteShift(ss[2]));
            q[3] = uint8_t(clampByteShift(ss[3]));
        }
    }

    // Vertical pass: outWidth x height -> outWidth x outHeight.
    std::vector<uint8_t> out(size_t(outWidth) * outHeight * 4);
    for (uint32_t oy = 0; oy < outHeight; ++oy) {
        int ymin = ay.bounds[size_t(oy) * 2];
        int cnt = ay.bounds[size_t(oy) * 2 + 1];
        const int32_t* cf = &ay.coefs[size_t(oy) * ay.ksize];
        for (uint32_t ox = 0; ox < outWidth; ++ox) {
            int32_t ss[4] = {1 << 21, 1 << 21, 1 << 21, 1 << 21};
            for (int i = 0; i < cnt; ++i) {
                int32_t k = cf[i];
                const uint8_t* p =
                    &tmp[(size_t(ymin + i) * outWidth + ox) * 4];
                ss[0] += int32_t(p[0]) * k;
                ss[1] += int32_t(p[1]) * k;
                ss[2] += int32_t(p[2]) * k;
                ss[3] += int32_t(p[3]) * k;
            }
            uint8_t* q = &out[(size_t(oy) * outWidth + ox) * 4];
            q[0] = uint8_t(clampByteShift(ss[0]));
            q[1] = uint8_t(clampByteShift(ss[1]));
            q[2] = uint8_t(clampByteShift(ss[2]));
            q[3] = uint8_t(clampByteShift(ss[3]));
        }
    }
    return out;
}

VariantResult encodeVariantBytes(std::span<const uint8_t> rgba,
                                 uint32_t width, uint32_t height,
                                 const SaveVariant& variant,
                                 const SaveOptions& base) {
    VariantResult out;
    out.path = variant.path;
    out.width = width;
    out.height = height;
    if (width == 0 || height == 0 ||
        rgba.size() < size_t(width) * height * 4) {
        out.error = "invalid image dimensions";
        return out;
    }
    ImageFormat fmt = resolveVariantFormat(variant, base);
    auto enc = createCpuEncoder(fmt);
    if (!enc) {
        out.error = "no CPU encoder for format";
        return out;
    }
    enc->setMetadata(variant.metadata.empty() ? base.metadata
                                              : variant.metadata);
    enc->setQuality(variant.quality >= 0 ? variant.quality : base.quality);
    int level = variant.compressionLevel >= 0 ? variant.compressionLevel
                                              : base.compressionLevel;
    if (level >= 0) enc->setCompressionLevel(level);
    enc->setDpi(base.dpi);

    auto res = enc->encode(rgba, width, height);
    if (!res.success) {
        out.error = res.error.empty() ? "encode failed" : res.error;
        return out;
    }
    out.success = true;
    out.bytes = res.bytes.size();
    out.data = std::move(res.bytes);
    return out;
}

VariantResult encodeVariantCpu(std::span<const uint8_t> rgba, uint32_t width,
                               uint32_t height, const SaveVariant& variant,
                               const SaveOptions& base) {
    VariantResult out = encodeVariantBytes(rgba, width, height, variant,
                                           base);
    if (!out.success) return out;
    if (variant.path.empty()) {
        out.success = false;
        out.data.clear();
        out.error = "variant has no output path";
        return out;
    }
    if (!writeBytes(variant.path, out.data)) {
        out.success = false;
        out.data.clear();
        out.error = "cannot write output file";
        return out;
    }
    return out;
}

std::vector<VariantResult> saveImageVariants(
    std::span<const uint8_t> masterRgba, uint32_t width, uint32_t height,
    std::span<const SaveVariant> variants, const SaveOptions& baseOptions
#if !defined(VOLCANO_WEB) && defined(VOLCANO_GPU_ENCODE)
    , GpuVariantEncoder* gpu
#endif
) {
    PreparedImage master = prepareImage(masterRgba, width, height, baseOptions);
    if (master.rgba.empty() || master.width == 0 || master.height == 0) {
        std::vector<VariantResult> results;
        results.reserve(variants.size());
        for (const auto& v : variants) {
            VariantResult r;
            r.path = v.path;
            r.error = "empty master image";
            results.push_back(std::move(r));
        }
        return results;
    }

#if !defined(VOLCANO_WEB) && defined(VOLCANO_GPU_ENCODE)
    if (gpu)
        return savePreparedVariantsGpu(*gpu, master.rgba, master.width,
                                       master.height, variants, baseOptions);
#endif

    std::vector<VariantResult> results;
    results.reserve(variants.size());
    for (const auto& v : variants) {
        auto [tw, th] = variantTargetSize(v, master.width, master.height);
        if (tw != master.width || th != master.height) {
            auto resized = resizeRgba(master.rgba, master.width, master.height,
                                      tw, th, v.filter);
            results.push_back(
                encodeVariantCpu(resized, tw, th, v, baseOptions));
        } else {
            results.push_back(encodeVariantCpu(master.rgba, master.width,
                                               master.height, v, baseOptions));
        }
    }
    return results;
}

std::vector<VariantResult> saveImageVariantsToMemory(
    std::span<const uint8_t> masterRgba, uint32_t width, uint32_t height,
    std::span<const SaveVariant> variants, const SaveOptions& baseOptions
#if !defined(VOLCANO_WEB) && defined(VOLCANO_GPU_ENCODE)
    , GpuVariantEncoder* gpu
#endif
) {
    PreparedImage master = prepareImage(masterRgba, width, height, baseOptions);
    if (master.rgba.empty() || master.width == 0 || master.height == 0) {
        std::vector<VariantResult> results;
        results.reserve(variants.size());
        for (const auto& v : variants) {
            VariantResult r;
            r.path = v.path;
            r.error = "empty master image";
            results.push_back(std::move(r));
        }
        return results;
    }

#if !defined(VOLCANO_WEB) && defined(VOLCANO_GPU_ENCODE)
    if (gpu)
        return savePreparedVariantsGpu(*gpu, master.rgba, master.width,
                                       master.height, variants, baseOptions,
                                       true);
#endif

    std::vector<VariantResult> results;
    results.reserve(variants.size());
    for (const auto& v : variants) {
        auto [tw, th] = variantTargetSize(v, master.width, master.height);
        if (tw != master.width || th != master.height) {
            auto resized = resizeRgba(master.rgba, master.width, master.height,
                                      tw, th, v.filter);
            results.push_back(
                encodeVariantBytes(resized, tw, th, v, baseOptions));
        } else {
            results.push_back(encodeVariantBytes(master.rgba, master.width,
                                                 master.height, v,
                                                 baseOptions));
        }
    }
    return results;
}

} // namespace volcano::encode

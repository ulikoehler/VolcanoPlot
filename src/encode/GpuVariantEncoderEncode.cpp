// volcano/encode/GpuVariantEncoderEncode.cpp — variant encode orchestration
#include "volcano/encode/GpuVariantEncoder.hpp"

#include "GpuVariantEncoderInternal.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>

namespace volcano::encode {

namespace {

std::string lowerAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

ImageFormat resolveFormat(const SaveVariant& v, const SaveOptions& base) {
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

bool autoGpuEnabled() {
    static const bool v = [] {
        const char* e = std::getenv("VOLCANO_VARIANT_GPU");
        return !(e && e[0] == '0');
    }();
    return v;
}

size_t autoGpuMinPixels() {
    static const size_t v = [] {
        const char* e = std::getenv("VOLCANO_VARIANT_GPU_MIN_PIXELS");
        if (!e || !e[0]) return size_t(0);
        return size_t(std::strtoull(e, nullptr, 10));
    }();
    return v;
}

bool gpuFormat(ImageFormat fmt) {
    return fmt == ImageFormat::Png || fmt == ImageFormat::Jpeg ||
           fmt == ImageFormat::Webp;
}

bool shouldUseGpu(const SaveVariant& v, ImageFormat fmt, size_t pixels) {
    if (v.backend == VariantBackend::Cpu) return false;
    if (v.backend == VariantBackend::Gpu) return true;
    // Auto: compute-shader resize helps any format; compute encoders are
    // used for formats that have them (gpuFormat checked at encode time).
    (void)fmt;
    return autoGpuEnabled() && pixels >= autoGpuMinPixels();
}

} // namespace

std::vector<VariantResult> GpuVariantEncoder::encodePrepared(
    std::span<const uint8_t> masterRgba, uint32_t width, uint32_t height,
    std::span<const SaveVariant> variants, const SaveOptions& base,
    bool toMemory) {
    std::vector<VariantResult> results;
    results.reserve(variants.size());
    if (!impl_ || !impl_->ready || width == 0 || height == 0 ||
        masterRgba.size() < size_t(width) * height * 4) {
        for (const auto& v : variants) {
            VariantResult r;
            r.path = v.path;
            r.error = "GPU variant pipeline unavailable";
            results.push_back(std::move(r));
        }
        return results;
    }

    bool anyGpu = false;
    for (const auto& v : variants) {
        auto [tw, th] = variantTargetSize(v, width, height);
        if (shouldUseGpu(v, resolveFormat(v, base), size_t(tw) * th)) {
            anyGpu = true;
            break;
        }
    }

    // CPU-only fast path: don't upload the master to the GPU at all.
    if (!anyGpu) {
        for (const auto& v : variants) {
            auto [tw, th] = variantTargetSize(v, width, height);
            if (tw != width || th != height) {
                auto resized = resizeRgba(masterRgba, width, height, tw, th,
                                          v.filter);
                results.push_back(toMemory
                    ? encodeVariantBytes(resized, tw, th, v, base)
                    : encodeVariantCpu(resized, tw, th, v, base));
            } else {
                results.push_back(toMemory
                    ? encodeVariantBytes(masterRgba, width, height, v, base)
                    : encodeVariantCpu(masterRgba, width, height, v, base));
            }
        }
        return results;
    }

    core::BufferDesc masterDesc{};
    masterDesc.size = size_t(width) * height * 4;
    masterDesc.usage = core::BufferUsage::Storage;
    masterDesc.hostVisible = true;
    core::Buffer masterBuf(allocator_, masterDesc);
    std::memcpy(masterBuf.mappedData(), masterRgba.data(),
                size_t(width) * height * 4);

    for (const auto& v : variants) {
        VariantResult r;
        r.path = v.path;
        auto [tw, th] = variantTargetSize(v, width, height);
        r.width = tw;
        r.height = th;
        if (tw == 0 || th == 0) {
            r.error = "invalid target size";
            results.push_back(std::move(r));
            continue;
        }
        ImageFormat fmt = resolveFormat(v, base);
        const bool wantGpu =
            shouldUseGpu(v, fmt, size_t(tw) * th);

        std::optional<core::Buffer> resizedBuf;
        core::Buffer* currentBuf = &masterBuf;
        std::vector<uint8_t> hostCopy;
        std::span<const uint8_t> hostSpan = masterRgba;
        bool haveHost = (tw == width && th == height);
        bool gpuResized = false;

        if (tw != width || th != height) {
            if (wantGpu) {
                core::Buffer rb = impl_->resize(masterBuf, width, height, tw,
                                                th, v.filter, gpuResized);
                if (rb.size() > 0) {
                    resizedBuf.emplace(std::move(rb));
                    currentBuf = &*resizedBuf;
                    haveHost = false;
                }
            }
            if (!resizedBuf) {
                hostCopy = resizeRgba(masterRgba, width, height, tw, th,
                                      v.filter);
                hostSpan = hostCopy;
                haveHost = true;
                currentBuf = nullptr;
            }
        }

        // Try the compute-shader encoders first when requested.
        if (wantGpu && gpuFormat(fmt) && currentBuf) {
            EncodeResult encRes;
            bool attempted = false;
            const auto meta = v.metadata.empty() ? base.metadata : v.metadata;
            const int quality =
                v.quality >= 0 ? v.quality : base.quality;
            const int level = v.compressionLevel >= 0
                ? v.compressionLevel : base.compressionLevel;
            if (fmt == ImageFormat::Jpeg) {
                attempted = true;
                impl_->jpeg->setMetadata(meta);
                impl_->jpeg->setQuality(quality);
                impl_->jpeg->setDpi(base.dpi);
                encRes = impl_->jpeg->encodeBuffer(currentBuf->handle(), tw,
                                                   th);
            } else if (fmt == ImageFormat::Png) {
                attempted = true;
                impl_->png->setMetadata(meta);
                impl_->png->setDpi(base.dpi);
                if (level >= 0) impl_->png->setCompressionLevel(level);
                encRes = impl_->png->encodeFromBuffer(currentBuf->handle(),
                                                      tw, th);
            } else if (fmt == ImageFormat::Webp) {
                attempted = true;
                if (!haveHost) {
                    currentBuf->invalidate();
                    hostCopy.resize(size_t(tw) * th * 4);
                    std::memcpy(hostCopy.data(), currentBuf->mappedData(),
                                hostCopy.size());
                    hostSpan = hostCopy;
                    haveHost = true;
                }
                impl_->webp->setQuality(quality);
                encRes = impl_->webp->encode(hostSpan, tw, th);
            }
            if (attempted && encRes.success) {
                if (toMemory) {
                    r.success = true;
                    r.bytes = encRes.bytes.size();
                    r.usedGpu = true;
                    r.data = std::move(encRes.bytes);
                } else if (!writeBytes(v.path, encRes.bytes)) {
                    r.error = "cannot write output file";
                } else {
                    r.success = true;
                    r.bytes = encRes.bytes.size();
                    r.usedGpu = true;
                }
                results.push_back(std::move(r));
                continue;
            }
            // Fall through to CPU on GPU failure.
        }

        if (!haveHost) {
            currentBuf->invalidate();
            hostCopy.resize(size_t(tw) * th * 4);
            std::memcpy(hostCopy.data(), currentBuf->mappedData(),
                        hostCopy.size());
            hostSpan = hostCopy;
            haveHost = true;
        }
        VariantResult cr = toMemory
            ? encodeVariantBytes(hostSpan, tw, th, v, base)
            : encodeVariantCpu(hostSpan, tw, th, v, base);
        cr.usedGpu = cr.usedGpu || gpuResized;
        results.push_back(std::move(cr));
    }
    return results;
}

std::vector<VariantResult> savePreparedVariantsGpu(
    GpuVariantEncoder& gpu, std::span<const uint8_t> masterRgba,
    uint32_t width, uint32_t height,
    std::span<const SaveVariant> variants, const SaveOptions& base,
    bool toMemory) {
    return gpu.encodePrepared(masterRgba, width, height, variants, base,
                              toMemory);
}

} // namespace volcano::encode

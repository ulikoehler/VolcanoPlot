#include "RendererInternal.hpp"
// volcano/render/Renderer.cpp
#include "volcano/render/Renderer.hpp"
#ifndef VOLCANO_WEB
#include "VulkanGpuServices.hpp"
#endif
#include "volcano/render/VectorRenderer.hpp"
#include "volcano/render/VectorWriters.hpp"
#ifndef VOLCANO_WEB
#include <volcano/encode/GpuPngEncoder.hpp>
#endif
#if !defined(VOLCANO_WEB) && defined(VOLCANO_GPU_ENCODE)
#include <volcano/encode/GpuVariantEncoder.hpp>
#endif
#include <volcano/encode/MovieWriter.hpp>
#include <volcano/plot/Animation.hpp>
#include <volcano/plot/Colormap.hpp>
#include <volcano/plot/Annotation.hpp>
#include <volcano/plot/Interaction.hpp>
#include <volcano/plot/Stroke.hpp>
#include <volcano/plot/Ticks.hpp>
#include <volcano/plot/Widgets.hpp>
#include <volcano/text/MathText.hpp>
#include "TickLayout.hpp"
#include "RotatedText.hpp"

#include <algorithm>
#include <cmath>
#include <future>
#include <limits>
#include <format>
#include <cstdlib>
#include <string>

namespace volcano::render {

Renderer::SaveDpiScope::SaveDpiScope(Renderer& r, plot::Figure& f,
                                     float dpi) : r_(r), f_(f) {
    if (dpi <= 0.0f) return;
    oldDpi_ = f_.style().dpi;
    if (std::abs(dpi - oldDpi_) < 1e-4f) return;
    auto ext = r_.backend_.extent();
    oldW_ = ext.width; oldH_ = ext.height;
    float wi = oldW_ / oldDpi_, hi = oldH_ / oldDpi_;
    f_.style().dpi = dpi;
    f_.markStale();
    r_.backend_.resize(uint32_t(wi * dpi + 0.5f),
                       uint32_t(hi * dpi + 0.5f));
    active = true;
}

Renderer::SaveDpiScope::~SaveDpiScope() {
    if (!active) return;
    f_.style().dpi = oldDpi_;
    f_.markStale();
    r_.backend_.resize(oldW_, oldH_);
}

bool Renderer::savefig(plot::Figure& figure,
                       const std::filesystem::path& path,
                       const encode::SaveOptions& options) {
    // The canvas was rendered at figure.dpi — savefig(dpi=) scales the
    // output relative to that, not a fixed 100.
    encode::SaveOptions opts = options;
    SaveDpiScope dpiScope(*this, figure, opts.dpi);
    opts.canvasDpi = figure.style().dpi;
    auto fmt = opts.format
        ? *opts.format
        : encode::formatFromPath(path).value_or(encode::ImageFormat::Png);
    switch (fmt) {
    case encode::ImageFormat::Pdf:
    case encode::ImageFormat::Svg:
    case encode::ImageFormat::Eps:
    case encode::ImageFormat::Pgf:
        return savefigVector(figure, path, opts, fmt);
    default: break;
    }

    // mpl savefig(transparent=True): every Axes patch and the Figure
    // patch become transparent unless facecolor is given (mpl applies
    // facecolor via kwargs.setdefault → it wins over 'none').
    encode::SaveOptions o = resolveSaveOpts(opts, fmt);

    uint32_t w = 0, h = 0;
    auto pixels = savefigPixels(figure, o, w, h);
    if (pixels.empty()) return false;

    // Raster formats via the GPU encoders where available: PNG does
    // adaptive per-row filtering in a compute shader (+ fast deflate),
    // JPEG/WebP do colorspace conversion + chroma downsampling on the GPU
    // and hand the planes to libjpeg/libwebp for the bitstream.
    encode::IImageEncoder* enc = nullptr;
#ifdef VOLCANO_GPU_ENCODE
    // Opt-in: GPU-hybrid encoding pays a host-visible-buffer round trip
    // that loses to the CPU encoders on discrete GPUs (bench_encode);
    // it can win on integrated/APU setups. VOLCANO_GPU_ENCODERS=1 to try.
    static const bool gpuEncOn_ = [] {
        const char* v = std::getenv("VOLCANO_GPU_ENCODERS");
        return v && v[0] == '1';
    }();
    if (gpuEncOn_ &&
        (fmt == encode::ImageFormat::Png ||
         fmt == encode::ImageFormat::Jpeg ||
         fmt == encode::ImageFormat::Webp)) {
        if (!gpuEncTried_.count(fmt)) {
            gpuEncTried_.insert(fmt);
            try {
#ifndef VOLCANO_WEB
                auto& vgpu = vkGpu(gpu());
                gpuEncs_[fmt] = encode::createGpuEncoder(
                    fmt, vgpu.device(), vgpu.graphicsQueue(),
                    vgpu.graphicsPool(), vgpu.allocator());
#endif
            } catch (const std::exception&) {
                gpuEncs_.erase(fmt); // CPU fallback
            }
        }
        if (auto it = gpuEncs_.find(fmt); it != gpuEncs_.end())
            enc = it->second.get();
    }
#endif
    return encode::saveImage(pixels, w, h, path, o, enc);
}

std::future<bool> Renderer::savefigAsync(
    plot::Figure& figure, const std::filesystem::path& path,
    const encode::SaveOptions& options) {
    encode::SaveOptions opts = options;
    SaveDpiScope dpiScope(*this, figure, opts.dpi);
    opts.canvasDpi = figure.style().dpi;
    auto fmt = opts.format
        ? *opts.format
        : encode::formatFromPath(path).value_or(encode::ImageFormat::Png);
    // Vector formats stay synchronous — they're CPU-only anyway.
    if (fmt == encode::ImageFormat::Pdf ||
        fmt == encode::ImageFormat::Svg ||
        fmt == encode::ImageFormat::Eps ||
        fmt == encode::ImageFormat::Pgf) {
        std::promise<bool> p;
        p.set_value(savefigVector(figure, path, opts, fmt));
        return p.get_future();
    }

    encode::SaveOptions o = resolveSaveOpts(opts, fmt);
    uint32_t w = 0, h = 0;
    auto pixels = savefigPixels(figure, o, w, h);
    if (pixels.empty()) {
        std::promise<bool> p;
        p.set_value(false);
        return p.get_future();
    }
    // Fresh CPU encoder per task — the cached GPU encoders aren't
    // thread-safe and (measured) slower than CPU on discrete GPUs.
    return std::async(std::launch::async,
        [px = std::move(pixels), w, h, path, o]() mutable {
            return encode::saveImage(px, w, h, path, o, nullptr);
        });
}

std::vector<encode::VariantResult> Renderer::savefigVariantsImpl(
    plot::Figure& figure, std::span<const encode::SaveVariant> variants,
    const encode::SaveOptions& options, bool toMemory) {
    encode::SaveOptions base = options;
    SaveDpiScope dpiScope(*this, figure, base.dpi);
    base.canvasDpi = figure.style().dpi;
    // Keep the savefig PNG compression default (level 3, env overridable);
    // encoders ignore irrelevant fields for other formats.
    base = resolveSaveOpts(base, encode::ImageFormat::Png);

    uint32_t w = 0, h = 0;
    auto pixels = savefigPixels(figure, base, w, h);
    if (pixels.empty()) {
        std::vector<encode::VariantResult> results;
        results.reserve(variants.size());
        for (const auto& v : variants) {
            encode::VariantResult r;
            r.path = v.path;
            r.error = "render failed";
            results.push_back(std::move(r));
        }
        return results;
    }

#if !defined(VOLCANO_WEB) && defined(VOLCANO_GPU_ENCODE)
    if (!variantEncoder_) {
        try {
            auto& vgpu = vkGpu(gpu());
            variantEncoder_ = std::make_unique<encode::GpuVariantEncoder>(
                vgpu.device(), vgpu.graphicsQueue(), vgpu.graphicsPool(),
                vgpu.allocator());
        } catch (const std::exception&) {
            variantEncoder_.reset(); // CPU fallback
        }
    }
    if (toMemory)
        return encode::saveImageVariantsToMemory(
            pixels, w, h, variants, base, variantEncoder_.get());
    return encode::saveImageVariants(pixels, w, h, variants, base,
                                     variantEncoder_.get());
#else
    if (toMemory)
        return encode::saveImageVariantsToMemory(pixels, w, h, variants, base);
    return encode::saveImageVariants(pixels, w, h, variants, base);
#endif
}

std::vector<encode::VariantResult> Renderer::savefigVariants(
    plot::Figure& figure, std::span<const encode::SaveVariant> variants,
    const encode::SaveOptions& options) {
    return savefigVariantsImpl(figure, variants, options, false);
}

std::vector<encode::VariantResult> Renderer::savefigVariantsToMemory(
    plot::Figure& figure, std::span<const encode::SaveVariant> variants,
    const encode::SaveOptions& options) {
    return savefigVariantsImpl(figure, variants, options, true);
}

std::future<std::vector<encode::VariantResult>>
Renderer::savefigVariantsAsync(
    plot::Figure& figure, std::span<const encode::SaveVariant> variants,
    const encode::SaveOptions& options) {
    bool anyGpu = false;
#if !defined(VOLCANO_WEB) && defined(VOLCANO_GPU_ENCODE)
    for (const auto& v : variants) {
        if (v.backend != encode::VariantBackend::Cpu) {
            anyGpu = true;
            break;
        }
    }
#endif
    if (anyGpu) {
        // GPU encoding uses the renderer's Vulkan queue, which is not
        // thread-safe — run the whole variant set on the caller thread.
        auto results = savefigVariants(figure, variants, options);
        std::promise<std::vector<encode::VariantResult>> p;
        p.set_value(std::move(results));
        return p.get_future();
    }

    encode::SaveOptions base = options;
    base.canvasDpi = figure.style().dpi;
    base = resolveSaveOpts(base, encode::ImageFormat::Png);
    uint32_t w = 0, h = 0;
    auto pixels = savefigPixels(figure, base, w, h);
    std::vector<encode::SaveVariant> vvec(variants.begin(), variants.end());
    if (pixels.empty()) {
        std::vector<encode::VariantResult> results;
        results.reserve(vvec.size());
        for (const auto& v : vvec) {
            encode::VariantResult r;
            r.path = v.path;
            r.error = "render failed";
            results.push_back(std::move(r));
        }
        std::promise<std::vector<encode::VariantResult>> p;
        p.set_value(std::move(results));
        return p.get_future();
    }
    return std::async(
        std::launch::async,
        [px = std::move(pixels), w, h, vvec = std::move(vvec),
         base]() mutable {
            return encode::saveImageVariants(px, w, h, vvec, base);
        });
}

encode::SaveOptions Renderer::resolveSaveOpts(encode::SaveOptions opts,
                                              encode::ImageFormat fmt) {
    if (fmt == encode::ImageFormat::Png && opts.compressionLevel < 0) {
        // Faster-than-libpng-default deflate for savefig: level 3 is
        // ~2.4x faster for ~50% larger PNGs (bench_encode). Override
        // with VOLCANO_PNG_LEVEL=0..9.
        static const int lvl = [] {
            const char* v = std::getenv("VOLCANO_PNG_LEVEL");
            return v ? std::clamp(std::atoi(v), 0, 9) : 3;
        }();
        opts.compressionLevel = lvl;
    }
    return opts;
}

std::vector<uint8_t> Renderer::savefigPixels(plot::Figure& figure,
                                             const encode::SaveOptions& opts,
                                             uint32_t& w, uint32_t& h) {
    auto savedFc = figure.style().faceColor;
    std::vector<plot::Color> savedAxFc;
    if (opts.transparent) {
        savedAxFc.reserve(figure.placements().size());
        for (auto& p : figure.placements()) {
            savedAxFc.push_back(p.axes->style().axesFaceColor);
            p.axes->style().axesFaceColor.a = 0.0f;
        }
    }
    if (opts.facecolor) {
        const auto& fc = *opts.facecolor;
        backend_.setClearColor(fc[0], fc[1], fc[2], fc[3]);
        figure.style().faceColor = plot::Color{fc[0], fc[1], fc[2], fc[3]};
    } else if (opts.transparent) {
        backend_.setClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        figure.style().faceColor.a = 0.0f;
    }
    // mpl frameon=False: the figure patch isn't drawn, leaving the
    // canvas transparent (not the white clear color).
    const bool frameless = !figure.style().frameOn;
    if (frameless) backend_.setClearColor(0.0f, 0.0f, 0.0f, 0.0f);

    prepare(figure);

    // mpl bbox_inches="tight": content may overflow the canvas (wide
    // titles, rotated tick labels, axis labels). Measure the ink union
    // first; when it exceeds the canvas, re-render into an enlarged
    // framebuffer with the original layout translated inward — mpl
    // grows the canvas around the unrescaled figure. The encode step
    // then crops to the content + pad_inches.
    auto origExt = backend_.extent();
    bool expanded = false;
    if (opts.tight && textReady_) {
        figure.layout(plot::Extent2D{origExt.width, origExt.height});
        // The measurement replays every artist through the vector
        // pipeline; an artist it cannot represent must never kill the
        // savefig — fall back to the unexpanded render in that case.
        std::optional<std::array<float, 4>> bounds;
        try {
            bounds = measureContentBounds(figure);
        } catch (const std::exception&) {
        }
        if (bounds) {
            auto [x0, y0, x1, y1] = *bounds;
            // Small safety: the measurement approximates glyph ink by
            // ascent/descent boxes and skips stroke mip offsets.
            constexpr float safety = 2.0f;
            float L = std::max(0.0f, -x0 + safety);
            float T = std::max(0.0f, -y0 + safety);
            float R = std::max(0.0f, x1 - float(origExt.width) + safety);
            float B = std::max(0.0f, y1 - float(origExt.height) + safety);
            if (L > 0.0f || T > 0.0f || R > 0.0f || B > 0.0f) {
                backend_.resize(origExt.width + uint32_t(std::ceil(L + R)),
                                origExt.height + uint32_t(std::ceil(T + B)));
                tightLayoutExtent_ = plot::Extent2D{origExt.width,
                                                    origExt.height};
                tightShiftPx_ = {L, T};
                expanded = true;
            }
        }
    }

    renderFrame(figure);

    if (expanded) {
        tightLayoutExtent_.reset();
        tightShiftPx_ = {0.0f, 0.0f};
    }

    // Restore the clear color and patches for subsequent frames.
    if (opts.transparent || opts.facecolor || frameless) {
        backend_.setClearColor(1.0f, 1.0f, 1.0f, 1.0f);
        figure.style().faceColor = savedFc;
        size_t i = 0;
        for (auto& p : figure.placements()) {
            if (i >= savedAxFc.size()) break;
            p.axes->style().axesFaceColor = savedAxFc[i++];
        }
    }

    auto pixels = backend_.readbackRgba8();
    auto ext = backend_.extent();
    if (expanded)
        backend_.resize(origExt.width, origExt.height);
    if (pixels.empty()) return {};
    w = ext.width;
    h = ext.height;
    return pixels;
}

} // namespace volcano::render

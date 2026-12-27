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

/// Content-bounds probe shared by the raster and vector tight-bbox
/// paths: lays the figure out at the current backend extent and records
/// the union of everything the VectorRenderer would emit — including
/// geometry that overflows the canvas (mpl bbox_inches='tight' expands
/// the canvas around exactly this ink).
std::optional<std::array<float, 4>> Renderer::measureContentBounds(
    plot::Figure& figure) {
    auto ext = backend_.extent();
    VectorRenderer::MeasureFn measure;
    if (textReady_)
        measure = [this](std::string_view s, float sc) {
            auto m = gpu().text().measureText(s, sc);
            return text::TextMeasure{m.width, m.height, m.ascent};
        };
    VectorRenderer::RasterFn rasterize =
        [this](const plot::Axes& axes,
               std::span<const plot::IPlot* const> plots,
               std::vector<uint8_t>& rgba, uint32_t& w, uint32_t& h) {
            ++frameSeq_;
            backend_.setClearColor(0.0f, 0.0f, 0.0f, 0.0f);
            auto cmdOwner = backend_.beginFrame();
            render::Cmd& cmd = *cmdOwner;
            gpu().spine().resetScratch();
            gpu().instancedPath().resetScratch();
            gpu().sharedPoints().resetScratch();
            gpu().text().resetScratch();
            for (auto* p : plots)
                if (p->visible)
                    const_cast<plot::IPlot*>(p)->draw(cmd, *this, axes,
                                                      p->drawRect(axes.rect));
            backend_.endFrame();
            backend_.setClearColor(1.0f, 1.0f, 1.0f, 1.0f);
            rgba = backend_.readbackRgba8();
            auto e = backend_.extent();
            w = e.width; h = e.height;
            return !rgba.empty();
        };
    VectorRenderer vr{std::move(measure), std::move(rasterize),
                      plot::Extent2D{ext.width, ext.height},
                      textReady_
                          ? VectorRenderer::TypoFn{[this](float sc) {
                                return gpu().text().fontTypoExtents(sc);
                            }}
                          : VectorRenderer::TypoFn{}};
    BoundsCanvas probe([this](std::string_view s, float sc) {
        auto m = gpu().text().measureText(s, sc);
        return text::TextMeasure{m.width, m.height, m.ascent};
    });
    vr.render(figure, probe);
    if (probe.empty) return std::nullopt;
    return std::array{probe.x0, probe.y0, probe.x1, probe.y1};
}

bool Renderer::savefigVector(plot::Figure& figure,
                             const std::filesystem::path& path,
                             const encode::SaveOptions& options,
                             encode::ImageFormat fmt) {
    VectorFormat vf;
    switch (fmt) {
    case encode::ImageFormat::Svg: vf = VectorFormat::Svg; break;
    case encode::ImageFormat::Pdf: vf = VectorFormat::Pdf; break;
    case encode::ImageFormat::Eps: vf = VectorFormat::Eps; break;
    case encode::ImageFormat::Pgf: vf = VectorFormat::Pgf; break;
    default: return false;
    }
    SaveDpiScope dpiScope(*this, figure, options.dpi);
    prepare(figure);
    auto ext = backend_.extent();
    figure.layout(plot::Extent2D{ext.width, ext.height});

    VectorOptions vo;
    vo.facecolor = !figure.style().frameOn ||
                           options.transparent
                       ? plot::Color{0, 0, 0, 0}
                   : options.facecolor
                       ? plot::Color{(*options.facecolor)[0],
                                     (*options.facecolor)[1],
                                     (*options.facecolor)[2],
                                     (*options.facecolor)[3]}
                       : figure.style().faceColor;
    vo.metadata = options.metadata;
    vo.dpi = options.dpi;

    VectorRenderer::MeasureFn measure;
    if (textReady_)
        measure = [this](std::string_view s, float sc) {
            auto m = gpu().text().measureText(s, sc);
            return text::TextMeasure{m.width, m.height, m.ascent};
        };
    // Raster fallback: draw only this run's layers for `axes` onto a
    // transparent frame and read back the whole canvas.
    VectorRenderer::RasterFn rasterize =
        [this](const plot::Axes& axes,
               std::span<const plot::IPlot* const> plots,
               std::vector<uint8_t>& rgba, uint32_t& w, uint32_t& h) {
            ++frameSeq_;   // invalidate preDraw GPU meshes from prior frames
            backend_.setClearColor(0.0f, 0.0f, 0.0f, 0.0f);
            auto cmdOwner = backend_.beginFrame();
            render::Cmd& cmd = *cmdOwner;
            gpu().spine().resetScratch();
            gpu().instancedPath().resetScratch();
            gpu().sharedPoints().resetScratch();
            gpu().text().resetScratch();
            for (auto* p : plots)
                if (p->visible)
                    const_cast<plot::IPlot*>(p)->draw(cmd, *this, axes,
                                                      p->drawRect(axes.rect));
            backend_.endFrame();
            backend_.setClearColor(1.0f, 1.0f, 1.0f, 1.0f);
            rgba = backend_.readbackRgba8();
            auto e = backend_.extent();
            w = e.width; h = e.height;
            return !rgba.empty();
        };
    auto probeMeasure = measure;  // copy — measure moves into vr below
    VectorRenderer vr{std::move(measure), std::move(rasterize),
                      plot::Extent2D{ext.width, ext.height},
                      textReady_
                          ? VectorRenderer::TypoFn{[this](float sc) {
                                return gpu().text().fontTypoExtents(sc);
                            }}
                          : VectorRenderer::TypoFn{}};

    // mpl transparent=True also clears every Axes patch (facecolor
    // 'none'), not just the figure patch.
    std::vector<plot::Color> savedAxFc;
    if (options.transparent) {
        savedAxFc.reserve(figure.placements().size());
        for (auto& p : figure.placements()) {
            savedAxFc.push_back(p.axes->style().axesFaceColor);
            p.axes->style().axesFaceColor.a = 0.0f;
        }
    }
    auto restoreAxFc = [&] {
        size_t i = 0;
        for (auto& p : figure.placements()) {
            if (i >= savedAxFc.size()) break;
            p.axes->style().axesFaceColor = savedAxFc[i++];
        }
    };

    // bbox_inches="tight": pass 1 records content bounds; pass 2 emits
    // into a tight-sized canvas shifted by (-x0+pad, -y0+pad).
    if (options.tight) {
        BoundsCanvas probe(std::move(probeMeasure));
        vr.render(figure, probe);
        if (!probe.empty) {
            // Pad in canvas pixels: pad_inches × the canvas's own dpi
            // (the vector canvas is sized in canvas px).
            float padPx = options.padInches * options.canvasDpi;
            float w = probe.x1 - probe.x0 + 2.0f * padPx;
            float h = probe.y1 - probe.y0 + 2.0f * padPx;
            auto canvas = vectorCanvas(vf, w, h, vo);
            if (!canvas) { restoreAxFc(); return false; }
            ShiftCanvas shifted(*canvas, padPx - probe.x0,
                                padPx - probe.y0);
            vr.render(figure, shifted);
            restoreAxFc();
            return canvas->finish(path);
        }
    }

    auto canvas = vectorCanvas(vf, float(ext.width), float(ext.height), vo);
    if (!canvas) { restoreAxFc(); return false; }
    vr.render(figure, *canvas);
    restoreAxFc();
    return canvas->finish(path);
}

bool Renderer::saveAnimation(plot::Animation& anim,
                             const std::filesystem::path& path, double fps,
                             std::string_view writerName) {
    auto w = encode::createMovieWriter(writerName, path);
    if (!w) return false;
    auto ext = backend_.extent();
    if (!w->open(path, ext.width, ext.height, fps)) return false;
    // GPU-side PNG filtering for APNG frames (compute shader picks the
    // per-row filter; zlib deflate stays on the CPU).
    #ifndef VOLCANO_WEB
    std::unique_ptr<encode::GpuPngEncoder> gpuEnc;
#endif
    if (auto* apng = dynamic_cast<encode::ApngWriter*>(w.get())) {
#ifndef VOLCANO_WEB
        auto& vgpu = vkGpu(gpu());
        gpuEnc = std::make_unique<encode::GpuPngEncoder>(
            vgpu.device(), vgpu.graphicsQueue(),
            vgpu.graphicsPool(), vgpu.allocator());
#endif
#ifndef VOLCANO_WEB
        auto* enc = gpuEnc.get();
        apng->setFrameFilter([enc](std::span<const uint8_t> rgba,
                                   uint32_t fw, uint32_t fh) {
            return enc->filterScanlines(rgba, fw, fh);
        });
#endif
    }
    size_t n = anim.frameCount();
    // Blit path (mpl blit=True): snapshot the static background once,
    // then per frame restore it and draw only `animated` artists.
    bool useBlit = false;
    if (anim.blit && n > 0) {
        anim.drawFrame(0);
        prepare(anim.figure());
        useBlit = blitCaptureBackground(anim.figure());
    }
    for (size_t i = 0; i < n; ++i) {
        anim.drawFrame(i);
        prepare(anim.figure());
        if (useBlit) blitDrawAnimated(anim.figure());
        else         renderFrame(anim.figure());
        auto px = backend_.readbackRgba8();
        if (px.empty() || !w->writeFrame(px)) return false;
    }
    return w->finish();
}

std::string Renderer::toJsHtml(plot::Animation& anim, double fps) {
    auto png = encode::createCpuEncoder(encode::ImageFormat::Png);
    if (!png) return {};
    std::vector<std::vector<uint8_t>> frames;
    size_t n = anim.frameCount();
    bool useBlit = false;
    if (anim.blit && n > 0) {
        anim.drawFrame(0);
        prepare(anim.figure());
        useBlit = blitCaptureBackground(anim.figure());
    }
    for (size_t i = 0; i < n; ++i) {
        anim.drawFrame(i);
        prepare(anim.figure());
        if (useBlit) blitDrawAnimated(anim.figure());
        else         renderFrame(anim.figure());
        auto px = backend_.readbackRgba8();
        if (px.empty()) return {};
        auto ext = backend_.extent();
        auto enc = png->encode(px, ext.width, ext.height);
        if (!enc.success) return {};
        frames.push_back(std::move(enc.bytes));
    }
    auto ext = backend_.extent();
    return encode::jsHtmlFromPngFrames(frames, fps, ext.width, ext.height);
}

std::string Renderer::toHtml5Video(plot::Animation& anim, double fps) {
    if (encode::FFMpegWriter::available()) {
        auto tmp = std::filesystem::temp_directory_path() / "volcano_anim.mp4";
        if (saveAnimation(anim, tmp, fps, "ffmpeg")) {
            FILE* f = std::fopen(tmp.c_str(), "rb");
            if (f) {
                std::fseek(f, 0, SEEK_END);
                long len = std::ftell(f);
                std::fseek(f, 0, SEEK_SET);
                std::vector<uint8_t> bytes;
                bytes.resize(size_t(len));
                std::fread(bytes.data(), 1, bytes.size(), f);
                std::fclose(f);
                std::filesystem::remove(tmp);
                return encode::html5VideoFromMovie(bytes);
            }
        }
    }
    return toJsHtml(anim, fps); // fallback: JS player
}

} // namespace volcano::render

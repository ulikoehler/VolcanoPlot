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

namespace {
/// backend::InputEvent → plot::Event.
plot::Event translateEvent(const backend::InputEvent& ie) {
    plot::Event e{};
    switch (ie.type) {
        case backend::InputEvent::Type::ButtonPress:
            e.type = plot::Event::Type::ButtonPress; break;
        case backend::InputEvent::Type::ButtonRelease:
            e.type = plot::Event::Type::ButtonRelease; break;
        case backend::InputEvent::Type::Motion:
            e.type = plot::Event::Type::MotionNotify; break;
        case backend::InputEvent::Type::Scroll:
            e.type = plot::Event::Type::Scroll; break;
        case backend::InputEvent::Type::KeyPress:
            e.type = plot::Event::Type::KeyPress; break;
        case backend::InputEvent::Type::KeyRelease:
            e.type = plot::Event::Type::KeyRelease; break;
        case backend::InputEvent::Type::TextInput:
            e.type = plot::Event::Type::KeyPress; break;
        case backend::InputEvent::Type::Resize:
            e.type = plot::Event::Type::Resize; break;
        default:
            e.type = plot::Event::Type::MotionNotify; break;
    }
    e.x = ie.x; e.y = ie.y;
    e.button = ie.button;
    e.buttons = ie.buttons;
    e.dblclick = ie.dblclick;
    e.step = ie.step;
    if (ie.key != 0) e.key = std::string(1, ie.key);
    else if (!ie.text.empty()) e.key = ie.text;
    e.shift = ie.shift; e.ctrl = ie.ctrl; e.alt = ie.alt;
    e.width = ie.width; e.height = ie.height;
    return e;
}
} // namespace

bool Renderer::processInput(plot::Figure& figure) {
    for (const auto& ie : backend_.takeEvents()) {
        if (ie.type == backend::InputEvent::Type::Quit) return false;
        figure.dispatch(translateEvent(ie));
    }
    return true;
}

Renderer::Renderer(backend::IBackend& backend) : backend_(backend) {}
Renderer::~Renderer() = default;

void Renderer::prepare(plot::Figure& figure) {
    gpu().ensureGraphics();
    graphicsReady_ = true;
    gpu().ensureText();
    textReady_ = gpu().textReady();

    // Upload all plot GPU resources first, so the GPU autoscale reduce can
    // operate on the uploaded point buffers.
    for (auto& p : figure.placements()) {
        for (auto& plot : p.axes->plots()) {
            plot->prepare(*this);
        }
    }
    // Compute viewports via GPU parallel min/max reduce (per-layer CPU
    // fallback for plot types without GPU buffers).
    for (auto& p : figure.placements()) {
        p.axes->autoscaleGpu(gpu().reduce());
    }
    prepared_ = true;
}

void Renderer::drawRichText(render::Cmd& cmd, plot::Rect2D scissor,
                            std::string_view text, float x, float y,
                            plot::Color color, float scale, float rotation,
                            plot::HAlign lineAlign,
                            const plot::FontProperties* font) {
    if (!textReady_ || text.empty()) return;
    font_face* face = font ? richTextFace(*font).face : nullptr;
    if (!text::containsMath(text)) {
        gpu().text().draw(cmd, scissor, text, x, y, color, scale,
                           rotation, lineAlign, face);
        return;
    }
    // Layout the math segments and emit each positioned run/rule.
    font_face* serif = gpu().text().serifFace();
    text::MeasureFn alt;
    if (mathFontset_ == text::MathFontset::DejaVuSerif && serif)
        alt = [this, serif](std::string_view s, float sc) {
            auto m = gpu().text().measureText(s, sc, serif);
            return text::TextMeasure{m.width, m.height, m.ascent};
        };
    auto lay = text::layoutMathText(text, scale,
        [this](std::string_view s, float sc) {
            auto m = gpu().text().measureText(s, sc);
            return text::TextMeasure{m.width, m.height, m.ascent};
        }, mathFontset_, alt);
    float cosR = std::cos(rotation), sinR = std::sin(rotation);
    auto rot = [&](float px, float py) {
        return plot::Point2D{x + px * cosR + py * sinR,
                             y - px * sinR + py * cosR};
    };
    for (const auto& r : lay.runs) {
        auto p = rot(r.x, r.baseline);
        font_face* rface = (r.face == 1) ? serif : face;
        gpu().text().draw(cmd, scissor, r.text, p.x, p.y,
                           color, scale * r.scale, rotation,
                           plot::HAlign::Left, rface);
    }
    for (const auto& rl : lay.rules) {
        auto p0 = rot(rl.x0, rl.y0);
        auto p1 = rot(rl.x1, rl.y0);
        plot::Point2D pts[2] = {p0, p1};
        gpu().spine().drawLineStrip(cmd, scissor, backend_.extent(),
                                     std::span{pts, 2}, color, rl.thickness);
    }
}

void Renderer::drawRichTextFx(render::Cmd& cmd, plot::Rect2D scissor,
                              std::span<const plot::PathEffect> fxs,
                              std::string_view text, float x, float y,
                              plot::Color color, float scale,
                              float rotation, plot::HAlign lineAlign,
                              float dpi,
                              const plot::FontProperties* font) {
    if (!textReady_ || text.empty()) return;
    auto normal = [&] {
        drawRichText(cmd, scissor, text, x, y, color, scale, rotation,
                     lineAlign, font);
    };
    if (fxs.empty()) { normal(); return; }
    for (const auto& fx : fxs) {
        auto off = fx.offsetPx(dpi);
        switch (fx.kind) {
        case plot::PathEffect::Kind::Normal:
            normal();
            break;
        case plot::PathEffect::Kind::Stroke: {
            // Bitmap-atlas text can't stroke glyph outlines — draw the
            // text at a disk of offsets in the foreground color, which
            // produces the same visual outline once the normal pass
            // overpaints the interior.
            plot::Color fc = fx.foreground.value_or(color);
            float rad = fx.strokeWidthPx(1.0f, dpi) * 0.5f;
            constexpr int kDirs = 8;
            for (int i = 0; i < kDirs; ++i) {
                float a = float(i) * 6.2831853f / float(kDirs);
                drawRichText(cmd, scissor, text,
                             x + off.x + rad * std::cos(a),
                             y + off.y + rad * std::sin(a),
                             fc, scale, rotation, lineAlign, font);
            }
            break;
        }
        case plot::PathEffect::Kind::LineShadow:
        case plot::PathEffect::Kind::PatchShadow:
            drawRichText(cmd, scissor, text, x + off.x, y + off.y,
                         fx.shadowFor(color), scale, rotation, lineAlign,
                         font);
            break;
        }
        if (fx.thenNormal) normal();
    }
}

void Renderer::renderFrame(plot::Figure& figure) {
    renderFrameSubset(figure, DrawSubset::All);
    // Lazily-rasterized glyphs (first CJK/fallback-face characters in a
    // frame) grow the CPU atlas mid-pass — re-upload and repaint once.
    if (textReady_ && gpu().text().atlasDirty()) {
        gpu().syncTextAtlas();
        renderFrameSubset(figure, DrawSubset::All);
    }
    figure.setStale(false);
}

bool Renderer::renderIfStale(plot::Figure& figure) {
    if (!frameValid_ || figure.stale()) {
        prepare(figure);
        renderFrame(figure);   // clears fig.stale
        frameValid_ = true;
        return true;
    }
    return false;
}

bool Renderer::blitCaptureBackground(plot::Figure& figure) {
    renderFrameSubset(figure, DrawSubset::StaticOnly);
    return backend_.blitCapture();
}

void Renderer::blitDrawAnimated(plot::Figure& figure) {
    renderFrameSubset(figure, DrawSubset::AnimatedOnly);
}

} // namespace volcano::render

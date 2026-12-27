// volcano/render/VectorRenderer.cpp — figure → VectorCanvas driver.
// Mirrors the pass order and layout math of the raster Renderer:
// grid → plots (z-order) → spines/ticks → labels → annotations →
// legend → colorbar.
#include "volcano/render/VectorRenderer.hpp"
#include "volcano/plot/Annotation.hpp"
#include "volcano/plot/Colormap.hpp"
#include "volcano/plot/Normalize.hpp"
#include "volcano/plot/Stroke.hpp"
#include "TickLayout.hpp"
#include "RotatedText.hpp"
#include "VectorRendererInternal.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

namespace volcano::render {

text::TextMeasure VectorRenderer::measure(std::string_view s, float scale) {
    if (measure_) return measure_(s, scale);
    // Fallback estimate (~DejaVu Sans proportions at the 16px reference).
    float w = 0;
    for (char c : s) w += (c == ' ' ? 0.3f : 0.6f);
    return {w * 16.0f * scale, 16.0f * scale, 12.8f * scale};
}

void VectorRenderer::richText(VectorCanvas& c, std::string_view text,
                              float x, float y, Color color, float scale,
                              float rotation, plot::HAlign lineAlign) {
    if (text.empty()) return;
    // Multi-line: emit each line, offset by the reference line height.
    const float lineH = measure("Mg", scale).height * 1.25f;
    // Block alignment matches the raster TextRenderer: `x` is the block
    // left edge; shorter lines are centered/right-aligned within the
    // widest line (for Center/Right).
    float blockW = 0.0f;
    if (lineAlign != plot::HAlign::Left) {
        size_t s = 0;
        while (true) {
            size_t nl = text.find('\n', s);
            std::string_view line =
                text.substr(s, nl == std::string_view::npos
                                   ? std::string_view::npos : nl - s);
            if (!line.empty()) blockW = std::max(blockW, measure(line, scale).width);
            if (nl == std::string_view::npos) break;
            s = nl + 1;
        }
    }
    size_t start = 0;
    int lineNo = 0;
    while (true) {
        size_t nl = text.find('\n', start);
        std::string_view line =
            text.substr(start, nl == std::string_view::npos
                                 ? std::string_view::npos : nl - start);
        float ly = y + lineNo * lineH;
        if (!volcano::text::containsMath(line)) {
            float w = measure(line, scale).width;
            float lx = x;
            if (lineAlign == plot::HAlign::Center)
                lx += (blockW - w) * 0.5f;
            else if (lineAlign == plot::HAlign::Right)
                lx += blockW - w;
            c.text({lx, ly}, line, 16.0f * scale, color, rotation);
        } else {
            float lx = x;
            auto lay = volcano::text::layoutMathText(line, scale,
                [this](std::string_view s, float sc) {
                    return measure(s, sc);
                });
            if (lineAlign == plot::HAlign::Center)
                lx += (blockW - lay.width) * 0.5f;
            else if (lineAlign == plot::HAlign::Right)
                lx += blockW - lay.width;
            for (auto& run : lay.runs)
                c.text({lx + run.x, ly + run.baseline}, run.text,
                       16.0f * run.scale, color, rotation);
            for (auto& r : lay.rules) {
                Point2D quad[4] = {
                    {lx + r.x0, ly + r.y0}, {lx + r.x1, ly + r.y0},
                    {lx + r.x1, ly + r.y0 + r.thickness},
                    {lx + r.x0, ly + r.y0 + r.thickness}};
                c.polygon(quad, color);
            }
        }
        if (nl == std::string_view::npos) break;
        start = nl + 1;
        ++lineNo;
    }
}

void VectorRenderer::richTextFx(VectorCanvas& c,
                                std::span<const plot::PathEffect> fxs,
                                std::string_view text, float x, float y,
                                Color color, float scale, float rotation,
                                plot::HAlign lineAlign, float dpi) {
    if (text.empty()) return;
    auto normal = [&] {
        richText(c, text, x, y, color, scale, rotation, lineAlign);
    };
    if (fxs.empty()) { normal(); return; }
    for (const auto& fx : fxs) {
        auto off = fx.offsetPx(dpi);
        switch (fx.kind) {
        case plot::PathEffect::Kind::Normal:
            normal();
            break;
        case plot::PathEffect::Kind::Stroke: {
            Color fc = fx.foreground.value_or(color);
            float rad = fx.strokeWidthPx(1.0f, dpi) * 0.5f;
            constexpr int kDirs = 8;
            for (int i = 0; i < kDirs; ++i) {
                float a = float(i) * 6.2831853f / float(kDirs);
                richText(c, text,
                         x + off.x + rad * std::cos(a),
                         y + off.y + rad * std::sin(a),
                         fc, scale, rotation, lineAlign);
            }
            break;
        }
        case plot::PathEffect::Kind::LineShadow:
        case plot::PathEffect::Kind::PatchShadow:
            richText(c, text, x + off.x, y + off.y,
                     fx.shadowFor(color), scale, rotation, lineAlign);
            break;
        }
        if (fx.thenNormal) normal();
    }
}

void VectorRenderer::fillRect(VectorCanvas& c, Rect2D r, Color col) {
    Point2D q[4] = {{float(r.x), float(r.y)},
                    {float(r.x + r.width), float(r.y)},
                    {float(r.x + r.width), float(r.y + r.height)},
                    {float(r.x), float(r.y + r.height)}};
    c.polygon(q, col);
}

void VectorRenderer::strokeRect(VectorCanvas& c, Rect2D r, const Pen& p) {
    Point2D q[5] = {{float(r.x), float(r.y)},
                    {float(r.x + r.width), float(r.y)},
                    {float(r.x + r.width), float(r.y + r.height)},
                    {float(r.x), float(r.y + r.height)},
                    {float(r.x), float(r.y)}};
    c.polyline(q, p);
}

void VectorRenderer::line(VectorCanvas& c, Point2D a, Point2D b,
                          const Pen& p) {
    Point2D pts[2] = {a, b};
    c.polyline(pts, p);
}

// ─── top-level ──────────────────────────────────────────────────────────────

void VectorRenderer::render(const plot::Figure& fig, VectorCanvas& canvas) {
    for (const auto* p : fig.axesDrawOrder()) {
        if (!p->axes->visible()) continue;
        emitAxes(*p->axes, p->axes->rect, canvas);
    }
    for (const auto& sf : fig.subfigs())
        render(*sf.figure, canvas);

    // Figure-level legend (mpl fig.legend) sits above all axes.
    emitFigureLegend(fig, canvas);

    // Figure-level texts (mpl fig.text / fig.texts).
    for (const auto& ft : fig.texts()) {
        if (!ft.visible || ft.detached || ft.text.empty()) continue;
        plot::Point2D pos;
        if (ft.transform) pos = ft.transform->apply({ft.x, ft.y});
        else if (ft.coords == plot::CoordSystem::Display)
            pos = {ft.x, ft.y};
        else
            pos = {ft.x * extent_.width,
                   (1.0f - ft.y) * extent_.height};
        pos.x += ft.dragOffset.x;
        pos.y += ft.dragOffset.y;
        const float fsc = ft.fontSize * fig.style().dpi / (72.0f*16.0f);
        auto m = measure(ft.text, fsc);
        if (ft.hasBbox || ft.bboxFaceColor.a > 0.0f) {
            auto al = plot::alignText(pos, ft.halign, ft.valign,
                                      m.width, m.height, m.ascent);
            emitTextBbox(canvas, al.x, al.y - m.ascent,
                         m.width, m.height, ft.bboxPadding,
                         ft.bboxFaceColor, ft.bboxEdgeColor,
                         ft.bboxEdgeWidth, ft.boxStyle,
                         ft.fontSize * fig.style().dpi / 72.0f);
        }
        auto dp = plot::alignText(pos, ft.halign, ft.valign,
                                  m.width, m.height, m.ascent);
        richTextFx(canvas, ft.pathEffects, ft.text, dp.x, dp.y, ft.color,
                   fsc, ft.rotation, ft.halign,
                   fig.style().dpi);
    }

    // Figure suptitle at top center.
    const auto& t = fig.style().title;
    if (!t.text.empty()) {
        float scale = t.font.size * fig.style().dpi / (72.0f * 16.0f);
        auto m = measure(t.text, scale);
        richText(canvas, t.text,
                 extent_.width * 0.5f - m.width * 0.5f, m.ascent + 2.0f,
                 t.color, scale, t.font.rotation, plot::HAlign::Center);
        if (t.weight == "bold" || t.font.weight == "bold")
            richText(canvas, t.text,
                     extent_.width * 0.5f - m.width * 0.5f + 0.6f,
                     m.ascent + 2.0f, t.color, scale, t.font.rotation,
                     plot::HAlign::Center);
    }

    // Figure supxlabel/supylabel — bottom center / left center rotated
    // (mirrors the raster Renderer placement).
    float labScale =
        fig.supXlabelFont.size * fig.style().dpi / (72.0f * 16.0f);
    if (!fig.supxlabel().empty()) {
        auto m = measure(fig.supxlabel(), labScale);
        richText(canvas, fig.supxlabel(),
                 extent_.width * 0.5f - m.width * 0.5f,
                 extent_.height - 4.0f - m.height + m.ascent,
                 fig.supXlabelColor, labScale, 0.0f,
                 plot::HAlign::Center);
    }
    labScale = fig.supYlabelFont.size * fig.style().dpi / (72.0f * 16.0f);
    if (!fig.supylabel().empty()) {
        auto m = measure(fig.supylabel(), labScale);
        richText(canvas, fig.supylabel(),
                 4.0f + m.ascent,
                 extent_.height * 0.5f + m.width * 0.5f,
                 fig.supYlabelColor, labScale,
                 -1.5707963267948966f /* -π/2, bottom-to-top */,
                 plot::HAlign::Center);
    }
}

void VectorRenderer::emitAxes(const plot::Axes& axes, Rect2D rect,
                              VectorCanvas& c) {
    const auto& style = axes.style();
    // Axes facecolor patch — mpl draws it iff axison && frameon.
    if (axes.axison() && axes.frameOn()) {
        auto fc = style.axesFaceColor;
        if (auto a = axes.alpha()) fc.a *= *a;
        if (fc.a > 0.0f) fillRect(c, rect, fc);
    }

    // mpl axison=False drops the axis objects (grid, ticks, labels).
    if (axes.axison()) emitGrid(axes, rect, c);
    emitPlots(axes, rect, c);
    if (axes.axison()) emitSpinesTicks(axes, rect, c);
    emitLabels(axes, rect, c);
    emitAnnotations(axes, rect, c);
    emitLegend(axes, rect, c);
    emitSizeBars(axes, rect, c);
    emitInsetIndicators(axes, rect, c);
    emitAnchoredTexts(axes, rect, c);
    emitColorbar(axes, rect, c);
}

// ─── plots (native vector + rasterized runs) ────────────────────────────────

void VectorRenderer::emitPlots(const plot::Axes& axes, Rect2D rect,
                               VectorCanvas& c) {
    auto order = axes.drawOrder();
    c.pushClip(rect);
    size_t i = 0;
    while (i < order.size()) {
        const auto* p = order[i];
        if (!p->visible) { ++i; continue; }  // mpl set_visible(False)
        if (p->canEmitVector() && !p->rasterized) {
            // mpl clip_on=False → emit outside the axes clip group.
            if (!p->clipOn) c.popClip();
            const_cast<plot::IPlot*>(p)->emitVector(c, axes, rect);
            if (!p->clipOn) c.pushClip(rect);
            ++i;
            continue;
        }
        // Contiguous run of rasterized/non-native layers → one image.
        std::vector<const plot::IPlot*> run;
        while (i < order.size() &&
               !(order[i]->canEmitVector() && !order[i]->rasterized)) {
            if (order[i]->visible) run.push_back(order[i]);
            ++i;
        }
        std::vector<uint8_t> rgba; uint32_t w = 0, h = 0;
        if (rasterize_ && rasterize_(axes, run, rgba, w, h) && !rgba.empty())
            c.image({0, 0, w, h}, w, h, rgba);
    }
    c.popClip();
}

} // namespace volcano::render

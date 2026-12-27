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

text::TextRenderer::TextMetrics
Renderer::measureRichText(std::string_view text, float scale) {
    if (!text::containsMath(text))
        return gpu().text().measureText(text, scale);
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
    return {lay.width, lay.ascent + lay.descent, lay.ascent};
}

text::TextRenderer::FaceMatch
Renderer::richTextFace(const plot::FontProperties& font) {
    return gpu().text().faceFor(font.family, font.style, font.weight);
}

Renderer::AxisLabelDepths Renderer::measureAxisLabelDepths(
        const plot::Axes& axes, plot::Rect2D rect) {
    AxisLabelDepths d{};
    if (!textReady_) return d;
    const auto& style = axes.style();
    const float figDpi =
        axes.figure() ? axes.figure()->dpi() : style.dpi;
    const float xTickScale =
        style.xAxis.tickFont.size * figDpi / (72.0f * 16.0f);
    const float yTickScale =
        style.yAxis.tickFont.size * figDpi / (72.0f * 16.0f);
    const float xLabelScale =
        style.xAxis.labelFont.size * figDpi / (72.0f * 16.0f);
    const float yLabelScale =
        style.yAxis.labelFont.size * figDpi / (72.0f * 16.0f);
    const auto& vp = axes.viewport();
    bool has3D = std::ranges::any_of(axes.drawOrder(),
        [](const plot::IPlot* pl) { return pl->is3D(); });

    if (!has3D && style.xAxis.visible && !style.xAxis.label.empty()) {
        const auto& tc = style.xAxis.ticks;
        auto xTicks = axisTicks(tc, axes.xscale(), vp.x.min, vp.x.max,
                                float(rect.width), style.xAxis.tickFont.size,
                                figDpi, false);
        plot::ScalarFormatter defaultFmt;
        plot::FormatStrFormatter strFmt("");
        plot::LogFormatterMathtext logFmt;
        plot::Formatter* fmt = axisFormatter(tc, xTicks, style, axes.xscale(),
                                             vp.x.min, vp.x.max,
                                             defaultFmt, strFmt, logFmt);
        float outLen = tc.majorSize * figDpi / 72.0f * (1.0f - tickInFrac(tc));
        float tickLabelH = 0.0f;
        int i = 0;
        for (float tick : xTicks) {
            float px = rect.x + axes.dataToFraction({tick, 0.0f}).x *
                       rect.width;
            if (px < rect.x || px > rect.x + rect.width) { ++i; continue; }
            auto label = tickLabel(tc, *fmt, tick, i++);
            if (label.empty()) continue;
            auto m = measureRichText(label, xTickScale);
            float rot = style.xAxis.tickFont.rotation;
            tickLabelH = std::max(tickLabelH,
                m.height * std::abs(std::cos(rot)) +
                m.width * std::abs(std::sin(rot)));
        }
        auto m = measureRichText(style.xAxis.label, xLabelScale);
        d.x = outLen + tc.majorPad * figDpi / 72.0f + tickLabelH +
              style.xAxis.labelPad * figDpi / 72.0f + m.height;
    }

    if (!has3D && style.yAxis.visible && !style.yAxis.label.empty()) {
        const auto& tc = style.yAxis.ticks;
        auto yTicks = axisTicks(tc, axes.yscale(), vp.y.min, vp.y.max,
                                float(rect.height), style.yAxis.tickFont.size,
                                figDpi, true);
        plot::ScalarFormatter defaultFmt;
        plot::FormatStrFormatter strFmt("");
        plot::LogFormatterMathtext logFmt;
        plot::Formatter* fmt = axisFormatter(tc, yTicks, style, axes.yscale(),
                                             vp.y.min, vp.y.max,
                                             defaultFmt, strFmt, logFmt);
        float outLen = tc.majorSize * figDpi / 72.0f * (1.0f - tickInFrac(tc));
        float tickLabelW = 0.0f;
        int i = 0;
        for (float tick : yTicks) {
            float py = rect.y + rect.height -
                       axes.dataToFraction({0.0f, tick}).y * rect.height;
            if (py < rect.y || py > rect.y + rect.height) { ++i; continue; }
            auto label = tickLabel(tc, *fmt, tick, i++);
            if (label.empty()) continue;
            auto m = measureRichText(label, yTickScale);
            float rot = style.yAxis.tickFont.rotation;
            tickLabelW = std::max(tickLabelW,
                m.width * std::abs(std::cos(rot)) +
                m.height * std::abs(std::sin(rot)));
        }
        auto m = measureRichText(style.yAxis.label, yLabelScale);
        d.y = outLen + tc.majorPad * figDpi / 72.0f + tickLabelW +
              style.yAxis.labelPad * figDpi / 72.0f + m.height;
    }
    return d;
}

void Renderer::alignAxesLabels(plot::Figure& figure) {
    struct Entry { plot::Axes* ax; float depth; uint32_t key; };
    std::vector<Entry> xs, ys;
    for (auto& p : figure.placements()) {
        plot::Axes* ax = p.axes.get();
        ax->xLabelShiftPx = ax->yLabelShiftPx = 0.0f;
        if (p.mode != plot::PlacementMode::Grid) continue;
        auto d = measureAxisLabelDepths(*ax, ax->rect);
        // mpl grouping: bottom xlabels share rowspan.stop, top labels
        // rowspan.start; left ylabels share colspan.start, right labels
        // colspan.stop.
        if (figure.alignXLabels() && d.x > 0.0f)
            xs.push_back({ax, d.x, ax->xTicksTop()
                                   ? p.spec.row
                                   : p.spec.row + p.spec.rowSpan});
        if (figure.alignYLabels() && d.y > 0.0f)
            ys.push_back({ax, d.y, ax->yTicksRight()
                                   ? p.spec.col + p.spec.colSpan
                                   : p.spec.col});
    }
    auto groupMax = [](const std::vector<Entry>& v, uint32_t key) {
        float m = 0.0f;
        for (const auto& e : v) if (e.key == key) m = std::max(m, e.depth);
        return m;
    };
    for (auto& e : xs) e.ax->xLabelShiftPx = groupMax(xs, e.key) - e.depth;
    for (auto& e : ys) e.ax->yLabelShiftPx = groupMax(ys, e.key) - e.depth;
}

} // namespace volcano::render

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

void Renderer::drawText(render::Cmd& cmd, const plot::Axes& axes,
                        plot::Rect2D rect) {
    if (!textReady_) return;

    const auto& style = axes.style();
    // mpl: pt→px conversions use the *figure* dpi.
    const float figDpi =
        axes.figure() ? axes.figure()->dpi() : style.dpi;
    // Skip text rendering if axes are not visible (e.g. flat test style).
    // mpl axison=False still draws the title — it's a figure artist,
    // not part of the axis furniture.
    if ((!axes.axison() ||
         (!style.xAxis.visible && !style.yAxis.visible)) &&
        style.title.text.empty()) {
        return;
    }
    // Text scale: element font sizes are in points at style.dpi; the
    // atlas renders 16px at scale 1.
    // mpl: each text element has its own size rcParam — title
    // (axes.titlesize='large'), axis labels (axes.labelsize='medium'),
    // tick labels (xtick/ytick.labelsize='medium'). Honor the
    // per-element FontProperties.size (set via fontsize/labelsize kwargs
    // or style presets like seaborn contexts).
    const float titleScale =
        style.title.font.size * figDpi / (72.0f * 16.0f);
    const float xTickScale =
        style.xAxis.tickFont.size * figDpi / (72.0f * 16.0f);
    const float yTickScale =
        style.yAxis.tickFont.size * figDpi / (72.0f * 16.0f);
    const float xLabelScale =
        style.xAxis.labelFont.size * figDpi / (72.0f * 16.0f);
    const float yLabelScale =
        style.yAxis.labelFont.size * figDpi / (72.0f * 16.0f);
    // mpl: tick labels and the offset text use the axis color unless
    // tick_params labelcolor/colors overrode it.
    const auto xTickColor =
        style.xAxis.ticks.labelColor.value_or(style.xAxis.color);
    const auto yTickColor =
        style.yAxis.ticks.labelColor.value_or(style.yAxis.color);

    // Use the full framebuffer as the scissor rect so text outside the
    // axes rect (labels, title) is not clipped.
    auto ext = backend_.extent();
    plot::Rect2D fullRect{0, 0, ext.width, ext.height};

    // Gap between a tick mark and its label comes from the axis's tick
    // pad (matplotlib xtick.major.pad=3.5pt / xtick.minor.pad=3.4pt).

    // --- Title ---
    if (!style.title.text.empty()) {
        auto m = measureRichText(style.title.text, titleScale);
        float cx = rect.x + rect.width / 2.0f - m.width / 2.0f;
        // Position above the axes: text bottom at rect.y - padding.
        // text bottom = y + descent = y + (height - ascent)
        // So y = rect.y - pad - (height - ascent) = rect.y - pad - height + ascent
        // mpl title.set_y: the anchor sits at title.y axes fraction
        // (extra (y-1)*H above the top edge).
        float cy = float(rect.y)
                   - (style.title.y - 1.0f) * float(rect.height)
                   - style.title.pad * figDpi / 72.0f -
                   m.height + m.ascent;
        auto tm = richTextFace(style.title.font);
        drawRichText(cmd, fullRect,
            style.title.text, cx, cy, style.title.color, titleScale,
            style.title.font.rotation, plot::HAlign::Center,
            &style.title.font);
        // Faux bold: second pass offset ~0.6px when no real bold face.
        if ((style.title.weight == "bold" ||
             style.title.font.weight == "bold") && !tm.bold)
            drawRichText(cmd, fullRect,
                style.title.text, cx + 0.6f, cy, style.title.color,
                titleScale,
                style.title.font.rotation, plot::HAlign::Center,
                &style.title.font);
    }

    // mpl axison=False: no tick/axis labels (axis objects removed from
    // the draw list); the title above is still emitted.
    if (!axes.axison()) return;

    // Polar axes: theta/r labels are drawn with the polar spine
    // furniture; geo axes draw degree labels on the frame instead.
    if (axes.projection().kind == plot::ProjectionKind::Polar ||
        isGeoProj(axes.projection().kind)) return;

    drawXAxisText(cmd, axes, rect);
    drawYAxisText(cmd, axes, rect);
}

} // namespace volcano::render

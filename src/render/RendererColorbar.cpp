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

void Renderer::drawColorbar(render::Cmd& cmd, const plot::Axes& axes,
                            plot::Rect2D rect) {
    if (!graphicsReady_ || !textReady_) return;
    const auto& style = axes.style();
    if (!style.colorbar.visible) return;
    // mpl colorbar tick labels + label use font.size pt at figure dpi.
    const float cbDpi =
        axes.figure() ? axes.figure()->dpi() : style.dpi;
    const float cbScale = style.fontSize * cbDpi / (72.0f * 16.0f);

    // The colorbar is tied to its mappable's value range (matplotlib:
    // the mappable's norm); default is the first colormap-mapped plot.
    // Fall back to the z viewport for 3D-style plots that don't expose
    // a scalar range.
    const auto& cbsEarly = style.colorbar;
    float valueMin = 0.0f, valueMax = 1.0f;
    bool hasRange = false;
    if (cbsEarly.mappable) {
        if (auto vr = cbsEarly.mappable->valueRange(); vr && vr->valid()) {
            valueMin = vr->min; valueMax = vr->max; hasRange = true;
        }
    }
    if (!hasRange && cbsEarly.explicitRange &&
        cbsEarly.explicitRange->valid()) {
        valueMin = cbsEarly.explicitRange->min;
        valueMax = cbsEarly.explicitRange->max;
        hasRange = true;
    }
    if (!hasRange)
        for (const auto& plot : axes.plots()) {
            if (auto vr = plot->valueRange(); vr && vr->valid()) {
                valueMin = vr->min;
                valueMax = vr->max;
                hasRange = true;
                break;
            }
        }
    if (!hasRange) {
        const auto& vp = axes.viewport();
        if (vp.z.span() > 0) {
            valueMin = vp.z.min;
            valueMax = vp.z.max;
            hasRange = true;
        }
    }
    if (!hasRange) return;

    auto ext = backend_.extent();
    plot::Rect2D fullRect{0, 0, ext.width, ext.height};

    // Layout: vertical color strip to the right of the axes. mpl
    // make_axes places the cax in the right `fraction` slice of the
    // pre-shrink parent box (tracked on the axes by Figure layout);
    // for axes that didn't shrink (insets, overlays) fall back to a
    // region just outside the axes rect.
    const auto& cbs = style.colorbar;
    // mpl cax: the axes' own rect IS the colorbar region (strip +
    // tick-label space), no pad-relative placement.
    plot::Rect2D region = cbs.caxMode ? rect : axes.colorbarRegion();
    float regionX, regionW;
    if (region.width > 0) {
        regionX = float(region.x);
        regionW = float(region.width);
    } else {
        regionX = float(rect.x) + float(rect.width) +
                  cbs.pad * float(rect.width);
        regionW = cbs.fraction * float(rect.width);
    }
    float stripX = cbs.padding > 0.0f
        ? float(rect.x) + float(rect.width) + cbs.padding
        : regionX;
    // mpl: cax box is the region shrunk vertically by `shrink` and
    // anchored (0, 0.5); set_box_aspect then narrows the width to
    // height/aspect when the region is wider (aspect=20 default).
    float stripH = float(rect.height) * cbs.shrink;
    float stripY = float(rect.y) + (float(rect.height) - stripH) * 0.5f;
    float stripW = cbs.width > 0.0f
        ? cbs.width
        : std::min(regionW, stripH / cbs.aspect);
    bool extMin = (cbs.extend == "min" || cbs.extend == "both");
    bool extMax = (cbs.extend == "max" || cbs.extend == "both");
    // mpl: extension length = extendfrac·strip-length (auto → 0.05).
    float extFrac = cbs.extendfrac > 0.0f ? cbs.extendfrac : 0.05f;
    float extH = extFrac * stripH;
    float bodyY0 = stripY + (extMax ? extH : 0.0f);
    float bodyY1 = stripY + stripH - (extMin ? extH : 0.0f);
    float bodyH = bodyY1 - bodyY0;

    // Colormap/norm resolution (mpl): the mappable's cmap/norm win over
    // the style's name/explicit norm, which wins over the default.
    auto mappableNorm = cbs.mappable ? cbs.mappable->norm() : nullptr;
    const plot::Colormap& cmap =
        cbs.cmapPtr ? *cbs.cmapPtr
        : (cbs.mappable && cbs.mappable->cmap() ? *cbs.mappable->cmap()
           : plot::Colormap::byName(style.colorbar.colormap));
    const plot::Normalize* effNorm =
        cbs.norm ? cbs.norm.get() : mappableNorm.get();
    auto sampleAt = [&](float t) -> plot::Color {
        plot::Color c;
        if (effNorm) {
            float v = valueMin + t * (valueMax - valueMin);
            c = cmap.sample((*effNorm)(v));
        } else {
            c = cmap.sample(t);
        }
        c.a *= cbs.alpha; // mpl fig.colorbar(alpha=)
        return c;
    };

    if (cbs.orientation == "horizontal") {
        // mpl make_axes horizontal: strip fills the bottom region slice;
        // thickness = min(region height, stripW/aspect); ticks below.
        float regionY = region.height > 0 ? float(region.y)
            : float(rect.y) + float(rect.height) +
                  cbs.pad * float(rect.height);
        float regionH = region.height > 0 ? float(region.height)
            : cbs.fraction * float(rect.height);
        float stripW = float(rect.width) * cbs.shrink;
        float stripX = float(rect.x) + (float(rect.width) - stripW) * 0.5f;
        float stripH = cbs.width > 0.0f
            ? cbs.width : std::min(regionH, stripW / cbs.aspect);
        float stripY = cbs.padding > 0.0f
            ? float(rect.y) + float(rect.height) + cbs.padding
            : regionY;
        // mpl: extension length = extendfrac·strip-length (auto→0.05).
        float extW = extFrac * stripW;
        float bodyX0 = stripX + (extMin ? extW : 0.0f);
        float bodyX1 = stripX + stripW - (extMax ? extW : 0.0f);
        float bodyW = bodyX1 - bodyX0;

        // Left-to-right gradient: min at left, max at right.
        float segW = bodyW / 64.0f;
        for (uint32_t i = 0; i < 64; ++i) {
            float t = float(i) / 63.0f;
            gpu().spine().drawFilledRect(cmd, fullRect, ext,
                {int32_t(bodyX0 + i * segW), int32_t(stripY),
                 uint32_t(segW) + 1, uint32_t(stripH)},
                sampleAt(t));
        }
        plot::Extent2D res2{ext.width, ext.height};
        if (extMin) {   // left-pointing extension
            if (cbs.extendrect) {
                gpu().spine().drawFilledRect(cmd, fullRect, ext,
                    {int32_t(bodyX0 - extW), int32_t(stripY),
                     uint32_t(extW), uint32_t(stripH)},
                    sampleAt(0.0f));
            } else {
                plot::Point2D tri[3] = {
                    {bodyX0, stripY}, {bodyX0, stripY + stripH},
                    {bodyX0 - extW, stripY + stripH * 0.5f}};
                gpu().spine().drawTriangles(cmd, fullRect, res2, tri,
                                             sampleAt(0.0f));
            }
        }
        if (extMax) {   // right-pointing extension
            if (cbs.extendrect) {
                gpu().spine().drawFilledRect(cmd, fullRect, ext,
                    {int32_t(bodyX1), int32_t(stripY),
                     uint32_t(extW), uint32_t(stripH)},
                    sampleAt(1.0f));
            } else {
                plot::Point2D tri[3] = {
                    {bodyX1, stripY}, {bodyX1, stripY + stripH},
                    {bodyX1 + extW, stripY + stripH * 0.5f}};
                gpu().spine().drawTriangles(cmd, fullRect, res2, tri,
                                             sampleAt(1.0f));
            }
        }
        gpu().spine().drawRect(cmd, fullRect, ext,
            {int32_t(bodyX0), int32_t(stripY),
             uint32_t(bodyW), uint32_t(stripH)},
            style.colorbar.edgeColor, 1.0f);

        // mpl Colorbar.set_ticks overrides auto-located ticks;
        // set_ticklabels replaces the formatted labels positionally;
        // log/symlog norms get locator ticks via colorbarTicks.
        auto cbt = colorbarTicks(cbs.ticks, cbs.tickLabels,
                                 cbs.minorTicksOn, effNorm,
                                 valueMin, valueMax, cbs.format);
        for (size_t ti = 0; ti < cbt.majors.size(); ++ti) {
            float tick = cbt.majors[ti];
            float t = effNorm ? (*effNorm)(tick)
                               : (tick - valueMin) / (valueMax - valueMin);
            if (t < 0.0f || t > 1.0f) continue;   // mpl clips to the bar
            float x = bodyX0 + t * bodyW;
            plot::Point2D tickPts[2] = {
                {x, stripY + stripH}, {x, stripY + stripH + 4.0f}};
            gpu().spine().drawLineStrip(cmd, fullRect, ext, tickPts,
                                         style.colorbar.edgeColor, 1.0f);
            drawRichText(cmd, fullRect, cbt.labels[ti],
                         x - 8.0f, stripY + stripH + 14.0f,
                         style.colorbar.labelColor, cbScale);
        }
        // Minor marks from colorbarTicks (log subs or /5 divisions).
        for (float mv : cbt.minors) {
            float t = effNorm
                ? (*effNorm)(mv)
                : (mv - valueMin) / (valueMax - valueMin);
            if (t <= 0.0f || t >= 1.0f) continue;
            float x = bodyX0 + t * bodyW;
            plot::Point2D mTick[2] = {
                {x, stripY + stripH},
                {x, stripY + stripH + 2.0f}};
            gpu().spine().drawLineStrip(cmd, fullRect, ext, mTick,
                                style.colorbar.edgeColor, 1.0f);
        }
        // mpl colorbar.set_label — centered under the horizontal strip.
        if (!cbs.label.empty()) {
            auto m = gpu().text().measureText(cbs.label, cbScale);
            gpu().text().draw(cmd, fullRect, cbs.label,
                               bodyX0 + bodyW * 0.5f - m.width * 0.5f,
                               stripY + stripH + 30.0f,
                               style.colorbar.labelColor, cbScale);
        }
        return;
    }

    // Draw the color strip as a series of horizontal segments.
    uint32_t segments = 64;
    float segH = bodyH / segments;
    for (uint32_t i = 0; i < segments; ++i) {
        // Max value at the top of the strip (matplotlib orientation).
        float t = 1.0f - float(i) / float(segments - 1);
        auto color = sampleAt(t);
        float y = bodyY0 + i * segH;
        gpu().spine().drawFilledRect(cmd, fullRect, ext,
            {int32_t(stripX), int32_t(y), uint32_t(stripW), uint32_t(segH) + 1},
            color);
    }

    // Extend triangles (matplotlib colorbar extend=...). Min extension at
    // the bottom, max at the top; colored with the strip's end color.
    plot::Extent2D res{ext.width, ext.height};
    if (extMin) {
        // mpl extendrect → rectangular extension; else downward
        // triangle under the strip.
        if (cbs.extendrect) {
            gpu().spine().drawFilledRect(cmd, fullRect, ext,
                {int32_t(stripX), int32_t(bodyY1),
                 uint32_t(stripW), uint32_t(extH)},
                sampleAt(0.0f));
        } else {
            plot::Point2D tri[3] = {
                {stripX, bodyY1}, {stripX + stripW, bodyY1},
                {stripX + stripW * 0.5f, bodyY1 + extH}};
            gpu().spine().drawTriangles(cmd, fullRect, res, tri,
                                         sampleAt(0.0f));
        }
    }
    if (extMax) {
        if (cbs.extendrect) {
            gpu().spine().drawFilledRect(cmd, fullRect, ext,
                {int32_t(stripX), int32_t(bodyY0 - extH),
                 uint32_t(stripW), uint32_t(extH)},
                sampleAt(1.0f));
        } else {
            plot::Point2D tri[3] = {
                {stripX, bodyY0}, {stripX + stripW, bodyY0},
                {stripX + stripW * 0.5f, bodyY0 - extH}};
            gpu().spine().drawTriangles(cmd, fullRect, res, tri,
                                         sampleAt(1.0f));
        }
    }

    // Draw border around the strip body (plus extend outlines).
    gpu().spine().drawRect(cmd, fullRect, ext,
        {int32_t(stripX), int32_t(bodyY0), uint32_t(stripW), uint32_t(bodyH)},
        style.colorbar.edgeColor, 1.0f);

    // Draw tick labels — positioned on the strip body (inside extends);
    // when a custom norm is set, tick t goes through it (matplotlib norm).
    // mpl Colorbar.set_ticks/set_ticklabels override the auto ticks;
    // log/symlog norms get locator-appropriate ticks (colorbarTicks).
    auto cbt = colorbarTicks(cbs.ticks, cbs.tickLabels, cbs.minorTicksOn,
                             effNorm, valueMin, valueMax, cbs.format);
    for (size_t ti = 0; ti < cbt.majors.size(); ++ti) {
        float tick = cbt.majors[ti];
        float t = effNorm ? (*effNorm)(tick)
                           : (tick - valueMin) / (valueMax - valueMin);
        if (t < 0.0f || t > 1.0f) continue;   // mpl clips to the bar
        float y = bodyY0 + (1.0f - t) * bodyH;  // top = max, bottom = min
        // Draw tick mark.
        plot::Point2D tickPts[2] = {
            {stripX + stripW, y},
            {stripX + stripW + 4.0f, y},
        };
        gpu().spine().drawLineStrip(cmd, fullRect, ext, tickPts,
                                     style.colorbar.edgeColor, 1.0f);
        // Draw label (rich text for "$10^{k}$" mathtext labels).
        drawRichText(cmd, fullRect, cbt.labels[ti],
                     stripX + stripW + 8.0f, y + 6.0f,
                     style.colorbar.labelColor, cbScale);
    }
    // Minor marks: locator subs for log norms, /5 subdivisions for
    // linear norms with minorticks_on (colorbarTicks supplies them).
    for (float mv : cbt.minors) {
        float t = effNorm
            ? (*effNorm)(mv)
            : (mv - valueMin) / (valueMax - valueMin);
        if (t <= 0.0f || t >= 1.0f) continue;
        float y = bodyY0 + (1.0f - t) * bodyH;
        plot::Point2D mTick[2] = {
            {stripX + stripW, y},
            {stripX + stripW + 2.0f, y}};
        gpu().spine().drawLineStrip(cmd, fullRect, ext, mTick,
                            style.colorbar.edgeColor, 1.0f);
    }

    // mpl colorbar.set_label — rotated alongside a vertical strip,
    // right of the tick labels.
    if (!cbs.label.empty()) {
        auto m = gpu().text().measureText(cbs.label, cbScale);
        gpu().text().draw(cmd, fullRect, cbs.label,
                           stripX + stripW + 26.0f,
                           bodyY0 + bodyH * 0.5f + m.width * 0.5f,
                           style.colorbar.labelColor, cbScale,
                           -float(M_PI) / 2.0f);
    }
}

} // namespace volcano::render

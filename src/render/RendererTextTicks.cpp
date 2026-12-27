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

void Renderer::drawXAxisText(render::Cmd& cmd, const plot::Axes& axes,
                             plot::Rect2D rect) {
    const auto& style = axes.style();
    const float figDpi =
        axes.figure() ? axes.figure()->dpi() : style.dpi;
    const auto& vp = axes.viewport();
    bool has3D = std::ranges::any_of(axes.drawOrder(),
        [](const plot::IPlot* pl) { return pl->is3D(); });
    const float xTickScale =
        style.xAxis.tickFont.size * figDpi / (72.0f * 16.0f);
    const float xLabelScale =
        style.xAxis.labelFont.size * figDpi / (72.0f * 16.0f);
    const auto xTickColor =
        style.xAxis.ticks.labelColor.value_or(style.xAxis.color);
    auto ext = backend_.extent();
    plot::Rect2D fullRect{0, 0, ext.width, ext.height};
    if (!has3D && style.xAxis.visible) {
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
        const auto& xf = axes.xFurniture();
        float outLen = tc.majorSize * figDpi / 72.0f * (1.0f - tickInFrac(tc));
        const float kTickSpacing = tc.majorPad * figDpi / 72.0f;
        // mpl label_outer: tick labels (and the offset text) are hidden
        // on axes that are not on the last row.
        const bool labelsHidden = axes.xTickLabelsHidden();
        // mpl: tick labels and the axis label ride on the spine — a
        // repositioned bottom/top spine moves them (set_position).
        auto edgeFor = [&](bool top) {
            float e = top ? float(rect.y) : float(rect.y + rect.height);
            const auto& spec = axes.spines().side(top ? "top" : "bottom");
            if (spec.positionSet)
                e = axes.spineLine(top ? "top" : "bottom", rect).pos;
            return e;
        };
        float tickLabelH = 0.0f;
        int i = 0;
        auto drawLabelsSide = [&](bool top) {
            float edge = edgeFor(top);
            float d = top ? -1.0f : 1.0f;
            float tickEnd = edge + d * outLen;
            for (float tick : xTicks) {
                float px = rect.x + axes.dataToFraction({tick, 0.0f}).x * rect.width;
                if (px < rect.x || px > rect.x + rect.width) { ++i; continue; }
                auto label = tickLabel(tc, *fmt, tick, i++);
                if (label.empty() || tc.hiddenLabels.contains(i - 1))
                    continue;
                auto m = measureRichText(label, xTickScale);
                float rot = style.xAxis.tickFont.rotation;
                // Rotated bbox height = h·|cosθ| + w·|sinθ| — the
                // xlabel clears the full rotated extent (mpl unions
                // the rotated tick bboxes for label placement).
                tickLabelH = std::max(tickLabelH,
                    m.height * std::abs(std::cos(rot)) +
                    m.width * std::abs(std::sin(rot)));
                // mpl XTick label1/label2: ha='center', va='top' below
                // the axis / 'bottom' above it, anchored at the tick
                // with the tick pad. rotation_mode='default': the bbox
                // is rotated first, then aligned — so rotated labels
                // stay centered on the tick by their rotated extents.
                const float descent = m.height - m.ascent;
                float anchorY = top ? tickEnd - kTickSpacing
                                    : tickEnd + kTickSpacing;
                auto org = alignRotatedText(
                    px, anchorY, m.width, m.ascent, descent, rot,
                    style.xAxis.tickFont.halign,
                    top ? plot::VAlign::Bottom : plot::VAlign::Top);
                drawRichText(cmd, fullRect, label, org.x, org.y, xTickColor,
                             xTickScale, rot, plot::HAlign::Left,
                             &style.xAxis.tickFont);
            }
            // Minor tick labels: an explicit minor formatter, or mpl's
            // default log-axis minor labels (LogFormatterSciNotation with
            // minor_thresholds suppression on crowded axes).
            if (logMinorLabels(tc, axes.xscale())) {
                auto minor = axisMinorTicks(tc, axes.xscale(), vp.x.min,
                                            vp.x.max, xTicks);
                plot::LogFormatterSciNotation defMinorFmt;
                plot::Formatter* mfmt = tc.minorFormatter
                                            ? tc.minorFormatter.get()
                                            : &defMinorFmt;
                mfmt->setViewInterval(vp.x.min, vp.x.max);
                mfmt->setLocs(minor);
                float mScale = xTickScale;
                float mEnd = edge + d * tc.minorSize * figDpi / 72.0f *
                                (1.0f - tickInFrac(tc));
                float mGap = tc.minorPad * figDpi / 72.0f;
                int mi = 0;
                for (float t : minor) {
                    float px = rect.x + axes.dataToFraction({t, 0.0f}).x * rect.width;
                    if (px < rect.x || px > rect.x + rect.width) { ++mi; continue; }
                    auto label = fmtLabel(*mfmt, t, mi++);
                    if (label.empty() ||
                        tc.hiddenMinorLabels.contains(mi - 1))
                        continue;
                    auto m = measureRichText(label, mScale);
                    float x = px - m.width * 0.5f;
                    float y = top ? mEnd - mGap - m.height + m.ascent * 0.5f
                                  : mEnd + mGap + m.ascent;
                    drawRichText(cmd, fullRect, label, x, y, xTickColor,
                                 mScale, 0.0f, plot::HAlign::Left,
                                 &style.xAxis.tickFont);
                }
            }
        };
        if (!labelsHidden) {
            if (xf.labelsNear) drawLabelsSide(false);
            if (xf.labelsFar) drawLabelsSide(true);
        }
        // Offset/scientific text at the axis end (matplotlib "+1e4"),
        // on the label side (mpl offsetText follows _tick_position).
        const bool offTop = xf.labelsFar && !xf.labelsNear;
        auto off = fixMinus(fmt->offsetText());
        if (!labelsHidden && !off.empty()) {
            auto m = measureRichText(off, xTickScale * 0.8f);
            float x = rect.x + rect.width - m.width * 0.5f;
            float edge = edgeFor(offTop);
            float d = offTop ? -1.0f : 1.0f;
            float tickEnd = edge + d * outLen;
            float y = offTop ? tickEnd - kTickSpacing - m.height + m.ascent
                             : tickEnd + kTickSpacing + m.height + m.ascent * 0.2f;
            drawRichText(cmd, fullRect, off, x, y, xTickColor, xTickScale * 0.8f,
                         0.0f, plot::HAlign::Left, &style.xAxis.tickFont);
        }

        // --- Secondary x axis (mpl secondary_xaxis): top-side tick
        // labels in transformed units via the inverse map.
        if (auto sec = axes.secondaryX()) {
            float slo = sec->forward(vp.x.min), shi = sec->forward(vp.x.max);
            auto sTicks = axisTicks(tc, plot::AxisScale{}, slo, shi,
                                    float(rect.width), style.xAxis.tickFont.size,
                                    figDpi, false);
            plot::ScalarFormatter sFmt;
            sFmt.setLocs(sTicks);
            for (float st : sTicks) {
                float v = sec->inverse(st);
                float px = rect.x + axes.dataToFraction({v, 0.0f}).x *
                           rect.width;
                if (px < rect.x || px > rect.x + rect.width) continue;
                auto label = sFmt.format(st, 0);
                if (label.empty()) continue;
                auto m = measureRichText(label, xTickScale);
                drawRichText(cmd, fullRect, label, px - m.width * 0.5f,
                             rect.y - outLen - kTickSpacing - m.height +
                                 m.ascent, xTickColor, xTickScale, 0.0f,
                             plot::HAlign::Left, &style.xAxis.tickFont);
            }
        }

        // --- X axis label --- centered below the tick labels (or above
        // when the label position is 'top'), using the measured
        // tick-label depth.
        const bool labelTop = xf.labelFar;
        if (!style.xAxis.label.empty()) {
            auto m = measureRichText(style.xAxis.label, xLabelScale);
            float cx = rect.x + rect.width / 2.0f - m.width / 2.0f;
            float edge = edgeFor(labelTop);
            float d = labelTop ? -1.0f : 1.0f;
            // mpl: the label clears the tick labels on its own side.
            float sideLabelH = (labelTop ? xf.labelsFar : xf.labelsNear)
                                   ? tickLabelH : 0.0f;
            float cy = edge + d * (outLen + kTickSpacing + sideLabelH +
                                   style.xAxis.labelPad * figDpi / 72.0f +
                                   axes.xLabelShiftPx) +
                       m.ascent - (labelTop ? m.height : 0.0f);
            drawRichText(cmd, fullRect,
                style.xAxis.label, cx, cy, style.xAxis.labelColor, xLabelScale,
                style.xAxis.labelFont.rotation, plot::HAlign::Center,
                &style.xAxis.labelFont);
        }
    }
}

void Renderer::drawYAxisText(render::Cmd& cmd, const plot::Axes& axes,
                             plot::Rect2D rect) {
    const auto& style = axes.style();
    const float figDpi =
        axes.figure() ? axes.figure()->dpi() : style.dpi;
    const auto& vp = axes.viewport();
    bool has3D = std::ranges::any_of(axes.drawOrder(),
        [](const plot::IPlot* pl) { return pl->is3D(); });
    const float yTickScale =
        style.yAxis.tickFont.size * figDpi / (72.0f * 16.0f);
    const float yLabelScale =
        style.yAxis.labelFont.size * figDpi / (72.0f * 16.0f);
    const auto yTickColor =
        style.yAxis.ticks.labelColor.value_or(style.yAxis.color);
    auto ext = backend_.extent();
    plot::Rect2D fullRect{0, 0, ext.width, ext.height};
    if (!has3D && style.yAxis.visible) {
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
        const auto& yf = axes.yFurniture();
        // mpl: y tick labels + axis label follow the repositioned spine.
        auto edgeFor = [&](bool right) {
            float e = right ? float(rect.x + rect.width) : float(rect.x);
            const auto& spec = axes.spines().side(right ? "right" : "left");
            if (spec.positionSet)
                e = axes.spineLine(right ? "right" : "left", rect).pos;
            return e;
        };
        float outLen = tc.majorSize * figDpi / 72.0f * (1.0f - tickInFrac(tc));
        const float kTickSpacing = tc.majorPad * figDpi / 72.0f;
        // mpl label_outer: hidden on axes that are not in the first
        // column.
        const bool labelsHidden = axes.yTickLabelsHidden();
        float tickLabelW = 0.0f;
        int i = 0;
        auto drawLabelsSide = [&](bool right) {
            float edge = edgeFor(right);
            float d = right ? 1.0f : -1.0f;
            float tickEnd = edge + d * outLen;
            for (float tick : yTicks) {
                float py = rect.y + rect.height -
                           axes.dataToFraction({0.0f, tick}).y * rect.height;
                if (py < rect.y || py > rect.y + rect.height) { ++i; continue; }
                auto label = tickLabel(tc, *fmt, tick, i++);
                if (label.empty() || tc.hiddenLabels.contains(i - 1))
                    continue;
                auto m = measureRichText(label, yTickScale);
                float rot = style.yAxis.tickFont.rotation;
                tickLabelW = std::max(tickLabelW,
                    m.width * std::abs(std::cos(rot)) +
                    m.height * std::abs(std::sin(rot)));
                // mpl YTick label1/label2: va='center', ha='right'
                // left of the axis / 'left' right of it, anchored at
                // the tick with the tick pad (rotation_mode='default').
                const float descent = m.height - m.ascent;
                float anchorX = right ? tickEnd + kTickSpacing
                                      : tickEnd - kTickSpacing;
                auto ha = style.yAxis.tickFont.halign;
                if (ha == plot::HAlign::Center)
                    ha = right ? plot::HAlign::Left : plot::HAlign::Right;
                auto org = alignRotatedText(
                    anchorX, py, m.width, m.ascent, descent, rot,
                    ha, plot::VAlign::Center);
                drawRichText(cmd, fullRect, label, org.x, org.y, yTickColor,
                             yTickScale, rot, plot::HAlign::Left,
                             &style.yAxis.tickFont);
            }
            if (logMinorLabels(tc, axes.yscale())) {
                auto minor = axisMinorTicks(tc, axes.yscale(), vp.y.min,
                                            vp.y.max, yTicks);
                plot::LogFormatterSciNotation defMinorFmt;
                plot::Formatter* mfmt = tc.minorFormatter
                                            ? tc.minorFormatter.get()
                                            : &defMinorFmt;
                mfmt->setViewInterval(vp.y.min, vp.y.max);
                mfmt->setLocs(minor);
                float mScale = yTickScale;
                float mEnd = edge + d * tc.minorSize * figDpi / 72.0f *
                                (1.0f - tickInFrac(tc));
                float mGap = tc.minorPad * figDpi / 72.0f;
                int mi = 0;
                for (float t : minor) {
                    float py = rect.y + rect.height -
                               axes.dataToFraction({0.0f, t}).y * rect.height;
                    if (py < rect.y || py > rect.y + rect.height) { ++mi; continue; }
                    auto label = fmtLabel(*mfmt, t, mi++);
                    if (label.empty() ||
                        tc.hiddenMinorLabels.contains(mi - 1))
                        continue;
                    auto m = measureRichText(label, mScale);
                    float x = right ? mEnd + mGap
                                    : mEnd - mGap - m.width;
                    float y = py + m.ascent - m.height * 0.5f;
                    drawRichText(cmd, fullRect, label, x, y, yTickColor,
                                 mScale, 0.0f, plot::HAlign::Left,
                                 &style.yAxis.tickFont);
                }
            }
        };
        if (!labelsHidden) {
            if (yf.labelsNear) drawLabelsSide(false);
            if (yf.labelsFar) drawLabelsSide(true);
        }
        // Offset text above the top of the y axis, on the label side
        // (mpl: offsetText x follows the tick side).
        const bool offRight = yf.labelsFar && !yf.labelsNear;
        auto off = fixMinus(fmt->offsetText());
        if (!labelsHidden && !off.empty()) {
            auto m = measureRichText(off, yTickScale * 0.8f);
            float x = offRight ? rect.x + rect.width - m.width : rect.x;
            float y = rect.y - kTickSpacing;
            drawRichText(cmd, fullRect, off, x, y, yTickColor, yTickScale * 0.8f,
                         0.0f, plot::HAlign::Left, &style.yAxis.tickFont);
        }

        // --- Y axis label --- Rotate +90° (counterclockwise, mpl
        // rotation='vertical') so the label reads bottom-to-top. The
        // rotation origin is the text baseline (x, y). After rotation:
        //   - text width becomes vertical extent (upward from origin)
        //   - ascent becomes leftward extent, descent becomes rightward
        // We want: vertical center at axes middle, positioned outside the
        // tick labels using their measured width.
        const bool labelRight = yf.labelFar;
        if (!style.yAxis.label.empty()) {
            auto m = measureRichText(style.yAxis.label, yLabelScale);
            // Y position: y - width/2 = axes vertical center
            float oy = rect.y + rect.height / 2.0f + m.width / 2.0f;
            float edge = edgeFor(labelRight);
            float d = labelRight ? 1.0f : -1.0f;
            // mpl: the label clears the tick labels on its own side.
            float sideLabelW = (labelRight ? yf.labelsFar : yf.labelsNear)
                                   ? tickLabelW : 0.0f;
            // Center of rotated text = x + m.height/2 - m.ascent, so
            // x = centerPos - m.height/2 + m.ascent.
            float centerPos = edge + d * (outLen + kTickSpacing +
                                          sideLabelW +
                                          style.yAxis.labelPad * figDpi / 72.0f +
                                          m.height * 0.5f);
            float ox = centerPos - m.height / 2.0f + m.ascent +
                       d * axes.yLabelShiftPx;
            constexpr float kRot90 = 1.5707963267948966f; // +π/2
            drawRichText(cmd, fullRect,
                style.yAxis.label, ox, oy, style.yAxis.labelColor, yLabelScale,
                kRot90 + style.yAxis.labelFont.rotation,
                plot::HAlign::Center, &style.yAxis.labelFont);
        }

        // --- Secondary y axis (matplotlib secondary_yaxis): right-side
        // tick labels in transformed units positioned via the inverse map.
        if (auto sec = axes.secondaryY()) {
            float slo = sec->forward(vp.y.min), shi = sec->forward(vp.y.max);
            auto sTicks = axisTicks(tc, plot::AxisScale{}, slo, shi,
                                    float(rect.height), style.yAxis.tickFont.size,
                                    figDpi, true);
            plot::ScalarFormatter sFmt;
            sFmt.setLocs(sTicks);
            float rEdge = float(rect.x + rect.width);
            for (float st : sTicks) {
                float v = sec->inverse(st);
                float py = rect.y + rect.height -
                           axes.dataToFraction({0.0f, v}).y * rect.height;
                if (py < rect.y || py > rect.y + rect.height) continue;
                auto label = sFmt.format(st, 0);
                if (label.empty()) continue;
                auto m = measureRichText(label, yTickScale);
                drawRichText(cmd, fullRect, label,
                             rEdge + outLen + kTickSpacing,
                             py + m.ascent - m.height * 0.5f,
                             yTickColor, yTickScale, 0.0f,
                             plot::HAlign::Left, &style.yAxis.tickFont);
            }
        }
    }
}

} // namespace volcano::render

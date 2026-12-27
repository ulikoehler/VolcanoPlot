// Split from VectorRenderer.cpp — see VectorRenderer.cpp for the pass order.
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

// ─── labels, tick labels, title ─────────────────────────────────────────────

void VectorRenderer::emitLabels(const plot::Axes& axes, Rect2D rect,
                                VectorCanvas& c) {
    const auto& style = axes.style();
    const float figDpi = axes.figure()
        ? axes.figure()->dpi() : axes.style().dpi;
    const auto& vp = axes.viewport();
    // mpl per-element sizes (pt) → canvas scale (scale 1.0 = 16px):
    // xtick/ytick.labelsize, axes.labelsize, axes.titlesize.
    const float ptToScale = figDpi / (72.0f * 16.0f);
    const float xTickScale = style.xAxis.tickFont.size * ptToScale;
    const float yTickScale = style.yAxis.tickFont.size * ptToScale;
    const float xLabelScale = style.xAxis.labelFont.size * ptToScale;
    const float yLabelScale = style.yAxis.labelFont.size * ptToScale;
    const float titleScale = style.title.font.size * ptToScale;
    const Color labelColor = style.textColor;
    // mpl tick_params labelcolor/colors override the default tick-label
    // color (and the offset text color) per axis.
    const Color xTickColor =
        style.xAxis.ticks.labelColor.value_or(labelColor);
    const Color yTickColor =
        style.yAxis.ticks.labelColor.value_or(labelColor);
    float x0 = float(rect.x), y0 = float(rect.y);
    float x1 = x0 + float(rect.width), y1 = y0 + float(rect.height);

    // mpl axison=False: only the title is drawn (it is not part of the
    // axis objects).
    const bool axisOff = !axes.axison();
    // mpl label_outer: inner rows/columns suppress tick labels.
    const bool hideXTickLabels = axes.xTickLabelsHidden();
    const bool hideYTickLabels = axes.yTickLabelsHidden();

    // Tick-label depth (mpl unions the rotated tick bboxes) — the axis
    // labels clear the full rotated extent. Mirrors Renderer::drawText.
    float xTickLabelH = 0.0f, yTickLabelW = 0.0f;
    if (!axisOff && style.xAxis.visible && !hideXTickLabels) {
        const auto& tc = style.xAxis.ticks;
        auto ticks = axisTicks(tc, axes.xscale(), vp.x.min, vp.x.max,
                               float(rect.width), style.xAxis.tickFont.size,
                               figDpi, false);
        plot::ScalarFormatter defaultFmt;
        plot::FormatStrFormatter strFmt("");
        plot::LogFormatterMathtext logFmt;
        auto* fmt = axisFormatter(tc, ticks, style, axes.xscale(),
                                  vp.x.min, vp.x.max, defaultFmt, strFmt,
                                  logFmt);
        int i = 0;
        for (float tick : ticks) {
            float px = x0 + axes.dataToFraction({tick, 0.0f}).x * rect.width;
            if (px < x0 || px > x1) { ++i; continue; }
            auto label = tickLabel(tc, *fmt, tick, i++);
            if (label.empty() || tc.hiddenLabels.contains(i - 1)) continue;
            auto m = measure(label, xTickScale);
            float rot = style.xAxis.tickFont.rotation;
            xTickLabelH = std::max(xTickLabelH,
                m.height * std::abs(std::cos(rot)) +
                m.width * std::abs(std::sin(rot)));
        }
    }
    if (!axisOff && style.yAxis.visible && !hideYTickLabels) {
        const auto& tc = style.yAxis.ticks;
        auto ticks = axisTicks(tc, axes.yscale(), vp.y.min, vp.y.max,
                               float(rect.height), style.yAxis.tickFont.size,
                               figDpi, true);
        plot::ScalarFormatter defaultFmt;
        plot::FormatStrFormatter strFmt("");
        plot::LogFormatterMathtext logFmt;
        auto* fmt = axisFormatter(tc, ticks, style, axes.yscale(),
                                  vp.y.min, vp.y.max, defaultFmt, strFmt,
                                  logFmt);
        int i = 0;
        for (float tick : ticks) {
            float py = y1 - axes.dataToFraction({0.0f, tick}).y * rect.height;
            if (py < y0 || py > y1) { ++i; continue; }
            auto label = tickLabel(tc, *fmt, tick, i++);
            if (label.empty() || tc.hiddenLabels.contains(i - 1)) continue;
            auto m = measure(label, yTickScale);
            float rot = style.yAxis.tickFont.rotation;
            yTickLabelW = std::max(yTickLabelW,
                m.width * std::abs(std::cos(rot)) +
                m.height * std::abs(std::sin(rot)));
        }
    }

    // mpl: axis labels ride on the repositioned spine (set_position)
    // and set_label_position picks the near/far edge.
    const auto& xf = axes.xFurniture();
    const auto& yf = axes.yFurniture();
    float xLabelEdge, yLabelEdge;
    {
        const char* xSide = xf.labelFar ? "top" : "bottom";
        const char* ySide = yf.labelFar ? "right" : "left";
        xLabelEdge = xf.labelFar ? y0 : y1;
        yLabelEdge = yf.labelFar ? x1 : x0;
        const auto& xs = axes.spines().side(xSide);
        const auto& ys = axes.spines().side(ySide);
        if (xs.positionSet) xLabelEdge = axes.spineLine(xSide, rect).pos;
        if (ys.positionSet) yLabelEdge = axes.spineLine(ySide, rect).pos;
    }

    if (!axisOff && style.xAxis.visible && !style.xAxis.label.empty()) {
        auto m = measure(style.xAxis.label, xLabelScale);
        float d = xf.labelFar ? -1.0f : 1.0f;
        const auto& tc = style.xAxis.ticks;
        float outLen = tc.majorSize * figDpi / 72.0f * (1.0f - tickInFrac(tc));
        float kTickSpacing = tc.majorPad * figDpi / 72.0f;
        float sideLabelH = (xf.labelFar ? xf.labelsFar : xf.labelsNear)
                               ? xTickLabelH : 0.0f;
        float cy = xLabelEdge + d * (outLen + kTickSpacing + sideLabelH +
                     style.xAxis.labelPad * figDpi / 72.0f +
                     axes.xLabelShiftPx) +
                   (xf.labelFar ? -m.height + m.ascent : m.ascent);
        richText(c, style.xAxis.label,
                 rect.x + rect.width / 2.0f - m.width / 2.0f, cy,
                 labelColor, xLabelScale, style.xAxis.labelFont.rotation,
                 plot::HAlign::Center);
    }
    if (!axisOff && style.yAxis.visible && !style.yAxis.label.empty()) {
        auto m = measure(style.yAxis.label, yLabelScale);
        float oy = y0 + (y1 - y0) / 2.0f + m.width / 2.0f;
        bool labelRight = yf.labelFar;
        float d = labelRight ? 1.0f : -1.0f;
        const auto& tc = style.yAxis.ticks;
        float outLen = tc.majorSize * figDpi / 72.0f * (1.0f - tickInFrac(tc));
        float kTickSpacing = tc.majorPad * figDpi / 72.0f;
        float sideLabelW = (labelRight ? yf.labelsFar : yf.labelsNear)
                               ? yTickLabelW : 0.0f;
        float centerPos = yLabelEdge + d * (outLen + kTickSpacing +
                          sideLabelW +
                          style.yAxis.labelPad * figDpi / 72.0f +
                          m.height * 0.5f);
        float ox = centerPos - m.height / 2.0f + m.ascent +
                   d * axes.yLabelShiftPx;
        constexpr float kRot90 = 1.5707963267948966f;
        richText(c, style.yAxis.label, ox, oy, labelColor, yLabelScale,
                 kRot90 + style.yAxis.labelFont.rotation,
                 plot::HAlign::Center);
    }
    if (!style.title.text.empty()) {
        auto m = measure(style.title.text, titleScale);
        float tx = rect.x + rect.width / 2.0f - m.width / 2.0f;
        // mpl title.set_y: anchor at title.y axes fraction above bottom.
        float ty = y0 - (style.title.y - 1.0f) * float(rect.height)
                 - style.title.pad * figDpi / 72.0f - m.height + m.ascent;
        richText(c, style.title.text, tx, ty,
                 style.title.color, titleScale, style.title.font.rotation,
                 plot::HAlign::Center);
        // Faux bold: second pass offset ~0.6px (mirrors raster).
        if (style.title.weight == "bold" ||
            style.title.font.weight == "bold")
            richText(c, style.title.text, tx + 0.6f, ty,
                     style.title.color, titleScale, style.title.font.rotation,
                     plot::HAlign::Center);
    }

    // X tick labels — mpl draws them per enabled side (labelsNear /
    // labelsFar); each side's labels ride on that side's spine.
    if (!axisOff && !hideXTickLabels && style.xAxis.visible) {
        const auto& tc = style.xAxis.ticks;
        auto xTicks = axisTicks(tc, axes.xscale(), vp.x.min, vp.x.max,
                                float(rect.width), style.xAxis.tickFont.size,
                                figDpi, false);
        plot::ScalarFormatter defaultFmt;
        plot::FormatStrFormatter strFmt("");
        plot::LogFormatterMathtext logFmt;
        auto* fmt = axisFormatter(tc, xTicks, style, axes.xscale(),
                                  vp.x.min, vp.x.max,
                                  defaultFmt, strFmt, logFmt);
        float outLen = tc.majorSize * figDpi / 72.0f * (1.0f - tickInFrac(tc));
        const float kTickSpacing = tc.majorPad * figDpi / 72.0f;
        auto emitSide = [&](bool top) {
            float edge = top ? y0 : y1;
            {
                const auto& spec =
                    axes.spines().side(top ? "top" : "bottom");
                if (spec.positionSet)
                    edge = axes.spineLine(top ? "top" : "bottom",
                                          rect).pos;
            }
            float d = top ? -1.0f : 1.0f;
            float tickEnd = edge + d * outLen;
            int i = 0;
            for (float tick : xTicks) {
                float px = x0 + axes.dataToFraction({tick, 0.0f}).x *
                                rect.width;
                if (px < x0 || px > x1) { ++i; continue; }
                auto label = tickLabel(tc, *fmt, tick, i++);
                if (label.empty() || tc.hiddenLabels.contains(i - 1))
                    continue;
                auto m = measure(label, xTickScale);
                float rot = style.xAxis.tickFont.rotation;
                const float descent = m.height - m.ascent;
                float anchorY = top ? tickEnd - kTickSpacing
                                    : tickEnd + kTickSpacing;
                auto org = alignRotatedText(
                    px, anchorY, m.width, m.ascent, descent, rot,
                    style.xAxis.tickFont.halign,
                    top ? plot::VAlign::Bottom : plot::VAlign::Top);
                richText(c, label, org.x, org.y, xTickColor, xTickScale, rot,
                         plot::HAlign::Left);
            }
            auto off = fixMinus(fmt->offsetText());
            if (!off.empty()) {
                auto m = measure(off, xTickScale * 0.8f);
                float x = x1 - m.width * 0.5f;
                float y = top ? y0 - outLen - kTickSpacing - m.height +
                                    m.ascent
                              : tickEnd + kTickSpacing + m.height +
                                    m.ascent * 0.2f;
                richText(c, off, x, y, xTickColor, xTickScale * 0.8f);
            }
            if (logMinorLabels(tc, axes.xscale())) {
                auto minor = axisMinorTicks(tc, axes.xscale(),
                                            vp.x.min, vp.x.max, xTicks);
                plot::LogFormatterSciNotation defMinorFmt;
                plot::Formatter* mfmt = tc.minorFormatter
                                            ? tc.minorFormatter.get()
                                            : &defMinorFmt;
                mfmt->setViewInterval(vp.x.min, vp.x.max);
                mfmt->setLocs(minor);
                float mEnd = edge + d * tc.minorSize * figDpi / 72.0f *
                                (1.0f - tickInFrac(tc));
                float mGap = tc.minorPad * figDpi / 72.0f;
                int mi = 0;
                for (float t : minor) {
                    float px = x0 + axes.dataToFraction({t, 0.0f}).x *
                                    rect.width;
                    if (px < x0 || px > x1) { ++mi; continue; }
                    auto label = fmtLabel(*mfmt, t, mi++);
                    if (label.empty() ||
                        tc.hiddenMinorLabels.contains(mi - 1))
                        continue;
                    auto m = measure(label, xTickScale);
                    richText(c, label, px - m.width * 0.5f,
                             mEnd + mGap + m.ascent, xTickColor, xTickScale);
                }
            }
        };
        if (xf.labelsNear) emitSide(false);
        if (xf.labelsFar) emitSide(true);
    }

    // Y tick labels.
    if (!axisOff && !hideYTickLabels && style.yAxis.visible) {
        const auto& tc = style.yAxis.ticks;
        auto yTicks = axisTicks(tc, axes.yscale(), vp.y.min, vp.y.max,
                                float(rect.height), style.yAxis.tickFont.size,
                                figDpi, true);
        plot::ScalarFormatter defaultFmt;
        plot::FormatStrFormatter strFmt("");
        plot::LogFormatterMathtext logFmt;
        auto* fmt = axisFormatter(tc, yTicks, style, axes.yscale(),
                                  vp.y.min, vp.y.max,
                                  defaultFmt, strFmt, logFmt);
        float outLen = tc.majorSize * figDpi / 72.0f * (1.0f - tickInFrac(tc));
        const float kTickSpacing = tc.majorPad * figDpi / 72.0f;
        // mpl: tick labels per enabled side; each rides on its spine.
        auto emitSide = [&](bool right) {
            float edge = right ? x1 : x0;
            {
                const auto& spec =
                    axes.spines().side(right ? "right" : "left");
                if (spec.positionSet)
                    edge = axes.spineLine(right ? "right" : "left",
                                          rect).pos;
            }
            float d = right ? 1.0f : -1.0f;
            float tickEnd = edge + d * outLen;
            int i = 0;
            for (float tick : yTicks) {
                float py = y1 - axes.dataToFraction({0.0f, tick}).y *
                                rect.height;
                if (py < y0 || py > y1) { ++i; continue; }
                auto label = tickLabel(tc, *fmt, tick, i++);
                if (label.empty() || tc.hiddenLabels.contains(i - 1))
                    continue;
                auto m = measure(label, yTickScale);
                float rot = style.yAxis.tickFont.rotation;
                const float descent = m.height - m.ascent;
                float anchorX = right ? tickEnd + kTickSpacing
                                      : tickEnd - kTickSpacing;
                auto ha = style.yAxis.tickFont.halign;
                if (ha == plot::HAlign::Center)
                    ha = right ? plot::HAlign::Left : plot::HAlign::Right;
                auto org = alignRotatedText(
                    anchorX, py, m.width, m.ascent, descent, rot,
                    ha, plot::VAlign::Center);
                richText(c, label, org.x, org.y, yTickColor, yTickScale, rot,
                         plot::HAlign::Left);
            }
            auto off = fixMinus(fmt->offsetText());
            if (!off.empty()) {
                auto m = measure(off, yTickScale * 0.8f);
                float x = right ? x1 - m.width : x0;
                richText(c, off, x, y0 - kTickSpacing, yTickColor,
                         yTickScale * 0.8f);
            }
            if (logMinorLabels(tc, axes.yscale())) {
                auto minor = axisMinorTicks(tc, axes.yscale(),
                                            vp.y.min, vp.y.max, yTicks);
                plot::LogFormatterSciNotation defMinorFmt;
                plot::Formatter* mfmt = tc.minorFormatter
                                            ? tc.minorFormatter.get()
                                            : &defMinorFmt;
                mfmt->setViewInterval(vp.y.min, vp.y.max);
                mfmt->setLocs(minor);
                float mEnd = edge + d * tc.minorSize * figDpi / 72.0f *
                                (1.0f - tickInFrac(tc));
                float mGap = tc.minorPad * figDpi / 72.0f;
                int mi = 0;
                for (float t : minor) {
                    float py = y1 - axes.dataToFraction({0.0f, t}).y *
                                    rect.height;
                    if (py < y0 || py > y1) { ++mi; continue; }
                    auto label = fmtLabel(*mfmt, t, mi++);
                    if (label.empty() ||
                        tc.hiddenMinorLabels.contains(mi - 1))
                        continue;
                    auto m = measure(label, yTickScale);
                    richText(c, label,
                             right ? mEnd + mGap : mEnd - mGap - m.width,
                             py + m.ascent - m.height * 0.5f, yTickColor,
                             yTickScale);
                }
            }
        };
        if (yf.labelsNear) emitSide(false);
        if (yf.labelsFar) emitSide(true);

        // --- Secondary y axis (mpl secondary_yaxis): right-side tick
        // labels in transformed units via the inverse map.
        if (auto sec = axes.secondaryY()) {
            float slo = sec->forward(vp.y.min), shi = sec->forward(vp.y.max);
            auto sTicks = axisTicks(tc, plot::AxisScale{}, slo, shi,
                                    float(rect.height), style.yAxis.tickFont.size,
                                    figDpi, true);
            plot::ScalarFormatter sFmt;
            sFmt.setLocs(sTicks);
            float rEdge = x1;
            for (float st : sTicks) {
                float vv = sec->inverse(st);
                float py = y1 -
                           axes.dataToFraction({0.0f, vv}).y * rect.height;
                if (py < y0 || py > y1) continue;
                auto label = sFmt.format(st, 0);
                if (label.empty()) continue;
                auto m = measure(label, yTickScale);
                richText(c, label, rEdge + outLen + kTickSpacing,
                         py + m.ascent - m.height * 0.5f, yTickColor, yTickScale);
            }
        }
    }

    // --- Secondary x axis (mpl secondary_xaxis): top-side tick labels.
    if (auto sec = axes.secondaryX(); sec && !axisOff) {
        const auto& tc = style.xAxis.ticks;
        float slo = sec->forward(vp.x.min), shi = sec->forward(vp.x.max);
        auto sTicks = axisTicks(tc, plot::AxisScale{}, slo, shi,
                                float(rect.width), style.xAxis.tickFont.size,
                                figDpi, false);
        plot::ScalarFormatter sFmt;
        sFmt.setLocs(sTicks);
        float outLen = tc.majorSize * figDpi / 72.0f * (1.0f - tickInFrac(tc));
        const float kTickSpacing = tc.majorPad * figDpi / 72.0f;
        for (float st : sTicks) {
            float vv = sec->inverse(st);
            float px = x0 +
                       axes.dataToFraction({vv, 0.0f}).x * rect.width;
            if (px < x0 || px > x1) continue;
            auto label = sFmt.format(st, 0);
            if (label.empty()) continue;
            auto m = measure(label, xTickScale);
            richText(c, label, px - m.width * 0.5f,
                     y0 - outLen - kTickSpacing - m.height + m.ascent,
                     yTickColor, xTickScale);
        }
    }
}

} // namespace volcano::render

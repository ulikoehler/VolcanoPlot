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

// ─── grid ───────────────────────────────────────────────────────────────────

void VectorRenderer::emitGrid(const plot::Axes& axes, Rect2D rect,
                              VectorCanvas& c) {
    const auto& style = axes.style();
    const float figDpi = axes.figure()
        ? axes.figure()->dpi() : axes.style().dpi;
    const auto& vp = axes.viewport();
    float x0 = float(rect.x), y0 = float(rect.y);
    float x1 = x0 + float(rect.width), y1 = y0 + float(rect.height);

    auto emitAxisGrid = [&](const plot::AxisStyle& as,
                            const plot::AxisScale& scale,
                            float lo, float hi, bool vert) {
        if (!as.grid) return;
        const auto& tc = as.ticks;
        float axisLen = vert ? float(rect.width) : float(rect.height);
        auto majors = axisTicks(tc, scale, lo, hi, axisLen,
                                as.tickFont.size, figDpi, !vert);
        bool wantMajor = as.gridWhich != "minor";
        bool wantMinor = as.gridWhich != "major";
        auto emitSet = [&](std::span<const float> ticks, Color col,
                           float w, std::string_view ls) {
            Pen p = penOf(col, w, gridDashes(ls));
            for (float t : ticks) {
                auto f = vert ? axes.dataToFraction({t, 0.0f})
                              : axes.dataToFraction({0.0f, t});
                if (f.x < 0 || f.x > 1 || f.y < 0 || f.y > 1) continue;
                if (vert) {
                    float px = x0 + f.x * float(rect.width);
                    line(c, {px, y0}, {px, y1}, p);
                } else {
                    float py = y1 - f.y * float(rect.height);
                    line(c, {x0, py}, {x1, py}, p);
                }
            }
        };
        if (wantMajor)
            emitSet(majors, as.gridColor, as.gridLineWidth, as.gridLineStyle);
        if (wantMinor) {
            auto minors = axisMinorTicks(tc, scale, lo, hi, majors);
            emitSet(minors, as.minorGridColor, as.minorGridLineWidth,
                    as.minorGridLineStyle);
        }
    };
    emitAxisGrid(style.xAxis, axes.xscale(), vp.x.min, vp.x.max, true);
    emitAxisGrid(style.yAxis, axes.yscale(), vp.y.min, vp.y.max, false);
}

// ─── spines + tick marks ────────────────────────────────────────────────────

void VectorRenderer::emitSpinesTicks(const plot::Axes& axes, Rect2D rect,
                                     VectorCanvas& c) {
    const auto& style = axes.style();
    const float figDpi = axes.figure()
        ? axes.figure()->dpi() : axes.style().dpi;
    if (!axes.axison()) return;
    if (!style.xAxis.visible && !style.yAxis.visible) return;

    float x0 = float(rect.x), y0 = float(rect.y);
    float x1 = x0 + float(rect.width), y1 = y0 + float(rect.height);
    // mpl axes.linewidth is in points — convert to px at the figure dpi.
    Pen sp = penOf(style.xAxis.color,
                   std::max(style.xAxis.lineWidth * figDpi / 72.0f, 1.0f));
    // mpl frame_on=False removes the spine frame; tick marks remain.
    const auto& spv = axes.spines();
    if (axes.frameOn()) {
        // mpl Spine.set_position / set_bounds / set_color / set_linewidth.
        auto emitSpine = [&](std::string_view side, bool horiz,
                             float defPos) {
            const auto& s = spv.side(side);
            if (!s.visible) return;
            auto g = axes.spineLine(side, rect);
            Pen pen = sp;
            if (s.color) pen.color = *s.color;
            if (s.lineWidth)
                pen.width = std::max(*s.lineWidth * figDpi / 72.0f, 1.0f);
            // mpl set_linestyle/set_dashes on a spine.
            if (!s.dashes.empty()) pen.dashes = s.dashes;
            else if (s.lineStyle && *s.lineStyle != plot::LineStyle::Solid)
                pen.dashes = plot::dashPattern(*s.lineStyle, pen.width);
            float p = s.positionSet ? g.pos : defPos;
            float from = s.positionSet || s.bounds ? g.from
                       : (horiz ? x0 : y0);
            float to = s.positionSet || s.bounds ? g.to
                     : (horiz ? x1 : y1);
            if (horiz) line(c, {from, p}, {to, p}, pen);
            else       line(c, {p, from}, {p, to}, pen);
        };
        emitSpine("bottom", true,  y1);
        emitSpine("top",    true,  y0);
        emitSpine("left",   false, x0);
        emitSpine("right",  false, x1);
    }

    const auto& vp = axes.viewport();
    auto tickMarks = [&](const plot::AxisStyle& as,
                         const plot::AxisScale& scale,
                         float lo, float hi, bool yAxis, bool farSide) {
        const auto& tc = as.ticks;
        float inF = tickInFrac(tc);
        auto emitSet = [&](std::span<const float> ticks, float sizePt,
                           float widthPt) {
            Pen p = penOf(as.tickColor.value_or(as.color),
                          std::max(widthPt * figDpi / 72.0f, 1.0f));
            float len = sizePt * figDpi / 72.0f;
            // mpl Spine.set_position: tick marks ride on the spine.
            float edgeOverride = std::numeric_limits<float>::quiet_NaN();
            const auto& spec =
                spv.side(yAxis ? (farSide ? "right" : "left")
                               : (farSide ? "top" : "bottom"));
            if (spec.positionSet)
                edgeOverride = axes.spineLine(
                    yAxis ? (farSide ? "right" : "left")
                          : (farSide ? "top" : "bottom"), rect).pos;
            for (float t : ticks) {
                auto f = yAxis ? axes.dataToFraction({0.0f, t})
                               : axes.dataToFraction({t, 0.0f});
                if (yAxis) {
                    float py = y1 - f.y * float(rect.height);
                    if (py < y0 || py > y1) continue;
                    float edge = std::isfinite(edgeOverride) ? edgeOverride
                                 : (farSide ? x1 : x0);
                    float dir = farSide ? 1.0f : -1.0f;
                    // `inF` of the length goes inside, rest outside.
                    line(c, {edge + dir * len * (1.0f - inF), py},
                         {edge - dir * len * inF, py}, p);
                } else {
                    float px = x0 + f.x * float(rect.width);
                    if (px < x0 || px > x1) continue;
                    float edge = std::isfinite(edgeOverride) ? edgeOverride
                                 : (farSide ? y0 : y1);
                    float dir = farSide ? -1.0f : 1.0f;
                    line(c, {px, edge + dir * len * (1.0f - inF)},
                         {px, edge - dir * len * inF}, p);
                }
            }
        };
        float axisLen = yAxis ? float(rect.height) : float(rect.width);
        auto majors = axisTicks(tc, scale, lo, hi, axisLen,
                                as.tickFont.size, figDpi, yAxis);
        emitSet(majors, tc.majorSize, tc.majorWidth);
        auto minors = axisMinorTicks(tc, scale, lo, hi, majors);
        emitSet(minors, tc.minorSize, tc.minorWidth);
    };
    // mpl label_outer(remove_inner_ticks=True): drop inner tick marks.
    const auto& xf = axes.xFurniture();
    const auto& yf = axes.yFurniture();
    if (style.xAxis.visible &&
        !(axes.innerTicksRemoved() && axes.xTickLabelsHidden())) {
        if (xf.marksFar)
            tickMarks(style.xAxis, axes.xscale(), vp.x.min, vp.x.max,
                      false, true);
        if (xf.marksNear)
            tickMarks(style.xAxis, axes.xscale(), vp.x.min, vp.x.max,
                      false, false);
    }
    if (style.yAxis.visible &&
        !(axes.innerTicksRemoved() && axes.yTickLabelsHidden())) {
        if (yf.marksFar)
            tickMarks(style.yAxis, axes.yscale(), vp.y.min, vp.y.max,
                      true, true);
        if (yf.marksNear)
            tickMarks(style.yAxis, axes.yscale(), vp.y.min, vp.y.max,
                      true, false);
    }
}

} // namespace volcano::render

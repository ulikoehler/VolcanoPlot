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

void Renderer::drawSpines(render::Cmd& cmd, const plot::Axes& axes,
                           plot::Rect2D rect) {
    if (!graphicsReady_) return;
    const auto& style = axes.style();
    const float figDpi = axes.figure()
        ? axes.figure()->dpi() : axes.style().dpi;
    // mpl axison=False: the whole axis furniture is dropped.
    if (!axes.axison()) return;
    if (!style.xAxis.visible && !style.yAxis.visible) return;

    auto ext = backend_.extent();
    plot::Rect2D fullRect{0, 0, ext.width, ext.height};

    // Draw the border as pixel-aligned filled quads (matplotlib draws ~1px
    // spines). Filled quads aligned to integer pixel coordinates get 100%
    // coverage → pure black even under MSAA, unlike a stroked line centered
    // on the boundary which spreads across two pixels.
    // mpl frame_on=False: the spine frame is removed while tick marks
    // and labels keep drawing.
    auto spineColor = style.xAxis.color;
    // mpl axes.linewidth is in points — convert to px at the figure dpi.
    float t = std::max(style.xAxis.lineWidth * figDpi / 72.0f, 1.0f);
    float x0 = float(rect.x), y0 = float(rect.y);
    float x1 = x0 + float(rect.width), y1 = y0 + float(rect.height);
    const auto& sp = axes.spines();
    auto quad = [&](float qx0, float qy0, float qx1, float qy1,
                    plot::Color c) {
        gpu().spine().drawFilledRect(cmd, fullRect, ext,
            plot::Rect2D{int32_t(std::lround(qx0)),
                         int32_t(std::lround(qy0)),
                         uint32_t(std::lround(qx1 - qx0)),
                         uint32_t(std::lround(qy1 - qy0))}, c);
    };
    if (axes.frameOn()) {
        // mpl Spine.set_position: a repositioned spine draws as a quad
        // centered on its resolved pixel position; a default spine keeps
        // its pixel-aligned inside-edge quad.
        // `edge` is the outer canvas coordinate of the spine's axes-edge
        // (y1 for bottom, y0 for top, x0 for left, x1 for right); `dir`
        // is +1 when the spine extends inward in +pixel direction
        // (top, left) and -1 otherwise (bottom, right).
        auto drawSpine = [&](std::string_view side, bool horiz,
                             float edge, float dir) {
            const auto& s = sp.side(side);
            if (!s.visible) return;
            plot::Color c = s.color.value_or(spineColor);
            float sw = std::max(
                s.lineWidth.value_or(style.xAxis.lineWidth) *
                    figDpi / 72.0f,
                1.0f);
            // mpl arc spines (set_patch_arc): stroke an arc through
            // `scale(radius*0.5).translate(center) + transAxes`.
            if (s.arc) {
                const auto& a = *s.arc;
                std::vector<float> dashes = s.dashes;
                if (dashes.empty() && s.lineStyle &&
                    *s.lineStyle != plot::LineStyle::Solid)
                    dashes = plot::dashPattern(*s.lineStyle, sw);
                float span = a.theta2 - a.theta1;
                int n = std::clamp(
                    int(std::ceil(std::abs(span) / 2.0f)), 8, 720);
                std::vector<plot::Point2D> pts;
                pts.reserve(size_t(n) + 1);
                for (int i = 0; i <= n; ++i) {
                    float th = (a.theta1 +
                                span * float(i) / float(n)) * 0.017453292519943295f;
                    float fx = a.cx + a.radius * 0.5f * std::cos(th);
                    float fy = a.cy + a.radius * 0.5f * std::sin(th);
                    pts.push_back({x0 + fx * float(rect.width),
                                   y1 - fy * float(rect.height)});
                }
                plot::StrokeParams sp2;
                sp2.width = sw;
                sp2.dashes = std::move(dashes);
                auto mesh = plot::strokePolyline(pts, sp2);
                gpu().spine().drawTriangles(cmd, fullRect, ext,
                                             mesh.verts, c);
                return;
            }
            auto g = axes.spineLine(side, rect);
            float p = s.positionSet ? g.pos : edge;
            float from = s.positionSet || s.bounds ? g.from
                       : (horiz ? x0 : y0);
            float to = s.positionSet || s.bounds ? g.to
                     : (horiz ? x1 : y1);
            // mpl set_linestyle/set_dashes: a dashed spine is stroked
            // rather than drawn as a solid quad.
            std::vector<float> dashes = s.dashes;
            if (dashes.empty() && s.lineStyle &&
                *s.lineStyle != plot::LineStyle::Solid)
                dashes = plot::dashPattern(*s.lineStyle, sw);
            if (!dashes.empty()) {
                plot::StrokeParams sp2;
                sp2.width = sw;
                sp2.dashes = std::move(dashes);
                plot::Point2D pts[2] = {horiz ? plot::Point2D{from, p}
                                              : plot::Point2D{p, from},
                                        horiz ? plot::Point2D{to, p}
                                              : plot::Point2D{p, to}};
                auto mesh = plot::strokePolyline(pts, sp2);
                gpu().spine().drawTriangles(cmd, fullRect, ext,
                                             mesh.verts, c);
            } else if (s.positionSet) {
                if (horiz) quad(from, p - sw * 0.5f, to, p + sw * 0.5f, c);
                else       quad(p - sw * 0.5f, from, p + sw * 0.5f, to, c);
            } else if (horiz) {
                quad(from, std::min(edge, edge + dir * sw),
                     to, std::max(edge, edge + dir * sw), c);
            } else {
                quad(std::min(edge, edge + dir * sw), from,
                     std::max(edge, edge + dir * sw), to, c);
            }
        };
        drawSpine("bottom", true,  y1, -1.0f);
        drawSpine("top",    true,  y0, +1.0f);
        drawSpine("left",   false, x0, +1.0f);
        drawSpine("right",  false, x1, -1.0f);
    }

    // Draw tick marks. Use >=2.0px width for the same MSAA reason.
    // Tick positions are converted to axes fractions so scale-aware
    // placement matches the labels.
    const auto& vp = axes.viewport();
    auto toFrac = [&](const std::vector<float>& ticks, bool yAxis) {
        std::vector<float> fr;
        fr.reserve(ticks.size());
        for (float t : ticks)
            fr.push_back(yAxis ? axes.dataToFraction({0.0f, t}).y
                               : axes.dataToFraction({t, 0.0f}).x);
        return fr;
    };
    auto drawAxisTicks = [&](const plot::AxisStyle& as,
                             const plot::AxisScale& scale,
                             float lo, float hi, bool yAxis, bool farSide) {
        const auto& tc = as.ticks;
        float inF = tickInFrac(tc);
        float axisLen = yAxis ? float(rect.height) : float(rect.width);
        auto majors = axisTicks(tc, scale, lo, hi, axisLen,
                                as.tickFont.size, figDpi, yAxis);
        auto majorFrac = toFrac(majors, yAxis);
        // mpl Spine.set_position: tick marks ride on the repositioned
        // spine — build a rect whose tick-side edge sits at the spine's
        // pixel position.
        plot::Rect2D tickRect = rect;
        const auto& spec =
            sp.side(yAxis ? (farSide ? "right" : "left")
                          : (farSide ? "top" : "bottom"));
        if (spec.positionSet) {
            float pos = axes.spineLine(yAxis ? (farSide ? "right" : "left")
                                             : (farSide ? "top" : "bottom"),
                                       rect).pos;
            if (yAxis) { tickRect.x = int32_t(pos); tickRect.width = 0; }
            else       { tickRect.y = int32_t(pos); tickRect.height = 0; }
        }
        const auto tickCol = as.tickColor.value_or(as.color);
        gpu().spine().drawTicks(cmd, fullRect, ext, tickRect, majorFrac,
                                 tickCol, tc.majorSize * figDpi / 72.0f,
                                 yAxis, 0.0f, 1.0f, inF, farSide,
                                 std::max(tc.majorWidth * figDpi / 72.0f, 1.5f));
        auto minors = axisMinorTicks(tc, scale, lo, hi, majors);
        if (!minors.empty()) {
            auto minorFrac = toFrac(minors, yAxis);
            gpu().spine().drawTicks(cmd, fullRect, ext, tickRect, minorFrac,
                                     tickCol, tc.minorSize * figDpi / 72.0f,
                                     yAxis, 0.0f, 1.0f, inF, farSide,
                                     std::max(tc.minorWidth * figDpi / 72.0f, 1.0f));
        }
    };
    // mpl label_outer(remove_inner_ticks=True): inner axes drop their
    // tick marks too (by default only the labels are hidden).
    const bool xMarksHidden = axes.innerTicksRemoved() &&
                              axes.xTickLabelsHidden();
    const bool yMarksHidden = axes.innerTicksRemoved() &&
                              axes.yTickLabelsHidden();
    if (style.xAxis.visible && !xMarksHidden) {
        // mpl set_ticks_position/tick_params: marks on the enabled
        // sides — 'both' draws near+far, 'none' draws neither.
        const auto& xf = axes.xFurniture();
        if (xf.marksFar)
            drawAxisTicks(style.xAxis, axes.xscale(), vp.x.min, vp.x.max,
                          false, true);
        if (xf.marksNear)
            drawAxisTicks(style.xAxis, axes.xscale(), vp.x.min, vp.x.max,
                          false, false);
    }
    if (style.yAxis.visible && !yMarksHidden) {
        const auto& yf = axes.yFurniture();
        if (yf.marksFar)
            drawAxisTicks(style.yAxis, axes.yscale(), vp.y.min, vp.y.max,
                          true, true);
        if (yf.marksNear)
            drawAxisTicks(style.yAxis, axes.yscale(), vp.y.min, vp.y.max,
                          true, false);
    }
}

/// Draw tick-aligned grid lines for one axes. xAxis.grid draws vertical
/// lines at x tick positions, yAxis.grid draws horizontal lines at y
/// ticks. gridWhich selects "major"/"minor"/"both"; minor lines use the
/// minorGrid* styling. Grid line style "-"/"--"/":"/"-." maps to the
/// usual dash patterns. Lines are clipped to the axes rect.
void Renderer::drawGrid(render::Cmd& cmd, const plot::Axes& axes,
                        plot::Rect2D rect) {
    if (!graphicsReady_) return;
    // mpl axison=False removes the axis objects including their grid.
    if (!axes.axison()) return;
    const auto& style = axes.style();
    const float figDpi = axes.figure()
        ? axes.figure()->dpi() : axes.style().dpi;
    const auto& vp = axes.viewport();
    plot::Rect2D clip{rect.x, rect.y, rect.width, rect.height};

    const float x0 = float(rect.x), y0 = float(rect.y);
    const float x1 = x0 + float(rect.width), y1 = y0 + float(rect.height);

    auto drawSet = [&](bool yAxis, std::span<const float> fracs,
                       plot::Color color, float widthPt,
                       const std::string& lineStyle) {
        if (fracs.empty()) return;
        const float w = std::max(widthPt * figDpi / 72.0f, 1.0f);
        plot::StrokeParams sp;
        sp.width = w;
        if (auto ls = plot::lineStyleFromString(lineStyle);
            ls && *ls != plot::LineStyle::Solid)
            sp.dashes = plot::dashPattern(*ls, w);
        // Stroke every grid line into one mesh: a single drawTriangles
        // call keeps scratch-buffer pressure low even with fine dashes.
        std::vector<plot::Point2D> tris;
        for (float f : fracs) {
            if (f < 0.0f || f > 1.0f) continue;
            plot::Point2D pts[2];
            if (yAxis) {
                float py = y0 + (1.0f - f) * float(rect.height);
                pts[0] = {x0, py};
                pts[1] = {x1, py};
            } else {
                float px = x0 + f * float(rect.width);
                pts[0] = {px, y0};
                pts[1] = {px, y1};
            }
            auto mesh = plot::strokePolyline(pts, sp);
            tris.insert(tris.end(), mesh.verts.begin(), mesh.verts.end());
        }
        if (!tris.empty())
            gpu().spine().drawTriangles(cmd, clip, backend_.extent(),
                                         tris, color);
    };

    auto drawAxis = [&](const plot::AxisStyle& as,
                        const plot::AxisScale& scale,
                        float lo, float hi, bool yAxis) {
        if (!as.grid) return;
        const auto& tc = as.ticks;
        float axisLen = yAxis ? float(rect.height) : float(rect.width);
        auto majors = axisTicks(tc, scale, lo, hi, axisLen,
                                as.tickFont.size, figDpi, yAxis);
        auto toFrac = [&](std::span<const float> ticks) {
            std::vector<float> fr;
            fr.reserve(ticks.size());
            for (float t : ticks)
                fr.push_back(yAxis ? axes.dataToFraction({0.0f, t}).y
                                   : axes.dataToFraction({t, 0.0f}).x);
            return fr;
        };
        if (as.gridWhich != "minor")
            drawSet(yAxis, toFrac(majors), as.gridColor, as.gridLineWidth,
                    as.gridLineStyle);
        if (as.gridWhich == "minor" || as.gridWhich == "both") {
            auto minors = axisMinorTicks(tc, scale, lo, hi, majors);
            drawSet(yAxis, toFrac(minors), as.minorGridColor,
                    as.minorGridLineWidth, as.minorGridLineStyle);
        }
    };

    drawAxis(style.xAxis, axes.xscale(), vp.x.min, vp.x.max, false);
    drawAxis(style.yAxis, axes.yscale(), vp.y.min, vp.y.max, true);
}

} // namespace volcano::render

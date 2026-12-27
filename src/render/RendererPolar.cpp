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

// ── Polar axes furniture ────────────────────────────────────────────────────
// matplotlib projection="polar": the axes frame is a circle at rmax, the
// grid is radial spokes at theta ticks plus concentric circles at r ticks,
// theta tick labels sit just outside the frame (0°…315°, mpl's default
// ThetaLocator base π/4), and r labels run along the 22.5° radial
// (mpl rlabel_position default).

namespace {
/// Map polar data (theta, r) to canvas pixels through the axes' own
/// transform (projection + viewport + rect).
inline plot::Point2D polarToPx(const plot::Axes& axes, plot::Rect2D rect,
                               float theta, float r) {
    auto f = axes.dataToFraction({theta, r});
    return {float(rect.x) + f.x * float(rect.width),
            float(rect.y) + (1.0f - f.y) * float(rect.height)};
}
/// Polyline approximation of the r-circle (128 segments).
std::vector<plot::Point2D> polarCircle(const plot::Axes& axes,
                                       plot::Rect2D rect, float r,
                                       int n = 128) {
    std::vector<plot::Point2D> pts;
    pts.reserve(n + 1);
    constexpr float kTwoPi = 6.2831853071795865f;
    for (int i = 0; i <= n; ++i)
        pts.push_back(polarToPx(axes, rect, kTwoPi * float(i) / float(n), r));
    return pts;
}
} // namespace

void Renderer::drawPolarGrid(render::Cmd& cmd, const plot::Axes& axes,
                             plot::Rect2D rect) {
    const auto& style = axes.style();
    const float figDpi = axes.figure()
        ? axes.figure()->dpi() : axes.style().dpi;
    const auto& vp = axes.viewport();
    float rmax = std::max(std::fabs(vp.y.min), std::fabs(vp.y.max));
    if (rmax <= 0.0f) rmax = 1.0f;
    plot::Rect2D clip{rect.x, rect.y, rect.width, rect.height};
    auto ext = backend_.extent();
    constexpr float kPi = 3.14159265358979323846f;

    // Radial spokes at theta ticks (x-axis grid): mpl ThetaLocator → π/4,
    // or explicit set_thetagrids positions (degrees).
    if (style.xAxis.grid) {
        std::vector<float> thetas;
        if (!axes.thetagrids().empty())
            for (float d : axes.thetagrids())
                thetas.push_back(d * kPi / 180.0f);
        else
            for (int k = 0; k < 8; ++k) thetas.push_back(float(k) * kPi / 4.0f);
        auto c = polarToPx(axes, rect, 0.0f, 0.0f);
        for (float th : thetas) {
            plot::Point2D pts[2] = {c, polarToPx(axes, rect, th, rmax)};
            strokePxPoly(cmd, gpu().spine(), clip, ext, pts,
                         style.xAxis.gridColor,
                         style.xAxis.gridLineWidth * figDpi / 72.0f);
        }
    }
    // Concentric circles at r ticks (y-axis grid), or set_rgrids radii.
    if (style.yAxis.grid) {
        auto rTicks = !axes.rgrids().empty()
            ? axes.rgrids()
            : axisTicks(style.yAxis.ticks, axes.yscale(),
                        vp.y.min, vp.y.max, float(rect.height),
                        style.yAxis.tickFont.size, figDpi, true);
        for (float r : rTicks) {
            if (r <= 0.0f || r > rmax) continue;
            auto circ = polarCircle(axes, rect, r);
            strokePxPoly(cmd, gpu().spine(), clip, ext, circ,
                         style.yAxis.gridColor,
                         style.yAxis.gridLineWidth * figDpi / 72.0f);
        }
    }
}

void Renderer::drawPolarSpineAndLabels(render::Cmd& cmd,
                                       const plot::Axes& axes,
                                       plot::Rect2D rect) {
    const auto& style = axes.style();
    const auto& vp = axes.viewport();
    const float figDpi =
        axes.figure() ? axes.figure()->dpi() : style.dpi;
    float rmax = std::max(std::fabs(vp.y.min), std::fabs(vp.y.max));
    if (rmax <= 0.0f) rmax = 1.0f;
    auto ext = backend_.extent();
    plot::Rect2D fullRect{0, 0, ext.width, ext.height};
    constexpr float kPi = 3.14159265358979323846f;

    // Circular outer spine at rmax.
    auto circ = polarCircle(axes, rect, rmax);
    strokePxPoly(cmd, gpu().spine(), fullRect, ext, circ,
                 style.xAxis.color,
                 std::max(style.xAxis.lineWidth * figDpi / 72.0f, 1.0f));

    if (!textReady_) return;
    float scale = style.xAxis.tickFont.size * figDpi / (72.0f * 16.0f);
    auto labelColor =
        style.xAxis.ticks.labelColor.value_or(style.xAxis.color);
    const auto& tc = style.xAxis.ticks;
    float pad = tc.majorPad * figDpi / 72.0f + tc.majorSize * figDpi / 72.0f;

    // Theta labels at each π/4 (or set_thetagrids degrees), centered on
    // the frame normal.
    std::vector<float> thetaDegs;
    if (!axes.thetagrids().empty()) thetaDegs = axes.thetagrids();
    else for (int k = 0; k < 8; ++k) thetaDegs.push_back(float(k * 45));
    for (float deg : thetaDegs) {
        float th = deg * kPi / 180.0f;
        auto label = std::format("{}°", int(std::lround(deg)));
        auto m = measureRichText(label, scale);
        auto c = polarToPx(axes, rect, th, rmax);
        auto edge = polarToPx(axes, rect, th + 0.01f, rmax);
        // Outward direction ≈ direction of increasing r at this theta.
        auto c0 = polarToPx(axes, rect, th, rmax * 0.9f);
        float dx = c.x - c0.x, dy = c.y - c0.y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1e-6f) { dx = edge.x - c.x; dy = edge.y - c.y;
            len = std::max(std::sqrt(dx * dx + dy * dy), 1.0f); }
        dx /= len; dy /= len;
        float lx = c.x + dx * (pad + m.height * 0.5f);
        float ly = c.y + dy * (pad + m.height * 0.5f);
        drawRichText(cmd, fullRect, label, lx - m.width * 0.5f,
                     ly + m.ascent - m.height * 0.5f,
                     labelColor, scale, 0.0f, plot::HAlign::Center,
                     &style.xAxis.tickFont);
    }

    // r labels along the 22.5° radial (mpl rlabel_position).
    if (style.yAxis.visible) {
        const auto& ytc = style.yAxis.ticks;
        auto rTicks = !axes.rgrids().empty()
            ? axes.rgrids()
            : axisTicks(ytc, axes.yscale(), vp.y.min, vp.y.max,
                        float(rect.height), style.yAxis.tickFont.size,
                        figDpi, true);
        plot::ScalarFormatter fmt;
        fmt.setLocs(rTicks);
        float labelAng = axes.rlabelPosition() * kPi / 180.0f;
        const float rScale = style.yAxis.tickFont.size * figDpi /
                             (72.0f * 16.0f);
        int i = 0;
        for (float r : rTicks) {
            if (r <= 0.0f || r > rmax) { ++i; continue; }
            auto label = fmt.format(r, i++);
            if (label.empty()) continue;
            auto m = measureRichText(label, rScale * 0.8f);
            auto p = polarToPx(axes, rect, labelAng, r);
            drawRichText(cmd, fullRect, label, p.x - m.width * 0.5f,
                         p.y + m.ascent - m.height * 0.5f,
                         labelColor, rScale * 0.8f,
                         0.0f, plot::HAlign::Center,
                         &style.yAxis.tickFont);
        }
    }
}

} // namespace volcano::render

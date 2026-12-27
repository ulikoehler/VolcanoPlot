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

// ─── Geo projection furniture (aitoff/hammer/lambert/mollweide) ─────
// The axes frame is the projected outline of the (lon, lat) domain —
// an ellipse for mollweide/aitoff/hammer, a circle for lambert. mpl
// GeoAxes draws longitude labels along the equator and latitude labels
// on the left limb; ticks default to 30° longitude / 15° latitude
// steps (set_longitude_grid/set_latitude_grid overrides).

namespace {
/// Project a (lon, lat) data point to canvas pixels.
inline plot::Point2D geoToPx(const plot::Axes& axes, plot::Rect2D rect,
                             float lon, float lat) {
    auto f = axes.dataToFraction({lon, lat});
    return {float(rect.x) + f.x * float(rect.width),
            float(rect.y) + (1.0f - f.y) * float(rect.height)};
}
/// mpl GeoAxes defaults: longitude ticks at deg2rad(-150..150, step 30),
/// latitude ticks at deg2rad(-75..75, step 15); explicit positions or a
/// locator (set_longitude_grid/set_latitude_grid) override.
std::vector<float> geoLonTicks(const plot::Axes& axes,
                             plot::Rect2D rect, float figDpi) {
    const auto& tc = axes.style().xAxis.ticks;
    if (tc.locator || tc.positions)
        return axisTicks(tc, axes.xscale(), -3.14159265358979323846f,
                         3.14159265358979323846f, float(rect.width),
                         axes.style().xAxis.tickFont.size, figDpi, false);
    std::vector<float> t;
    for (int d = -150; d <= 150; d += 30)
        t.push_back(float(d) * 0.017453292519943295f);
    return t;
}
std::vector<float> geoLatTicks(const plot::Axes& axes,
                             plot::Rect2D rect, float figDpi) {
    const auto& tc = axes.style().yAxis.ticks;
    if (tc.locator || tc.positions)
        return axisTicks(tc, axes.yscale(), -1.5707963267948966f,
                         1.5707963267948966f, float(rect.height),
                         axes.style().yAxis.tickFont.size, figDpi, true);
    std::vector<float> t;
    for (int d = -75; d <= 75; d += 15)
        t.push_back(float(d) * 0.017453292519943295f);
    return t;
}
} // namespace

void Renderer::drawGeoGrid(render::Cmd& cmd, const plot::Axes& axes,
                           plot::Rect2D rect) {
    const auto& style = axes.style();
    const float figDpi =
        axes.figure() ? axes.figure()->dpi() : style.dpi;
    plot::Rect2D clip{rect.x, rect.y, rect.width, rect.height};
    auto ext = backend_.extent();
    constexpr float kPi = 3.14159265358979323846f;
    constexpr float kHalfPi = 1.5707963267948966f;
    // mpl set_longitude_grid_ends(75): meridian lines stop at ±75°.
    const float ends =
        axes.longitudeGridEnds() * 0.017453292519943295f;

    // Meridians at each longitude tick (x-axis grid).
    if (style.xAxis.grid) {
        for (float lon : geoLonTicks(axes, rect, figDpi)) {
            std::vector<plot::Point2D> pts;
            pts.reserve(65);
            for (int i = 0; i <= 64; ++i)
                pts.push_back(geoToPx(axes, rect, lon,
                                      -ends + 2.0f * ends *
                                          float(i) / 64.0f));
            strokePxPoly(cmd, gpu().spine(), clip, ext, pts,
                         style.xAxis.gridColor,
                         style.xAxis.gridLineWidth * figDpi / 72.0f);
        }
    }
    // Parallels at each latitude tick (y-axis grid).
    if (style.yAxis.grid) {
        for (float lat : geoLatTicks(axes, rect, figDpi)) {
            std::vector<plot::Point2D> pts;
            pts.reserve(129);
            for (int i = 0; i <= 128; ++i)
                pts.push_back(geoToPx(axes, rect,
                                      -kPi + 2.0f * kPi * float(i) / 128.0f,
                                      lat));
            strokePxPoly(cmd, gpu().spine(), clip, ext, pts,
                         style.yAxis.gridColor,
                         style.yAxis.gridLineWidth * figDpi / 72.0f);
        }
    }
}

void Renderer::drawGeoFrameAndLabels(render::Cmd& cmd,
                                     const plot::Axes& axes,
                                     plot::Rect2D rect) {
    const auto& style = axes.style();
    const float figDpi =
        axes.figure() ? axes.figure()->dpi() : style.dpi;
    auto ext = backend_.extent();
    plot::Rect2D fullRect{0, 0, ext.width, ext.height};
    constexpr float kPi = 3.14159265358979323846f;
    constexpr float kHalfPi = 1.5707963267948966f;
    constexpr float kDeg = 57.29577951308232f;

    // Projected domain boundary: bottom edge (lat=-π/2) → right limb
    // (lon=+π) → top edge (lat=+π/2) → left limb (lon=-π). Degenerate
    // edges (poles collapse to a point for mollweide et al.) just add
    // coincident vertices.
    std::vector<plot::Point2D> bd;
    bd.reserve(4 * 97 + 1);
    for (int i = 0; i <= 96; ++i)
        bd.push_back(geoToPx(axes, rect,
                             -kPi + 2.0f * kPi * float(i) / 96.0f,
                             -kHalfPi));
    for (int i = 0; i <= 96; ++i)
        bd.push_back(geoToPx(axes, rect, kPi,
                             -kHalfPi + kPi * float(i) / 96.0f));
    for (int i = 0; i <= 96; ++i)
        bd.push_back(geoToPx(axes, rect,
                             kPi - 2.0f * kPi * float(i) / 96.0f,
                             kHalfPi));
    for (int i = 0; i <= 96; ++i)
        bd.push_back(geoToPx(axes, rect, -kPi,
                             kHalfPi - kPi * float(i) / 96.0f));
    bd.push_back(bd.front());
    strokePxPoly(cmd, gpu().spine(), fullRect, ext, bd,
                 style.xAxis.color,
                 std::max(style.xAxis.lineWidth * figDpi / 72.0f, 1.0f));

    if (!textReady_) return;
    const auto& tc = style.xAxis.ticks;
    float scale = style.xAxis.tickFont.size * figDpi / (72.0f * 16.0f);
    auto labelColor =
        style.xAxis.ticks.labelColor.value_or(style.xAxis.color);
    float pad = (tc.majorPad + tc.majorSize) * figDpi / 72.0f;

    // Longitude labels centered on the equator (mpl _xaxis_text
    // transforms place them at lat=0 with a ±4px offset).
    if (style.xAxis.visible) {
        for (float lon : geoLonTicks(axes, rect, figDpi)) {
            auto label = std::format(
                "{}°", int(std::lround(lon * kDeg)));
            auto m = measureRichText(label, scale);
            auto p = geoToPx(axes, rect, lon, 0.0f);
            drawRichText(cmd, fullRect, label,
                         p.x - m.width * 0.5f,
                         p.y + m.ascent * 0.5f + pad * 0.25f,
                         labelColor, scale, 0.0f, plot::HAlign::Center,
                         &style.xAxis.tickFont);
        }
    }
    // Latitude labels on the left limb, right-aligned just outside
    // (mpl _yaxis_text1 transform: limb point − 8px).
    if (style.yAxis.visible) {
        for (float lat : geoLatTicks(axes, rect, figDpi)) {
            auto label = std::format(
                "{}°", int(std::lround(lat * kDeg)));
            auto m = measureRichText(label, scale);
            auto p = geoToPx(axes, rect, -kPi, lat);
            drawRichText(cmd, fullRect, label,
                         p.x - m.width - pad * 0.5f - 2.0f,
                         p.y + m.ascent - m.height * 0.5f,
                         labelColor, scale, 0.0f, plot::HAlign::Left,
                         &style.yAxis.tickFont);
        }
    }
}

} // namespace volcano::render

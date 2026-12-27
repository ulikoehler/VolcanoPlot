// Shared rotated-text alignment for the raster and vector renderers.
#pragma once
#include <volcano/plot/Types.hpp>
#include <algorithm>
#include <cmath>

namespace volcano::render {

/// mpl rotation_mode='default' text alignment, y-down screen space.
/// The unrotated text bbox corners (relative to the baseline origin)
/// are rotated about that origin — positive rotation is visually
/// counterclockwise (mpl semantics) — and the rotated bbox is then
/// aligned to the anchor point by ha/va. Returns the draw origin
/// (baseline start) to pass to the text renderer.
inline plot::Point2D alignRotatedText(
    float anchorX, float anchorY, float width, float ascent,
    float descent, float rotation, plot::HAlign ha, plot::VAlign va) {
    float c = std::cos(rotation), s = std::sin(rotation);
    auto rotP = [&](float dx, float dy) {
        return plot::Point2D{dx * c + dy * s, -dx * s + dy * c};
    };
    const plot::Point2D corners[4] = {rotP(0.0f, -ascent),
                                      rotP(width, -ascent),
                                      rotP(width, descent),
                                      rotP(0.0f, descent)};
    float xmin = corners[0].x, xmax = corners[0].x;
    float ymin = corners[0].y, ymax = corners[0].y;
    for (const auto& p : corners) {
        xmin = std::min(xmin, p.x);
        xmax = std::max(xmax, p.x);
        ymin = std::min(ymin, p.y);
        ymax = std::max(ymax, p.y);
    }
    float offx = ha == plot::HAlign::Center ? (xmin + xmax) * 0.5f
               : ha == plot::HAlign::Right  ? xmax : xmin;
    float offy = va == plot::VAlign::Top     ? ymin
               : va == plot::VAlign::Bottom  ? ymax
               : va == plot::VAlign::Center  ? (ymin + ymax) * 0.5f
               : 0.0f; // Baseline: rotate about the anchor itself.
    return {anchorX - offx, anchorY - offy};
}

} // namespace volcano::render

// volcano/plot/plots/ContourPlot.cpp — contour and contourf implementation
#include "volcano/plot/Ticks.hpp"
#include "volcano/plot/Collections.hpp"
#include "volcano/plot/plots/ContourPlot.hpp"
#include "volcano/render/Offload.hpp"
#include "volcano/plot/Stroke.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "../VectorEmitHelpers.hpp"
#include "volcano/text/TextRenderer.hpp"
#include "volcano/backend/Backend.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <thread>
#include <limits>
#include <map>

#include "ContourPlotInternal.hpp"

namespace volcano::plot {

void ContourPlot::draw(render::Cmd& cmd, render::Renderer& r,
                       const Axes& axes, Rect2D rect) {
    if (!prepared_) return;
    if (gpuTess_) {
        drawGpuTess(cmd, r, axes, rect);
        return;
    }
    if (segments_.empty()) return;
    // mpl colors each level from the colormap (default: image.cmap =
    // viridis) and renders negative levels dashed. Stroke per level into
    // pixel-space triangle meshes so colors/dashes differ per level.
    auto toPx = [&](const Point2D& p) {
        auto f = axes.dataToFraction(p);
        return Point2D{rect.x + f.x * float(rect.width),
                       rect.y + (1.0f - f.y) * float(rect.height)};
    };
    Rect2D clip = clipRectVk(rect, r.gpu().extent());
    Extent2D res = r.gpu().extent();
    auto& spine = r.gpu().spine();

    // Group segment indices by level (levels are few).
    std::map<float, std::vector<size_t>> byLevel;
    for (size_t i = 0; i + 1 < segments_.size(); i += 2)
        byLevel[segLevels_[i / 2]].push_back(i);

    // Inline clabel gaps: measure each label's pixel-space box up front
    // and skip segments running underneath it (matplotlib `clabel`
    // `inline=True` behavior — the contour line is broken under labels).
    std::map<float, Point2D> anchors;
    std::map<float, Rect2Df> labelBoxes;
    if (config_.clabel) {
        anchors = clabelAnchors();
        auto& text = r.gpu().text();
        constexpr float pad = 2.0f;
        for (const auto& [level, a] : anchors) {
            auto m = text.measureText(std::format("{:g}", level),
                                      config_.clabelFontScale);
            auto f = axes.dataToFraction(a);
            float px = rect.x + f.x * float(rect.width);
            float py = rect.y + (1.0f - f.y) * float(rect.height);
            labelBoxes[level] = {px - m.width * 0.5f - pad,
                                 py - m.height * 0.5f - pad,
                                 m.width + 2.0f * pad,
                                 m.height + 2.0f * pad};
        }
    }

    float lMin = config_.levels.front(), lMax = config_.levels.back();
    float lRange = std::max(1e-9f, lMax - lMin);
    StrokeParams sp;
    const float widthPx = config_.lineWidth * axes.dpi() / 72.0f;
    sp.width = widthPx;
    for (const auto& [level, idx] : byLevel) {
        // mpl: negative contour levels are dashed by default.
        sp.dashes.clear();
        // mpl: dashed negatives only for monochrome (colors=) contours.
        if (level < 0.0f && !config_.cmap)
            sp.dashes = dashPattern(LineStyle::Dashed, widthPx);
        auto boxIt = labelBoxes.find(level);
        const Rect2Df* box = boxIt != labelBoxes.end() ? &boxIt->second
                                                       : nullptr;
        std::vector<Point2D> tris;
        for (size_t i : idx) {
            Point2D seg[2] = {toPx(segments_[i]), toPx(segments_[i + 1])};
            if (box) {
                float mx = (seg[0].x + seg[1].x) * 0.5f;
                float my = (seg[0].y + seg[1].y) * 0.5f;
                if (mx >= box->x && mx <= box->x + box->w &&
                    my >= box->y && my <= box->y + box->h)
                    continue;
            }
            auto mesh = strokePolyline(seg, sp);
            tris.insert(tris.end(), mesh.verts.begin(), mesh.verts.end());
        }
        Color color = config_.lineColor;
        if (config_.cmap) {
            float t = (level - lMin) / lRange;
            color = config_.cmap->sample(std::clamp(t, 0.0f, 1.0f));
        }
        if (!tris.empty())
            spine.drawTriangles(cmd, clip, res, tris, color);
    }
    if (config_.clabel) drawClabels(cmd, r, axes, rect);
}

void ContourPlot::drawGpuTess(render::Cmd& cmd, render::Renderer& r,
                              const Axes& axes, Rect2D rect) {
    // The device path is affine-only: a linear scale on a rectilinear
    // projection (log/symlog scales or a custom mpl transform would
    // make data→pixel non-affine).
    if (axes.projection().kind != ProjectionKind::Rectilinear ||
        axes.xscale().kind != ScaleKind::Linear ||
        axes.yscale().kind != ScaleKind::Linear) {
        if (segments_.empty()) { marchingSquares(); }
        gpuTess_ = false;
        draw(cmd, r, axes, rect);
        return;
    }
    const auto& vp = axes.viewport();
    const float kx = (vp.x.span() > 0.0f)
        ? float(rect.width) / vp.x.span() : 0.0f;
    const float ky = (vp.y.span() > 0.0f)
        ? float(rect.height) / vp.y.span() : 0.0f;
    if (kx == 0.0f || ky == 0.0f) return;
    const float dx = grid_.xRange.span() / float(grid_.width - 1);
    const float dy = grid_.yRange.span() / float(grid_.height - 1);
    // px = bx + i*ax, py = by + j*ay in grid-index space.
    const float bx = float(rect.x) + (grid_.xRange.min - vp.x.min) * kx;
    const float ax = dx * kx;
    const float by = float(rect.y) + float(rect.height) -
                     (grid_.yRange.min - vp.y.min) * ky;
    const float ay = -dy * ky;

    const float lMin = config_.levels.front();
    const float lMax = config_.levels.back();
    const float lRange = std::max(1e-9f, lMax - lMin);
    std::vector<Color> colors(config_.levels.size());
    for (size_t i = 0; i < config_.levels.size(); ++i) {
        colors[i] = config_.lineColor;
        if (config_.cmap) {
            const float t = std::clamp(
                (config_.levels[i] - lMin) / lRange, 0.0f, 1.0f);
            colors[i] = config_.cmap->sample(t);
        }
    }
    // mpl dashes negative contour levels; the device path walks each
    // segment with the same pattern the CPU stroker uses.
    std::vector<float> dashes(config_.levels.size() * 2, 0.0f);
    const float widthPx = config_.lineWidth * axes.dpi() / 72.0f;
    const auto dash = dashPattern(LineStyle::Dashed, widthPx);
    for (size_t i = 0; i < config_.levels.size(); ++i) {
        if (config_.levels[i] >= 0.0f || dash.size() < 2 ||
            config_.cmap) continue;
        dashes[i * 2] = dash[0];
        dashes[i * 2 + 1] = dash[1];
    }
    if (!r.gpu().contourTessellate(
            grid_.values, grid_.width, grid_.height, config_.levels,
            colors, bx, ax, by, ay, widthPx, dashes,
            gpuSoup_, gpuCount_))
        return;
    r.gpu().spine().drawTrianglesGpuIndirect(
        cmd, clipRectVk(rect, r.gpu().extent()), r.gpu().extent(),
        gpuSoup_, 0, gpuCount_);
}

std::map<float, Point2D> ContourPlot::clabelAnchors() const {
    // One anchor per level: midpoint of the segment closest to the
    // level's centroid of segment midpoints (lands on the contour ring).
    std::map<float, std::vector<Point2D>> byLevel;
    for (size_t i = 0; i + 1 < segments_.size(); i += 2)
        byLevel[segLevels_[i / 2]].push_back(
            {(segments_[i].x + segments_[i + 1].x) * 0.5f,
             (segments_[i].y + segments_[i + 1].y) * 0.5f});

    std::map<float, Point2D> out;
    for (const auto& [level, mids] : byLevel) {
        if (!config_.clabelLevels.empty() &&
            std::find(config_.clabelLevels.begin(),
                      config_.clabelLevels.end(), level) ==
                config_.clabelLevels.end())
            continue;
        if (mids.empty()) continue;
        Point2D c{0, 0};
        for (auto& m : mids) { c.x += m.x; c.y += m.y; }
        c.x /= float(mids.size()); c.y /= float(mids.size());
        const Point2D* best = &mids[0];
        float bestD = 1e30f;
        for (const auto& m : mids) {
            float d = (m.x - c.x) * (m.x - c.x) + (m.y - c.y) * (m.y - c.y);
            if (d < bestD) { bestD = d; best = &m; }
        }
        out[level] = *best;
    }
    return out;
}

void ContourPlot::drawClabels(render::Cmd& cmd, render::Renderer& r,
                              const Axes& axes, Rect2D rect) {
    Color color = config_.clabelColor.a > 0 ? config_.clabelColor
                                            : config_.lineColor;
    Rect2D clip = clipRectVk(rect, r.gpu().extent());
    auto& text = r.gpu().text();

    for (const auto& [level, anchor] : clabelAnchors()) {
        // Data → pixel.
        auto f = axes.dataToFraction(anchor);
        float px = rect.x + f.x * float(rect.width);
        float py = rect.y + (1.0f - f.y) * float(rect.height);
        std::string s = std::format("{:g}", level);
        auto m = text.measureText(s, config_.clabelFontScale);
        text.draw(cmd, clip, s, px - m.width * 0.5f,
                  py + m.ascent - m.height * 0.5f, color,
                  config_.clabelFontScale);
    }
}

} // namespace volcano::plot

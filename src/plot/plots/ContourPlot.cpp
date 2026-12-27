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

namespace volcano::plot {

namespace {

const Colormap& defaultColormap() {
    return colormaps::viridis();
}

// ─── Marching Squares Lookup Table ──────────────────────────────────────────
//
// Cell corner layout:
//   TL --- TR        3 --- 2
//    |       |        |       |
//   BL --- BR        0 --- 1
//
// Edge layout:
//   Edge 0: bottom (BL → BR)
//   Edge 1: right  (BR → TR)
//   Edge 2: top    (TR → TL)
//   Edge 3: left   (TL → BL)
//
// For a given level L, the 4-bit code is:
//   bit 0: BL >= L, bit 1: BR >= L, bit 2: TR >= L, bit 3: TL >= L
//
// For each case (0–15), the table gives pairs of edge indices to
// interpolate. -1 means no more segments.

struct EdgePair { int e0, e1; };

// Non-saddle cases (and saddle cases resolved with center < level).
constexpr EdgePair kMarchTable[16] = {
    {-1, -1},  //  0: none above
    { 3,  0},  //  1: BL
    { 0,  1},  //  2: BR
    { 3,  1},  //  3: BL, BR
    { 1,  2},  //  4: TR
    { 3,  2},  //  5: BL, TR (saddle, center below)
    { 0,  2},  //  6: BR, TR
    { 3,  2},  //  7: BL, BR, TR
    { 2,  3},  //  8: TL
    { 0,  2},  //  9: BL, TL
    { 0,  3},  // 10: BR, TL (saddle, center below)
    { 1,  2},  // 11: BL, BR, TL
    { 1,  3},  // 12: TR, TL
    { 0,  1},  // 13: BL, TR, TL
    { 0,  3},  // 14: BR, TR, TL
    {-1, -1},  // 15: all above
};

// Saddle alternatives (center >= level merges the above-regions).
constexpr EdgePair kMarchSaddleAbove[16] = {
    {-1, -1},  //  0
    { 3,  0},  //  1
    { 0,  1},  //  2
    { 3,  1},  //  3
    { 1,  2},  //  4
    { 0,  1},  //  5: BL, TR (saddle, center above) → connect 0-1, 2-3
    { 0,  2},  //  6
    { 3,  2},  //  7
    { 2,  3},  //  8
    { 0,  2},  //  9
    { 1,  2},  // 10: BR, TL (saddle, center above) → connect 1-2, 0-3
    { 1,  2},  // 11
    { 1,  3},  // 12
    { 0,  1},  // 13
    { 0,  3},  // 14
    {-1, -1},  // 15
};

// Only cases 5 and 10 are saddles.
constexpr bool isSaddle(int code) { return code == 5 || code == 10; }

/// Interpolate the position where `level` crosses an edge of the cell.
/// edge 0=bottom, 1=right, 2=top, 3=left.
Point2D interpEdge(int edge, float level,
                   float x0, float y0, float x1, float y1,
                   float vBL, float vBR, float vTR, float vTL) {
    auto lerp = [](float a, float b, float t) { return a + t * (b - a); };
    switch (edge) {
    case 0: { // bottom: BL→BR
        float t = (level - vBL) / (vBR - vBL);
        return {lerp(x0, x1, t), y0};
    }
    case 1: { // right: BR→TR
        float t = (level - vBR) / (vTR - vBR);
        return {x1, lerp(y0, y1, t)};
    }
    case 2: { // top: TR→TL
        float t = (level - vTR) / (vTL - vTR);
        return {lerp(x1, x0, t), y1};
    }
    default: { // left: TL→BL
        float t = (level - vTL) / (vBL - vTL);
        return {x0, lerp(y1, y0, t)};
    }
    }
}

/// Sutherland-Hodgman polygon clipping vertex with associated scalar value.
struct ClipVertex { Point2D pos; float val; };

/// Clip polygon to keep vertices with val >= level.
std::vector<ClipVertex> clipAbove(std::span<const ClipVertex> poly, float level) {
    std::vector<ClipVertex> out;
    if (poly.empty()) return out;
    auto n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const auto& cur = poly[i];
        const auto& nxt = poly[(i + 1) % n];
        bool curIn = cur.val >= level;
        bool nxtIn = nxt.val >= level;
        if (curIn) out.push_back(cur);
        if (curIn != nxtIn) {
            float t = (level - cur.val) / (nxt.val - cur.val);
            out.push_back({{
                cur.pos.x + t * (nxt.pos.x - cur.pos.x),
                cur.pos.y + t * (nxt.pos.y - cur.pos.y)
            }, level});
        }
    }
    return out;
}

/// Clip polygon to keep vertices with val <= level.
std::vector<ClipVertex> clipBelow(std::span<const ClipVertex> poly, float level) {
    std::vector<ClipVertex> out;
    if (poly.empty()) return out;
    auto n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const auto& cur = poly[i];
        const auto& nxt = poly[(i + 1) % n];
        bool curIn = cur.val <= level;
        bool nxtIn = nxt.val <= level;
        if (curIn) out.push_back(cur);
        if (curIn != nxtIn) {
            float t = (level - cur.val) / (nxt.val - cur.val);
            out.push_back({{
                cur.pos.x + t * (nxt.pos.x - cur.pos.x),
                cur.pos.y + t * (nxt.pos.y - cur.pos.y)
            }, level});
        }
    }
    return out;
}

/// Compute auto levels evenly spaced across the value range.
std::vector<float> autoLevels(float vmin, float vmax, int n) {
    if (n < 2) n = 2;
    if (vmax <= vmin) vmax = vmin + 1.0f;
    // matplotlib _autolev: MaxNLocator(N+1) nice-number levels.
    return MaxNLocator(n + 1).tickValues(vmin, vmax);
}

/// Find the value range of a grid.
std::pair<float, float> gridValueRange(const Grid2D& grid) {
    if (grid.valueRange.valid())
        return {grid.valueRange.min, grid.valueRange.max};
    float vmin = std::numeric_limits<float>::max();
    float vmax = std::numeric_limits<float>::lowest();
    for (float v : grid.values) {
        vmin = std::min(vmin, v);
        vmax = std::max(vmax, v);
    }
    return {vmin, vmax};
}

} // namespace

// ═══════════════════════════════════════════════════════════════════════════
// ContourPlot — contour lines
// ═══════════════════════════════════════════════════════════════════════════

ContourPlot::ContourPlot(Grid2D grid, ContourConfig config)
    : grid_(std::move(grid)), config_(std::move(config)) {}

void ContourPlot::computeLevels() {
    if (!config_.levels.empty()) return;
    auto [vmin, vmax] = gridValueRange(grid_);
    config_.levels = autoLevels(vmin, vmax, config_.numLevels);
}

void ContourPlot::marchingSquares() {
    segments_.clear();
    segLevels_.clear();
    const auto& g = grid_;
    if (g.width < 2 || g.height < 2) return;

    float dx = g.xRange.span() / (g.width - 1);
    float dy = g.yRange.span() / (g.height - 1);

    for (uint32_t j = 0; j < g.height - 1; ++j) {
        for (uint32_t i = 0; i < g.width - 1; ++i) {
            // Corner values (BL, BR, TR, TL).
            float vBL = g.values[j * g.width + i];
            float vBR = g.values[j * g.width + (i + 1)];
            float vTR = g.values[(j + 1) * g.width + (i + 1)];
            float vTL = g.values[(j + 1) * g.width + i];
            // Corner positions.
            float x0 = g.xRange.min + i * dx;
            float x1 = x0 + dx;
            float y0 = g.yRange.min + j * dy;
            float y1 = y0 + dy;

            for (float level : config_.levels) {
                int code = ((vBL >= level) ? 1 : 0) |
                           ((vBR >= level) ? 2 : 0) |
                           ((vTR >= level) ? 4 : 0) |
                           ((vTL >= level) ? 8 : 0);
                if (code == 0 || code == 15) continue;

                const EdgePair* pairs = kMarchTable;
                if (isSaddle(code)) {
                    float center = (vBL + vBR + vTR + vTL) * 0.25f;
                    pairs = (center >= level) ? kMarchSaddleAbove : kMarchTable;
                }

                if (pairs[code].e0 >= 0) {
                    segments_.push_back(interpEdge(pairs[code].e0, level,
                                                   x0, y0, x1, y1,
                                                   vBL, vBR, vTR, vTL));
                    segments_.push_back(interpEdge(pairs[code].e1, level,
                                                   x0, y0, x1, y1,
                                                   vBL, vBR, vTR, vTL));
                    segLevels_.push_back(level);
                }
            }
        }
    }
}

void ContourPlot::prepare(render::Renderer& r) {
    computeLevels();
    // GPU contour extraction: the whole marching-squares + stroking
    // pipeline runs on the device and never comes back to the CPU. It
    // needs a backend that implements it, the policy to allow it, and
    // no feature that depends on the CPU segment list — clabels are
    // placed from the segments, and mpl dashes negative levels, which
    // needs arc-length dashing along the polyline.
    gpuTess_ = false;
    if (r.gpu().supportsContourTessellate() &&
        render::OffloadConfig::allowGpu(
            render::OffloadConfig::global().contours) &&
        !config_.clabel &&
        grid_.width >= 2 && grid_.height >= 2) {
        gpuTess_ = true;
        prepared_ = true;
        return;
    }
    marchingSquares();
    if (!renderer_) renderer_ = r.gpu().createLineSegmentRenderer();
    if (!segments_.empty()) {
        renderer_->upload(std::span{segments_}, config_.lineColor,
                         config_.lineWidth *
                             (owner() ? owner()->dpi() : 72.0f) / 72.0f);
    }
    prepared_ = true;
}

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

void ContourPlot::emitVector(render::VectorCanvas& c, const Axes& axes,
                             Rect2D rect) {
    if (segments_.empty()) { computeLevels(); marchingSquares(); }
    if (segments_.empty()) return;
    auto toPx = pxMapper(axes, rect);
    // Inline clabel gaps: approximate each label's pixel box (writers
    // lack font metrics) and skip segments underneath it.
    std::map<float, Rect2Df> labelBoxes;
    std::map<float, Point2D> anchors;
    if (config_.clabel) {
        anchors = clabelAnchors();
        float size = 16.0f * config_.clabelFontScale;
        for (const auto& [level, a] : anchors) {
            auto s = std::format("{:g}", level);
            float w = float(s.size()) * size * 0.55f + 4.0f;
            float h = size + 4.0f;
            auto p = toPx(a);
            labelBoxes[level] = {p.x - w * 0.5f, p.y - h * 0.5f, w, h};
        }
    }
    render::VectorCanvas::Pen pen;
    pen.color = config_.lineColor;
    pen.width = config_.lineWidth * axes.dpi() / 72.0f;
    for (size_t i = 0; i + 1 < segments_.size(); i += 2) {
        if (config_.cmap && !config_.levels.empty()) {
            float t = (segLevels_[i / 2] - config_.levels.front()) /
                      std::max(1e-9f, config_.levels.back() -
                                      config_.levels.front());
            pen.color = config_.cmap->sample(std::clamp(t, 0.0f, 1.0f));
        }
        Point2D seg[2] = {toPx(segments_[i]), toPx(segments_[i + 1])};
        auto boxIt = labelBoxes.find(segLevels_[i / 2]);
        if (boxIt != labelBoxes.end()) {
            const auto& b = boxIt->second;
            float mx = (seg[0].x + seg[1].x) * 0.5f;
            float my = (seg[0].y + seg[1].y) * 0.5f;
            if (mx >= b.x && mx <= b.x + b.w && my >= b.y && my <= b.y + b.h)
                continue;
        }
        c.polyline(seg, pen);
    }
    // clabel text at each level's representative midpoint.
    if (config_.clabel) {
        Color tcol = config_.clabelColor.a > 0 ? config_.clabelColor
                                               : config_.lineColor;
        for (const auto& [level, anchor] : anchors) {
            auto p = toPx(anchor);
            c.text(p, std::format("{:g}", level),
                   16.0f * config_.clabelFontScale, tcol);
        }
    }
}

void ContourPlot::contributeToAutoscale(Viewport& v) const {
    v.x.min = std::min(v.x.min, grid_.xRange.min);
    v.x.max = std::max(v.x.max, grid_.xRange.max);
    v.y.min = std::min(v.y.min, grid_.yRange.min);
    v.y.max = std::max(v.y.max, grid_.yRange.max);
}

// ═══════════════════════════════════════════════════════════════════════════
// ContourfPlot — filled contour bands
// ═══════════════════════════════════════════════════════════════════════════

ContourfPlot::ContourfPlot(Grid2D grid, ContourConfig config)
    : grid_(std::move(grid)), config_(std::move(config)) {}

Color ContourfPlot::legendColor() const {
    if (config_.cmap) return config_.cmap->sample(0.5f);
    return Color::fromRgba8(128, 128, 128, 255);
}

void ContourfPlot::computeLevels() {
    if (!config_.levels.empty()) return;
    auto [vmin, vmax] = gridValueRange(grid_);
    config_.levels = autoLevels(vmin, vmax, config_.numLevels);
}

void ContourfPlot::marchingSquaresFilled() {
    positions_.clear();
    colors_.clear();
    bandRings_.clear();
    const auto& g = grid_;
    if (g.width < 2 || g.height < 2) return;

    auto [vmin, vmax] = gridValueRange(g);
    float vrange = vmax - vmin;
    if (vrange <= 0.0f) vrange = 1.0f;

    float dx = g.xRange.span() / (g.width - 1);
    float dy = g.yRange.span() / (g.height - 1);

    // Build level bands: [levels[0], levels[1]], [levels[1], levels[2]], ...
    // Plus below-min and above-max bands.
    const auto& L = config_.levels;
    int numBands = static_cast<int>(L.size()) - 1;
    const bool wantRings = !config_.hatches.empty();
    if (wantRings)
        bandRings_.resize(size_t(numBands) + 1);

    // Clip each cell of rows [j0,j1) against every band, emitting
    // fan-triangulated band-coloured triangles (and optional hatch
    // rings) into the caller-owned buffers — pure function of the row
    // range, so disjoint row ranges run on worker threads and merge
    // afterwards.
    auto fillRows = [&](uint32_t j0, uint32_t j1,
                        std::vector<Point2D>& pos,
                        std::vector<Color>& col,
                        std::vector<std::vector<std::vector<Point2D>>>* rings) {
        const Colormap& cmap = config_.cmap ? *config_.cmap
                                            : defaultColormap();
        for (uint32_t j = j0; j < j1; ++j) {
            for (uint32_t i = 0; i < g.width - 1; ++i) {
                float vBL = g.values[j * g.width + i];
                float vBR = g.values[j * g.width + (i + 1)];
                float vTR = g.values[(j + 1) * g.width + (i + 1)];
                float vTL = g.values[(j + 1) * g.width + i];
                float x0 = g.xRange.min + i * dx;
                float x1 = x0 + dx;
                float y0 = g.yRange.min + j * dy;
                float y1 = y0 + dy;

                // Cell polygon (BL, BR, TR, TL).
                ClipVertex cell[] = {
                    {{x0, y0}, vBL},
                    {{x1, y0}, vBR},
                    {{x1, y1}, vTR},
                    {{x0, y1}, vTL},
                };
                float cellMin = std::min({vBL, vBR, vTR, vTL});
                float cellMax = std::max({vBL, vBR, vTR, vTL});

                for (int b = 0; b <= numBands; ++b) {
                    float lo = (b == 0) ? (vmin - 1.0f) : L[b - 1];
                    float hi = (b == numBands) ? (vmax + 1.0f) : L[b];

                    // Skip bands that don't intersect this cell.
                    if (cellMax < lo || cellMin > hi) continue;

                    // Clip cell to [lo, hi] band.
                    auto poly = clipAbove(cell, lo);
                    poly = clipBelow(poly, hi);
                    if (poly.size() < 3) continue;

                    // Record the band ring for hatch overlay (draw()).
                    if (rings) {
                        auto& ring = (*rings)[b].emplace_back();
                        ring.reserve(poly.size());
                        for (auto& cv : poly) ring.push_back(cv.pos);
                    }

                    // Compute band color.
                    float mid = (lo + hi) * 0.5f;
                    float t = std::clamp((mid - vmin) / vrange, 0.0f, 1.0f);
                    Color color = cmap.sample(t);

                    // Fan triangulate.
                    for (size_t k = 1; k + 1 < poly.size(); ++k) {
                        pos.push_back(poly[0].pos);
                        pos.push_back(poly[k].pos);
                        pos.push_back(poly[k + 1].pos);
                        col.push_back(color);
                        col.push_back(color);
                        col.push_back(color);
                    }
                }
            }
        }
    };

    // Large grids: split rows across worker threads (no redundant
    // scanning — each thread owns a disjoint row range covering all
    // bands). Per-band triangles tile disjoint regions, so ordering
    // across row chunks is visually irrelevant.
    const uint64_t work =
        uint64_t(g.width - 1) * (g.height - 1) * (numBands + 1);
    unsigned nt = std::min<unsigned>(
        std::thread::hardware_concurrency(), 8u);
    nt = std::min<unsigned>(nt, g.height - 1);
    if (work >= 200'000 && nt > 1) {
        std::vector<std::vector<Point2D>> tpos(nt);
        std::vector<std::vector<Color>> tcol(nt);
        std::vector<std::vector<std::vector<std::vector<Point2D>>>>
            trings(nt);
        std::vector<std::thread> workers;
        workers.reserve(nt);
        for (unsigned t = 0; t < nt; ++t) {
            uint32_t j0 = (g.height - 1) * t / nt;
            uint32_t j1 = (g.height - 1) * (t + 1) / nt;
            if (wantRings) trings[t].resize(size_t(numBands) + 1);
            workers.emplace_back([&, t, j0, j1] {
                fillRows(j0, j1, tpos[t], tcol[t],
                         wantRings ? &trings[t] : nullptr);
            });
        }
        for (auto& w : workers) w.join();
        for (unsigned t = 0; t < nt; ++t) {
            positions_.insert(positions_.end(), tpos[t].begin(),
                              tpos[t].end());
            colors_.insert(colors_.end(), tcol[t].begin(), tcol[t].end());
            if (wantRings)
                for (int b = 0; b <= numBands; ++b) {
                    auto& src = trings[t][b];
                    auto& dst = bandRings_[b];
                    dst.insert(dst.end(), src.begin(), src.end());
                }
        }
        return;
    }
    fillRows(0, g.height - 1, positions_, colors_,
             wantRings ? &bandRings_ : nullptr);
}

void ContourfPlot::prepare(render::Renderer& r) {
    computeLevels();
    gpuEval_ = false;
    // GPU per-pixel band eval: the field uploads once as a texture and
    // the fragment shader classifies each pixel into a level band — no
    // CPU polygon tessellation. Skipped when hatches need the CPU band
    // rings, the level set is unusable, the backend lacks the path, or
    // the grid is small (the ~20 ms fixed upload/pipeline cost beats
    // CPU marching squares only above ~800k cell·level work units —
    // measured on the bench_matrix contourf cases); non-affine scales
    // downgrade lazily in draw().
    if (config_.hatches.empty() && !config_.levels.empty() &&
        !gpuEvalDisabled_ && config_.levels.size() <= 64 &&
        grid_.width >= 2 && grid_.height >= 2 &&
        int64_t(grid_.width) * grid_.height *
                int64_t(config_.levels.size()) >= 800'000 &&
        grid_.values.size() >= size_t(grid_.width) * grid_.height &&
        render::OffloadConfig::allowGpu(
            render::OffloadConfig::global().contours)) {
        if (!gpuRenderer_)
            gpuRenderer_ = r.gpu().createContourfEvalRenderer();
        // grid_ is immutable post-construction; re-upload only when the
        // level set or colormap changes (mutableConfig() exposes both).
        const Colormap* cmap = config_.cmap ? config_.cmap
                                            : &defaultColormap();
        bool stale = uploadedLevels_ != config_.levels ||
                     uploadedCmap_ != cmap ||
                     uploadedW_ != grid_.width ||
                     uploadedH_ != grid_.height;
        if (gpuRenderer_ && stale) {
            // Band colours identical to marchingSquaresFilled().
            const auto& L = config_.levels;
            auto [vmin, vmax] = gridValueRange(grid_);
            float vrange = vmax - vmin;
            if (vrange <= 0.0f) vrange = 1.0f;
            int numBands = int(L.size()) - 1;
            std::vector<Color> bandColors(size_t(numBands) + 1);
            for (int b = 0; b <= numBands; ++b) {
                float lo = (b == 0) ? (vmin - 1.0f) : L[b - 1];
                float hi = (b == numBands) ? (vmax + 1.0f) : L[b];
                float mid = (lo + hi) * 0.5f;
                float t = std::clamp((mid - vmin) / vrange, 0.0f, 1.0f);
                bandColors[b] = cmap->sample(t);
            }
            // Contourf row 0 always sits at yRange.min (the CPU fill
            // ignores Grid2D::origin).
            if (gpuRenderer_->upload(grid_.values, grid_.width,
                                     grid_.height, grid_.xRange,
                                     grid_.yRange, config_.levels,
                                     bandColors, true)) {
                uploadedLevels_ = config_.levels;
                uploadedCmap_ = cmap;
                uploadedW_ = grid_.width;
                uploadedH_ = grid_.height;
            } else {
                gpuRenderer_.reset();
                gpuEvalDisabled_ = true;
            }
        }
        gpuEval_ = gpuRenderer_ != nullptr;
    }
    if (!gpuEval_) {
        marchingSquaresFilled();
        if (!renderer_) renderer_ = r.gpu().createFillRenderer();
        if (!positions_.empty()) {
            renderer_->upload(std::span{positions_}, std::span{colors_});
        }
    }
    prepared_ = true;
}

void ContourfPlot::draw(render::Cmd& cmd, render::Renderer& r,
                        const Axes& axes, Rect2D rect) {
    if (!prepared_) return;
    if (gpuEval_) {
        // Keep strict CPU parity on non-affine scales: the CPU fill
        // approximates band edges with straight screen-space chords
        // while the eval path draws true (curved) level sets.
        if (axes.projection().kind == ProjectionKind::Rectilinear &&
            axes.xscale().kind == ScaleKind::Linear &&
            axes.yscale().kind == ScaleKind::Linear) {
            gpuRenderer_->draw(cmd, clipRectVk(rect, r.gpu().extent()),
                               axes.transform());
            return;
        }
        // Downgrade permanently: build the CPU mesh lazily.
        gpuEval_ = false;
        gpuEvalDisabled_ = true;
        gpuRenderer_.reset();
        uploadedLevels_.clear();
        uploadedCmap_ = nullptr;
        uploadedW_ = uploadedH_ = 0;
        if (positions_.empty()) {
            marchingSquaresFilled();
            if (!renderer_) renderer_ = r.gpu().createFillRenderer();
            if (!positions_.empty())
                renderer_->upload(std::span{positions_},
                                  std::span{colors_});
        }
    }
    if (!positions_.empty()) {
        Transform2D t = axes.transform();
        Rect2D vrect = clipRectVk(rect, r.gpu().extent());
        renderer_->draw(cmd, vrect, t);
    }
    // mpl contourf `hatches`: per-band hatch patterns (cycled), drawn
    // in pixel space like collection hatches.
    if (config_.hatches.empty() || bandRings_.empty()) return;
    auto toPx = pxMapper(axes, rect);
    auto clip = clipRectVk(rect, r.gpu().extent());
    auto res = r.gpu().extent();
    for (size_t b = 0; b < bandRings_.size(); ++b) {
        const auto& pat =
            config_.hatches[b % config_.hatches.size()];
        if (pat.empty()) continue;
        auto& rings = bandRings_[b];
        // Shared anchor: the band's union bbox center keeps the hatch
        // sweep phase-aligned across disjoint cells.
        Point2D lo{1e30f, 1e30f}, hi{-1e30f, -1e30f};
        for (auto& ring : rings)
            for (auto& p : ring) {
                lo.x = std::min(lo.x, p.x); lo.y = std::min(lo.y, p.y);
                hi.x = std::max(hi.x, p.x); hi.y = std::max(hi.y, p.y);
            }
        if (!(lo.x <= hi.x) || !(lo.y <= hi.y)) continue;
        Point2D cLo = toPx(lo), cHi = toPx(hi);
        Point2D anchor{(cLo.x + cHi.x) * 0.5f, (cLo.y + cHi.y) * 0.5f};
        Point2D extent{std::abs(cHi.x - cLo.x) * 0.5f,
                       std::abs(cHi.y - cLo.y) * 0.5f};
        std::vector<Point2D> tris;
        for (auto& ring : rings) {
            std::vector<Point2D> px;
            px.reserve(ring.size());
            for (auto& p : ring) px.push_back(toPx(p));
            auto h = hatchTriangles(px, pat, config_.hatchSpacing,
                                    anchor, extent);
            tris.insert(tris.end(), h.begin(), h.end());
        }
        if (!tris.empty())
            r.gpu().spine().drawTriangles(cmd, clip, res, tris,
                                            Color::black());
    }
}

void ContourfPlot::emitVector(render::VectorCanvas& c, const Axes& axes,
                              Rect2D rect) {
    if (positions_.empty()) { computeLevels(); marchingSquaresFilled(); }
    if (positions_.empty()) return;
    auto toPx = pxMapper(axes, rect);
    for (size_t i = 0; i + 2 < positions_.size(); i += 3) {
        Point2D tri[3] = {toPx(positions_[i]), toPx(positions_[i + 1]),
                          toPx(positions_[i + 2])};
        c.polygon(tri, colors_[i]);
    }
}

void ContourfPlot::contributeToAutoscale(Viewport& v) const {
    v.x.min = std::min(v.x.min, grid_.xRange.min);
    v.x.max = std::max(v.x.max, grid_.xRange.max);
    v.y.min = std::min(v.y.min, grid_.yRange.min);
    v.y.max = std::max(v.y.max, grid_.yRange.max);
    auto [zmin, zmax] = gridValueRange(grid_);
    v.z.min = std::min(v.z.min, zmin);
    v.z.max = std::max(v.z.max, zmax);
}

} // namespace volcano::plot

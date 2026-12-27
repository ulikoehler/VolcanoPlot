// volcano/plot/plots/TriContourPlot.cpp — tricontour and tricontourf
#include "volcano/plot/plots/TriContourPlot.hpp"
#include "volcano/render/Offload.hpp"
#include "volcano/plot/Stroke.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/backend/Backend.hpp"
#include "TriContourPlotInternal.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>

namespace volcano::plot {

// ═══════════════════════════════════════════════════════════════════════════
// TriContourPlot (tricontour — isolines)
// ═══════════════════════════════════════════════════════════════════════════

TriContourPlot::TriContourPlot(std::vector<float> x, std::vector<float> y,
                               std::vector<float> z, TriContourConfig config)
    : x_(std::move(x)), y_(std::move(y)), z_(std::move(z)),
      config_(std::move(config)) {
    if (x_.size() != y_.size() || x_.size() != z_.size())
        throw std::invalid_argument("TriContourPlot: x, y, z must have the same size");
    if (x_.size() < 3)
        throw std::invalid_argument("TriContourPlot: need at least 3 points");
}

TriContourPlot::TriContourPlot(std::vector<float> x, std::vector<float> y,
                               std::vector<Triangle> triangles,
                               std::vector<float> z, TriContourConfig config)
    : x_(std::move(x)), y_(std::move(y)), z_(std::move(z)),
      config_(std::move(config)), tris_(std::move(triangles)) {
    if (x_.size() != y_.size() || x_.size() != z_.size())
        throw std::invalid_argument("TriContourPlot: x, y, z must have the same size");
    if (x_.size() < 3)
        throw std::invalid_argument("TriContourPlot: need at least 3 points");
}

void TriContourPlot::computeLevels() {
    if (!config_.levels.empty()) {
        levels_ = config_.levels;
        return;
    }
    float vmin = std::numeric_limits<float>::max();
    float vmax = std::numeric_limits<float>::lowest();
    for (float v : z_) {
        if (std::isnan(v)) continue;
        vmin = std::min(vmin, v);
        vmax = std::max(vmax, v);
    }
    if (vmin >= vmax) { vmin = 0.0f; vmax = 1.0f; }
    levels_ = autoLevels(vmin, vmax, config_.numLevels);
}

void TriContourPlot::marchingTriangles() {
    segments_.clear();
    segLevels_.clear();

    for (size_t li = 0; li < levels_.size(); ++li) {
        float level = levels_[li];

        for (const auto& tri : tris_) {
            Point2D p0{x_[tri.a], y_[tri.a]};
            Point2D p1{x_[tri.b], y_[tri.b]};
            Point2D p2{x_[tri.c], y_[tri.c]};
            float z0 = z_[tri.a], z1 = z_[tri.b], z2 = z_[tri.c];

            // Skip if any z is NaN.
            if (std::isnan(z0) || std::isnan(z1) || std::isnan(z2)) continue;

            // Count how many vertices are above the level.
            bool a0 = z0 >= level;
            bool a1 = z1 >= level;
            bool a2 = z2 >= level;
            int above = (a0 ? 1 : 0) + (a1 ? 1 : 0) + (a2 ? 1 : 0);

            // No crossing or all above/below.
            if (above == 0 || above == 3) continue;

            // Find the two edges that cross the level.
            Point2D crossings[2];
            int ci = 0;
            if (a0 != a1) crossings[ci++] = interpEdge(p0, z0, p1, z1, level);
            if (a1 != a2) crossings[ci++] = interpEdge(p1, z1, p2, z2, level);
            if (a2 != a0 && ci < 2) crossings[ci++] = interpEdge(p2, z2, p0, z0, level);

            if (ci == 2) {
                segments_.push_back(crossings[0]);
                segments_.push_back(crossings[1]);
                segLevels_.push_back(level);
            }
        }
    }
}

void TriContourPlot::prepare(render::Renderer& r) {
    // Triangulate (unless an explicit triangulation was supplied).
    if (tris_.empty()) {
        std::vector<Point2D> pts(x_.size());
        for (size_t i = 0; i < x_.size(); ++i)
            pts[i] = {x_[i], y_[i]};
        tris_ = delaunay(pts);
    }

    computeLevels();
    // GPU marching-triangles offload: draw() marches + strokes on the
    // device when the transform is affine; the CPU march stays lazily
    // available for the fallback.
    gpuTess_ = r.gpu().supportsTriContourTessellate() &&
               render::OffloadConfig::allowGpu(
                   render::OffloadConfig::global().contours);
    if (!gpuTess_) marchingTriangles();

    if (!renderer_) renderer_ = r.gpu().createLineSegmentRenderer();
    if (!segments_.empty()) {
        renderer_->upload(std::span{segments_}, config_.lineColor,
                         config_.lineWidth *
                             (owner() ? owner()->dpi() : 72.0f) / 72.0f);
    }
    prepared_ = true;
}

void TriContourPlot::draw(render::Cmd& cmd, render::Renderer& r,
                          const Axes& axes, Rect2D rect) {
    if (!prepared_) return;
    // GPU path: affine-only (linear scales, rectilinear projection).
    if (gpuTess_ &&
        axes.projection().kind == ProjectionKind::Rectilinear &&
        axes.xscale().kind == ScaleKind::Linear &&
        axes.yscale().kind == ScaleKind::Linear &&
        !tris_.empty() && !levels_.empty()) {
        const auto& vp = axes.viewport();
        const float kx = vp.x.span() > 0.0f
            ? float(rect.width) / vp.x.span() : 0.0f;
        const float ky = vp.y.span() > 0.0f
            ? float(rect.height) / vp.y.span() : 0.0f;
        if (kx != 0.0f && ky != 0.0f) {
            const float ax = kx;
            const float bx = float(rect.x) - vp.x.min * kx;
            const float ay = -ky;
            const float by = float(rect.y) + float(rect.height) +
                             vp.y.min * ky;
            if (xyzPacked_.empty()) {
                xyzPacked_.resize(x_.size() * 3);
                for (size_t i = 0; i < x_.size(); ++i) {
                    xyzPacked_[i * 3] = x_[i];
                    xyzPacked_[i * 3 + 1] = y_[i];
                    xyzPacked_[i * 3 + 2] = z_[i];
                }
                trisPacked_.reserve(tris_.size() * 3);
                for (const auto& t : tris_) {
                    trisPacked_.push_back(t.a);
                    trisPacked_.push_back(t.b);
                    trisPacked_.push_back(t.c);
                }
            }
            // Per-level colors (mpl: cmap, else lineColor) + dashes on
            // negative levels — same contract as the CPU path.
            float lMin = levels_.front(), lMax = levels_.back();
            float lRange = std::max(1e-9f, lMax - lMin);
            std::vector<Color> colors(levels_.size());
            for (size_t i = 0; i < levels_.size(); ++i) {
                colors[i] = config_.lineColor;
                if (config_.cmap)
                    colors[i] = config_.cmap->sample(std::clamp(
                        (levels_[i] - lMin) / lRange, 0.0f, 1.0f));
            }
            std::vector<float> dashes(levels_.size() * 2, 0.0f);
            const float widthPx = config_.lineWidth * axes.dpi() / 72.0f;
            const auto dash = dashPattern(LineStyle::Dashed,
                                          widthPx);
            for (size_t i = 0; i < levels_.size(); ++i) {
                if (levels_[i] >= 0.0f || dash.size() < 2 ||
                    config_.cmap) continue;
                dashes[i * 2] = dash[0];
                dashes[i * 2 + 1] = dash[1];
            }
            if (r.gpu().triContourTessellate(
                    xyzPacked_, trisPacked_, levels_, colors,
                    bx, ax, by, ay, widthPx, dashes, 0,
                    gpuSoup_, gpuCount_)) {
                r.gpu().spine().drawTrianglesGpuIndirect(
                    cmd, clipRectVk(rect, r.gpu().extent()),
                    r.gpu().extent(), gpuSoup_, 0, gpuCount_);
                return;
            }
        }
    }
    if (segments_.empty()) marchingTriangles();
    if (segments_.empty()) return;
    // mpl colors each contour level from the colormap (default:
    // image.cmap = viridis) and renders negative levels dashed.
    auto toPx = [&](const Point2D& p) {
        auto f = axes.dataToFraction(p);
        return Point2D{rect.x + f.x * float(rect.width),
                       rect.y + (1.0f - f.y) * float(rect.height)};
    };
    Rect2D clip = clipRectVk(rect, r.gpu().extent());
    Extent2D res = r.gpu().extent();
    auto& spine = r.gpu().spine();

    std::map<float, std::vector<size_t>> byLevel;
    for (size_t i = 0; i + 1 < segments_.size(); i += 2)
        byLevel[segLevels_[i / 2]].push_back(i);

    float lMin = levels_.front(), lMax = levels_.back();
    float lRange = std::max(1e-9f, lMax - lMin);
    StrokeParams sp;
    const float widthPx = config_.lineWidth * axes.dpi() / 72.0f;
    sp.width = widthPx;
    for (const auto& [level, idx] : byLevel) {
        sp.dashes.clear();
        // mpl: dashed negatives only for monochrome (colors=) contours.
        if (level < 0.0f && !config_.cmap)
            sp.dashes = dashPattern(LineStyle::Dashed, widthPx);
        std::vector<Point2D> tris;
        for (size_t i : idx) {
            Point2D seg[2] = {toPx(segments_[i]), toPx(segments_[i + 1])};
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
}

void TriContourPlot::contributeToAutoscale(Viewport& v) const {
    for (size_t i = 0; i < x_.size(); ++i) {
        v.x.min = std::min(v.x.min, x_[i]);
        v.x.max = std::max(v.x.max, x_[i]);
        v.y.min = std::min(v.y.min, y_[i]);
        v.y.max = std::max(v.y.max, y_[i]);
    }
}

} // namespace volcano::plot

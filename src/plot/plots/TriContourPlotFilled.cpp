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
// TriContourfPlot (tricontourf — filled bands)
// ═══════════════════════════════════════════════════════════════════════════

TriContourfPlot::TriContourfPlot(std::vector<float> x, std::vector<float> y,
                                 std::vector<float> z, TriContourConfig config)
    : x_(std::move(x)), y_(std::move(y)), z_(std::move(z)),
      config_(std::move(config)) {
    if (x_.size() != y_.size() || x_.size() != z_.size())
        throw std::invalid_argument("TriContourfPlot: x, y, z must have the same size");
    if (x_.size() < 3)
        throw std::invalid_argument("TriContourfPlot: need at least 3 points");
}

TriContourfPlot::TriContourfPlot(std::vector<float> x, std::vector<float> y,
                                 std::vector<Triangle> triangles,
                                 std::vector<float> z, TriContourConfig config)
    : x_(std::move(x)), y_(std::move(y)), z_(std::move(z)),
      config_(std::move(config)), tris_(std::move(triangles)) {
    if (x_.size() != y_.size() || x_.size() != z_.size())
        throw std::invalid_argument("TriContourfPlot: x, y, z must have the same size");
    if (x_.size() < 3)
        throw std::invalid_argument("TriContourfPlot: need at least 3 points");
}

Color TriContourfPlot::legendColor() const {
    const Colormap& cmap = config_.cmap ? *config_.cmap : defaultColormap();
    return cmap.sample(0.5f);
}

void TriContourfPlot::computeLevels() {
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
    levels_ = autoLevelsFilled(vmin, vmax, config_.numLevels);
}

void TriContourfPlot::marchingTrianglesFilled() {
    positions_.clear();
    colors_.clear();

    const Colormap& cmap = config_.cmap ? *config_.cmap : defaultColormap();
    float vmin = levels_.front();
    float vmax = levels_.back();
    float vspan = vmax - vmin;
    if (vspan <= 0.0f) vspan = 1.0f;

    // For each triangle, clip it against each level band and emit polygons.
    for (const auto& tri : tris_) {
        Point2D p0{x_[tri.a], y_[tri.a]};
        Point2D p1{x_[tri.b], y_[tri.b]};
        Point2D p2{x_[tri.c], y_[tri.c]};
        float z0 = z_[tri.a], z1 = z_[tri.b], z2 = z_[tri.c];

        if (std::isnan(z0) || std::isnan(z1) || std::isnan(z2)) continue;

        // For each band [levels[i], levels[i+1]], clip the triangle.
        for (size_t i = 0; i + 1 < levels_.size(); ++i) {
            float lo = levels_[i];
            float hi = levels_[i + 1];

            // Clip the triangle to the band [lo, hi] using Sutherland-Hodgman
            // against two half-planes: z >= lo and z <= hi.
            // Start with the full triangle.
            std::vector<Point2D> poly = {p0, p1, p2};
            std::vector<float> polyZ = {z0, z1, z2};

            // Clip: z >= lo
            {
                std::vector<Point2D> newPoly;
                std::vector<float> newZ;
                for (size_t j = 0; j < poly.size(); ++j) {
                    size_t k = (j + 1) % poly.size();
                    bool aj = polyZ[j] >= lo;
                    bool ak = polyZ[k] >= lo;
                    if (aj) {
                        newPoly.push_back(poly[j]);
                        newZ.push_back(polyZ[j]);
                    }
                    if (aj != ak) {
                        float t = (lo - polyZ[j]) / (polyZ[k] - polyZ[j]);
                        newPoly.push_back({
                            poly[j].x + t * (poly[k].x - poly[j].x),
                            poly[j].y + t * (poly[k].y - poly[j].y)
                        });
                        newZ.push_back(lo);
                    }
                }
                poly = newPoly;
                polyZ = newZ;
            }

            // Clip: z <= hi
            {
                std::vector<Point2D> newPoly;
                std::vector<float> newZ;
                for (size_t j = 0; j < poly.size(); ++j) {
                    size_t k = (j + 1) % poly.size();
                    bool aj = polyZ[j] <= hi;
                    bool ak = polyZ[k] <= hi;
                    if (aj) {
                        newPoly.push_back(poly[j]);
                        newZ.push_back(polyZ[j]);
                    }
                    if (aj != ak) {
                        float t = (hi - polyZ[j]) / (polyZ[k] - polyZ[j]);
                        newPoly.push_back({
                            poly[j].x + t * (poly[k].x - poly[j].x),
                            poly[j].y + t * (poly[k].y - poly[j].y)
                        });
                        newZ.push_back(hi);
                    }
                }
                poly = newPoly;
                polyZ = newZ;
            }

            if (poly.size() < 3) continue;

            // Color for this band.
            float mid = (lo + hi) * 0.5f;
            Color color = cmap.sample((mid - vmin) / vspan);

            // Tessellate polygon as a fan.
            for (size_t j = 1; j + 1 < poly.size(); ++j) {
                positions_.push_back(poly[0]);
                positions_.push_back(poly[j]);
                positions_.push_back(poly[j + 1]);
                for (int k = 0; k < 3; ++k) colors_.push_back(color);
            }
        }
    }
}

void TriContourfPlot::prepare(render::Renderer& r) {
    // Triangulate (unless an explicit triangulation was supplied).
    if (tris_.empty()) {
        std::vector<Point2D> pts(x_.size());
        for (size_t i = 0; i < x_.size(); ++i)
            pts[i] = {x_[i], y_[i]};
        tris_ = delaunay(pts);
    }

    computeLevels();
    gpuTess_ = r.gpu().supportsTriContourTessellate() &&
               render::OffloadConfig::allowGpu(
                   render::OffloadConfig::global().contours);
    if (!gpuTess_) marchingTrianglesFilled();

    if (!fillRenderer_) fillRenderer_ = r.gpu().createFillRenderer();
    if (!positions_.empty()) {
        fillRenderer_->upload(std::span{positions_}, std::span{colors_});
    }
    prepared_ = true;
}

void TriContourfPlot::draw(render::Cmd& cmd, render::Renderer& r,
                           const Axes& axes, Rect2D rect) {
    if (!prepared_) return;
    if (gpuTess_ &&
        axes.projection().kind == ProjectionKind::Rectilinear &&
        axes.xscale().kind == ScaleKind::Linear &&
        axes.yscale().kind == ScaleKind::Linear &&
        !tris_.empty() && levels_.size() >= 2) {
        const auto& vp = axes.viewport();
        const float kx = vp.x.span() > 0.0f
            ? float(rect.width) / vp.x.span() : 0.0f;
        const float ky = vp.y.span() > 0.0f
            ? float(rect.height) / vp.y.span() : 0.0f;
        if (kx != 0.0f && ky != 0.0f) {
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
            // Band colors sampled at band midpoints (mirrors
            // marchingTrianglesFilled); the shader gets one color per
            // band, nLevels - 1 bands.
            const Colormap& cmap = config_.cmap ? *config_.cmap
                                                : defaultColormap();
            const float vmin = levels_.front();
            const float vspan = std::max(1e-9f, levels_.back() - vmin);
            std::vector<Color> colors(levels_.size() - 1);
            for (size_t i = 0; i + 1 < levels_.size(); ++i) {
                const float mid = (levels_[i] + levels_[i + 1]) * 0.5f;
                colors[i] = cmap.sample((mid - vmin) / vspan);
            }
            if (r.gpu().triContourTessellate(
                    xyzPacked_, trisPacked_, levels_, colors,
                    float(rect.x) - vp.x.min * kx, kx,
                    float(rect.y) + float(rect.height) + vp.y.min * ky,
                    -ky, 0.0f, {}, 1, gpuSoup_, gpuCount_)) {
                r.gpu().spine().drawTrianglesGpuIndirect(
                    cmd, clipRectVk(rect, r.gpu().extent()),
                    r.gpu().extent(), gpuSoup_, 0, gpuCount_);
                return;
            }
        }
    }
    if (positions_.empty()) {
        marchingTrianglesFilled();
        if (!positions_.empty())
            fillRenderer_->upload(std::span{positions_},
                                  std::span{colors_});
    }
    if (positions_.empty()) return;
    Transform2D t = axes.transform();
    Rect2D vrect = clipRectVk(rect, r.gpu().extent());
    fillRenderer_->draw(cmd, vrect, t);
}

void TriContourfPlot::contributeToAutoscale(Viewport& v) const {
    for (size_t i = 0; i < x_.size(); ++i) {
        v.x.min = std::min(v.x.min, x_[i]);
        v.x.max = std::max(v.x.max, x_[i]);
        v.y.min = std::min(v.y.min, y_[i]);
        v.y.max = std::max(v.y.max, y_[i]);
        if (!std::isnan(z_[i])) {
            v.z.min = std::min(v.z.min, z_[i]);
            v.z.max = std::max(v.z.max, z_[i]);
        }
    }
}

} // namespace volcano::plot

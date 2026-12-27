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

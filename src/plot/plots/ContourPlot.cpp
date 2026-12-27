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

} // namespace volcano::plot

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

} // namespace volcano::plot

// volcano/plot/plots/ReferenceLinesEvent.cpp — EventPlot raster/vector
// emission. See ReferenceLines.cpp for the model.
#include "volcano/plot/plots/ReferenceLines.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "../VectorEmitHelpers.hpp"
#include "volcano/backend/Backend.hpp"
#include <algorithm>
#include <map>
#include <tuple>

namespace volcano::plot {

// ═══════════════════════════════════════════════════════════════════════════
// EventPlot
// ═══════════════════════════════════════════════════════════════════════════

void EventPlot::buildRows() {
    rowSegs_.assign(positions_.size(), {});
    rowColors_.assign(positions_.size(), color);
    rowWidths_.assign(positions_.size(), lineWidth);
    bool vert = orientation == "vertical";
    for (size_t i = 0; i < positions_.size(); ++i) {
        float off = i < lineoffsets.size() ? lineoffsets[i] : float(i);
        float half = (i < linelengths.size() ? linelengths[i] : 1.0f) * 0.5f;
        if (i < colors.size()) rowColors_[i] = colors[i];
        if (i < linewidths.size()) rowWidths_[i] = linewidths[i];
        auto& segs = rowSegs_[i];
        for (float p : positions_[i]) {
            if (vert) {
                segs.push_back({off - half, p});
                segs.push_back({off + half, p});
            } else {
                segs.push_back({p, off - half});
                segs.push_back({p, off + half});
            }
        }
    }
}

void EventPlot::prepare(render::Renderer& r) {
    buildRows();
    groups_.clear();
    const float kPtPx = (owner() ? owner()->dpi() : 72.0f) / 72.0f;
    // Rows sharing (color, width) concatenate into one buffer/upload.
    std::map<std::tuple<float, float, float, float, float>, size_t> gidx;
    std::vector<std::vector<Point2D>> gverts;
    std::vector<std::pair<Color, float>> gstyle;
    for (size_t i = 0; i < rowSegs_.size(); ++i) {
        if (rowSegs_[i].empty()) continue;
        auto key = std::tuple{rowColors_[i].r, rowColors_[i].g,
                              rowColors_[i].b, rowColors_[i].a,
                              rowWidths_[i]};
        auto [it, ins] = gidx.try_emplace(key, gverts.size());
        if (ins) {
            gverts.emplace_back();
            gstyle.emplace_back(rowColors_[i], rowWidths_[i]);
        }
        gverts[it->second].insert(gverts[it->second].end(),
                                  rowSegs_[i].begin(), rowSegs_[i].end());
    }
    for (size_t g = 0; g < gverts.size(); ++g) {
        auto sr = r.gpu().createLineSegmentRenderer();
        sr->upload(std::span{gverts[g]}, gstyle[g].first, gstyle[g].second * kPtPx);
        groups_.push_back({std::move(sr), uint32_t(gverts[g].size())});
    }
    prepared_ = true;
}

void EventPlot::draw(render::Cmd& cmd, render::Renderer& r,
                     const Axes& axes, Rect2D rect) {
    if (!prepared_) return;
    Transform2D t = axes.transform();
    Rect2D vrect = clipRectVk(rect, r.gpu().extent());
    for (auto& g : groups_)
        g.r->draw(cmd, vrect, t, g.count);
}

void EventPlot::emitVector(render::VectorCanvas& c, const Axes& axes,
                           Rect2D rect) {
    if (rowSegs_.empty()) buildRows();
    auto toPx = pxMapper(axes, rect);
    for (size_t i = 0; i < rowSegs_.size(); ++i) {
        render::VectorCanvas::Pen pen;
        pen.color = rowColors_[i];
        pen.width = rowWidths_[i] * axes.dpi() / 72.0f;
        for (size_t k = 0; k + 1 < rowSegs_[i].size(); k += 2) {
            Point2D seg[2] = {toPx(rowSegs_[i][k]), toPx(rowSegs_[i][k + 1])};
            c.polyline(seg, pen);
        }
    }
}

void EventPlot::contributeToAutoscale(Viewport& v) const {
    bool vert = orientation == "vertical";
    for (size_t i = 0; i < positions_.size(); ++i) {
        float off = i < lineoffsets.size() ? lineoffsets[i] : float(i);
        float half = (i < linelengths.size() ? linelengths[i] : 1.0f) * 0.5f;
        for (float p : positions_[i]) {
            if (vert) {
                v.x.min = std::min(v.x.min, off - half);
                v.x.max = std::max(v.x.max, off + half);
                v.y.min = std::min(v.y.min, p);
                v.y.max = std::max(v.y.max, p);
            } else {
                v.x.min = std::min(v.x.min, p);
                v.x.max = std::max(v.x.max, p);
                v.y.min = std::min(v.y.min, off - half);
                v.y.max = std::max(v.y.max, off + half);
            }
        }
    }
}

} // namespace volcano::plot

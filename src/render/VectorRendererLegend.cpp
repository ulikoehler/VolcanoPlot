// Split from VectorRenderer.cpp — see VectorRenderer.cpp for the pass order.
#include "volcano/render/VectorRenderer.hpp"
#include "volcano/plot/Annotation.hpp"
#include "volcano/plot/Colormap.hpp"
#include "volcano/plot/Normalize.hpp"
#include "volcano/plot/Stroke.hpp"
#include "TickLayout.hpp"
#include "RotatedText.hpp"
#include "VectorRendererInternal.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

namespace volcano::render {

// ─── legend ─────────────────────────────────────────────────────────────────


std::vector<VectorRenderer::LegendVecEntry>
VectorRenderer::collectVecLegendEntries(const plot::Axes& axes,
                                        const plot::LegendStyle* lgPtr,
                                        bool finalize) {
    const auto& lg = lgPtr ? *lgPtr : axes.style().legend;
    std::vector<LegendVecEntry> entries;
    if (lg.explicitHandles) {
        for (auto& h : *lg.explicitHandles)
            entries.push_back({h.label, h.color, h.marker, h.points,
                               h.edgeColor, h.lineWidthPt, h.markerShape,
                               h.line, h.markerSizePt, h.ops});
        return entries;
    }
    for (auto& plot : axes.plots()) {
        if (auto it = lg.handlerMap.find(std::type_index(typeid(*plot)));
            it != lg.handlerMap.end()) {
            for (auto& h : it->second(*plot, axes))
                entries.push_back(
                    {std::move(h.label), h.color, h.marker, h.points,
                     h.edgeColor, h.lineWidthPt, h.markerShape, h.line,
                     h.markerSizePt, std::move(h.ops)});
            continue;
        }
        for (auto& h : plot->legendEntries())
            entries.push_back(
                {std::move(h.label), h.color, h.marker, h.points,
                 h.edgeColor, h.lineWidthPt, h.markerShape, h.line,
                 h.markerSizePt, std::move(h.ops)});
    }
    if (finalize) {
        // mpl get_legend_handles_labels: drop empty/'_'-labels for
        // auto collection, then positional labels= + reverse.
        if (!lg.explicitHandles)
            std::erase_if(entries, [](const LegendVecEntry& e) {
                return e.label.empty() || e.label.front() == '_';
            });
        for (size_t i = 0; i < lg.explicitLabels.size() &&
                            i < entries.size(); ++i)
            entries[i].label = lg.explicitLabels[i];
        if (lg.reverse)
            std::ranges::reverse(entries);
    }
    return entries;
}

void VectorRenderer::emitLegend(const plot::Axes& axes, Rect2D rect,
                                VectorCanvas& c) {
    const auto& style = axes.style();
    const float figDpi = axes.figure()
        ? axes.figure()->dpi() : axes.style().dpi;
    const auto& lg = style.legend;
    if (!lg.visible) return;

    auto entries = collectVecLegendEntries(axes);
    if (entries.empty()) return;

    // loc + anchor resolution needs fontPx for borderaxespad.
    const float fontPx = lg.font.size * figDpi / 72.0f;

    struct LocAnchor { float fx, fy, bx, by; };
    auto parseLoc = [](std::string_view loc) -> LocAnchor {
        if (loc == "upper left" || loc == "2")   return {0, 1, 0, 1};
        if (loc == "lower left" || loc == "3")   return {0, 0, 0, 0};
        if (loc == "lower right" || loc == "4")  return {1, 0, 1, 0};
        if (loc == "center left" || loc == "6")  return {0, 0.5f, 0, 0.5f};
        if (loc == "right" || loc == "center right" || loc == "5" ||
            loc == "7")                        return {1, 0.5f, 1, 0.5f};
        if (loc == "lower center" || loc == "8") return {0.5f, 0, 0.5f, 0};
        if (loc == "upper center" || loc == "9") return {0.5f, 1, 0.5f, 1};
        if (loc == "center" || loc == "10")      return {0.5f, 0.5f, 0.5f, 0.5f};
        return {1, 1, 1, 1};
    };
    const auto la = parseLoc(lg.location);
    const bool hasAnchor = lg.anchorX >= 0.0f || lg.anchorY >= 0.0f;
    float afx = hasAnchor ? lg.anchorX : la.fx;
    float afy = hasAnchor ? lg.anchorY : la.fy;
    const bool sub = hasAnchor && lg.anchorW >= 0.0f && lg.anchorH >= 0.0f;
    float px, py, subW = -1.0f;
    if (hasAnchor && lg.anchorSpace == plot::CoordSystem::Figure) {
        if (sub) {
            px = (afx + la.fx * lg.anchorW) * extent_.width;
            py = (1.0f - afy - la.fy * lg.anchorH) * extent_.height;
            subW = lg.anchorW * extent_.width;
        } else {
            px = afx * extent_.width;
            py = (1.0f - afy) * extent_.height;
        }
    } else {
        if (sub) {
            px = rect.x + (afx + la.fx * lg.anchorW) * rect.width;
            py = rect.y + (1.0f - afy - la.fy * lg.anchorH) * rect.height;
            subW = lg.anchorW * rect.width;
        } else {
            px = rect.x + afx * rect.width;
            py = rect.y + (1.0f - afy) * rect.height;
        }
    }
    if (!hasAnchor) {
        const float m = lg.borderAxesPad * fontPx;
        if (la.bx > 0.5f) px -= m; else if (la.bx < 0.5f) px += m;
        if (la.by > 0.5f) py += m; else if (la.by < 0.5f) py -= m;
    }
    float forceW = -1.0f;
    if (lg.expand)
        forceW = subW >= 0.0f ? subW
            : float(rect.width) - 2.0f * lg.borderAxesPad * fontPx;
    emitLegendBox(c, entries, lg, style.textColor, {px, py},
                  la.bx, la.by, forceW, figDpi);
}

/// mpl fig.legend — figure-level legend anchored in figure space.
void VectorRenderer::emitFigureLegend(const plot::Figure& fig,
                                      VectorCanvas& c) {
    const auto& lg = fig.figureLegend();
    if (!lg.visible) return;

    std::vector<LegendVecEntry> entries;
    if (lg.explicitHandles) {
        for (auto& h : *lg.explicitHandles)
            entries.push_back({h.label, h.color, h.marker, h.points,
                               h.edgeColor, h.lineWidthPt, h.markerShape,
                               h.line, h.markerSizePt, h.ops});
    } else {
        for (const auto* p : fig.axesDrawOrder()) {
            if (!p->axes->visible()) continue;
            auto es = collectVecLegendEntries(*p->axes, &lg, false);
            entries.insert(entries.end(),
                           std::make_move_iterator(es.begin()),
                           std::make_move_iterator(es.end()));
        }
        for (size_t i = 0; i < lg.explicitLabels.size() &&
                            i < entries.size(); ++i)
            entries[i].label = lg.explicitLabels[i];
        if (lg.reverse)
            std::ranges::reverse(entries);
    }
    if (entries.empty()) return;

    struct LocAnchor { float fx, fy, bx, by; };
    auto parseLoc = [](std::string_view loc) -> LocAnchor {
        if (loc == "upper left" || loc == "2")   return {0, 1, 0, 1};
        if (loc == "lower left" || loc == "3")   return {0, 0, 0, 0};
        if (loc == "lower right" || loc == "4")  return {1, 0, 1, 0};
        if (loc == "center left" || loc == "6")  return {0, 0.5f, 0, 0.5f};
        if (loc == "right" || loc == "center right" || loc == "5" ||
            loc == "7")                        return {1, 0.5f, 1, 0.5f};
        if (loc == "lower center" || loc == "8") return {0.5f, 0, 0.5f, 0};
        if (loc == "upper center" || loc == "9") return {0.5f, 1, 0.5f, 1};
        if (loc == "center" || loc == "10")      return {0.5f, 0.5f, 0.5f, 0.5f};
        return {1, 1, 1, 1};
    };
    const auto la = parseLoc(lg.location);
    const bool hasAnchor = lg.anchorX >= 0.0f || lg.anchorY >= 0.0f;
    const float afx = hasAnchor ? lg.anchorX : la.fx;
    const float afy = hasAnchor ? lg.anchorY : la.fy;
    const bool sub = hasAnchor && lg.anchorW >= 0.0f && lg.anchorH >= 0.0f;
    Point2D anchor = sub
        ? Point2D{(afx + la.fx * lg.anchorW) * extent_.width,
                  (1.0f - afy - la.fy * lg.anchorH) * extent_.height}
        : Point2D{afx * extent_.width, (1.0f - afy) * extent_.height};
    const float forceW = lg.expand
        ? (sub ? lg.anchorW * extent_.width : extent_.width)
        : -1.0f;
    emitLegendBox(c, entries, lg, fig.style().textColor, anchor,
                  la.bx, la.by, forceW, fig.style().dpi);
}

} // namespace volcano::render

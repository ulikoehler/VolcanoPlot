#include "RendererInternal.hpp"
// volcano/render/Renderer.cpp
#include "volcano/render/Renderer.hpp"
#ifndef VOLCANO_WEB
#include "VulkanGpuServices.hpp"
#endif
#include "volcano/render/VectorRenderer.hpp"
#include "volcano/render/VectorWriters.hpp"
#ifndef VOLCANO_WEB
#include <volcano/encode/GpuPngEncoder.hpp>
#endif
#if !defined(VOLCANO_WEB) && defined(VOLCANO_GPU_ENCODE)
#include <volcano/encode/GpuVariantEncoder.hpp>
#endif
#include <volcano/encode/MovieWriter.hpp>
#include <volcano/plot/Animation.hpp>
#include <volcano/plot/Colormap.hpp>
#include <volcano/plot/Annotation.hpp>
#include <volcano/plot/Interaction.hpp>
#include <volcano/plot/Stroke.hpp>
#include <volcano/plot/Ticks.hpp>
#include <volcano/plot/Widgets.hpp>
#include <volcano/text/MathText.hpp>
#include "TickLayout.hpp"
#include "RotatedText.hpp"

#include <algorithm>
#include <cmath>
#include <future>
#include <limits>
#include <format>
#include <cstdlib>
#include <string>

namespace volcano::render {

/// Collect legend entries (label + color + marker) from an axes' plot
/// layers; a handler_map entry overrides the plot's own handle.
/// mpl handles= replaces collection; labels= overrides labels
/// positionally; legend.reverse flips the order.
/// Raw legend-entry gather for one axes under collection policy `lg`:
/// explicit handles snapshot, else per-plot handlerMap/legendEntries.
/// Label filtering, positional labels= and reverse are applied by the
/// caller (they operate on the concatenated entry list).
std::vector<Renderer::LegendEntry>
Renderer::gatherLegendEntries(const plot::Axes& axes,
                              const plot::LegendStyle& lg) {
    std::vector<Renderer::LegendEntry> entries;
    if (lg.explicitHandles) {
        for (auto& h : *lg.explicitHandles)
            entries.push_back(
                {h.label, h.color, h.marker, h.points, h.lineWidthPt,
                 h.edgeColor, h.markerShape, h.line, h.markerSizePt,
                 h.ops});
        return entries;
    }
    for (auto& plot : axes.plots()) {
        if (auto it = lg.handlerMap.find(std::type_index(typeid(*plot)));
            it != lg.handlerMap.end()) {
            for (auto& h : it->second(*plot, axes))
                entries.push_back({std::move(h.label), h.color, h.marker,
                                   h.points, h.lineWidthPt, h.edgeColor,
                                   h.markerShape, h.line, h.markerSizePt,
                                   std::move(h.ops)});
            continue;
        }
        for (auto& h : plot->legendEntries())
            entries.push_back({std::move(h.label), h.color, h.marker,
                               h.points, h.lineWidthPt, h.edgeColor,
                               h.markerShape, h.line, h.markerSizePt,
                               std::move(h.ops)});
    }
    return entries;
}

/// mpl get_legend_handles_labels tail: drop empty/'_'-labels (auto
/// collection only), apply labels= positionally, reverse.
void Renderer::finalizeLegendEntries(std::vector<Renderer::LegendEntry>& entries,
                                     const plot::LegendStyle& lg,
                                     bool explicitHs) {
    if (!explicitHs)
        std::erase_if(entries, [](const Renderer::LegendEntry& e) {
            return e.label.empty() || e.label.front() == '_';
        });
    for (size_t i = 0; i < lg.explicitLabels.size() && i < entries.size();
         ++i)
        entries[i].label = lg.explicitLabels[i];
    if (lg.reverse)
        std::ranges::reverse(entries);
}

std::vector<Renderer::LegendEntry>
Renderer::collectLegendEntries(const plot::Axes& axes) {
    const auto& lg = axes.style().legend;
    auto entries = gatherLegendEntries(axes, lg);
    finalizeLegendEntries(entries, lg, lg.explicitHandles.has_value());
    return entries;
}

/// Figure-legend variant: the figure legend's own handler_map /
/// handles= / labels= / reverse apply across every axes' artists
/// (mpl fig.legend does not consult the per-axes legend styles).
std::vector<Renderer::LegendEntry>
Renderer::collectFigureLegendEntries(const plot::Figure& fig) {
    const auto& lg = fig.figureLegend();
    std::vector<LegendEntry> entries;
    if (lg.explicitHandles) {
        for (auto& h : *lg.explicitHandles)
            entries.push_back(
                {h.label, h.color, h.marker, h.points, h.lineWidthPt,
                 h.edgeColor, h.markerShape, h.line, h.markerSizePt,
                 h.ops});
    } else {
        for (auto& p : fig.placements()) {
            if (!p.axes->visible()) continue;
            auto es = gatherLegendEntries(*p.axes, lg);
            entries.insert(entries.end(),
                           std::make_move_iterator(es.begin()),
                           std::make_move_iterator(es.end()));
        }
    }
    finalizeLegendEntries(entries, lg, lg.explicitHandles.has_value());
    return entries;
}

namespace {

/// mpl loc name/code → (anchor fraction, box-fraction corner).
struct LocAnchor { float fx, fy, bx, by; };
LocAnchor parseLegendLoc(std::string_view loc) {
    if (loc == "upper left" || loc == "2")   return {0, 1, 0, 1};
    if (loc == "lower left" || loc == "3")   return {0, 0, 0, 0};
    if (loc == "lower right" || loc == "4")  return {1, 0, 1, 0};
    if (loc == "center left" || loc == "6")  return {0, 0.5f, 0, 0.5f};
    if (loc == "right" || loc == "center right" || loc == "5" ||
        loc == "7")                        return {1, 0.5f, 1, 0.5f};
    if (loc == "lower center" || loc == "8") return {0.5f, 0, 0.5f, 0};
    if (loc == "upper center" || loc == "9") return {0.5f, 1, 0.5f, 1};
    if (loc == "center" || loc == "10")      return {0.5f, 0.5f, 0.5f, 0.5f};
    return {1, 1, 1, 1}; // "best"/"upper right"/"0"/"1"/unknown
}

} // namespace

/// Measure a legend box (mpl packing rules) — shared by drawLegend and
/// drawFigureLegend.
Renderer::LegendLayout
Renderer::measureLegend(const std::vector<LegendEntry>& entries,
                        const plot::LegendStyle& lg, float dpi) {
    LegendLayout L;
    L.dpi = dpi;
    // Font scale: same points→pixels mapping as the rest of the text
    // pipeline (16px atlas reference at 72dpi).
    L.scale = lg.font.size * dpi / (72.0f * 16.0f);
    L.fontPx = 16.0f * L.scale;
    // mpl legend.frameon draws a FancyBboxPatch with boxstyle pad=0 —
    // fancybox rounds the corners but adds NO padding (rounding_size
    // only affects the corner arcs). borderpad is the whole inset.
    L.pad = lg.borderPad * L.fontPx;
    L.handleW = lg.handleLength * L.fontPx;
    L.textGap = lg.handleTextPad * L.fontPx;
    L.colGap = lg.columnSpacing * L.fontPx;
    L.rowSep = lg.labelSpacing * L.fontPx;

    // mpl handle box: `height = handleheight*fontsize - descent` tall
    // above the text baseline, `descent` below it, where
    // descent = 0.35*fontsize*(handleheight - 0.7) (legend.py heuristic).
    L.hBelow = 0.35f * L.fontPx * (lg.handleHeight - 0.7f);
    L.hBoxH = lg.handleHeight * L.fontPx - L.hBelow;
    L.hAbove = L.hBoxH - L.hBelow;

    // Column split (matplotlib np.array_split into `cols` columns):
    // column sizes differ by at most one entry, extras going to the
    // FIRST columns — not a uniform `rows`-per-column fill.
    const int n = static_cast<int>(entries.size());
    if (lg.nrows > 0) {
        L.rows = lg.nrows;
        L.cols = (n + L.rows - 1) / L.rows;
    } else {
        L.cols = std::max(1, lg.ncols);
        L.rows = (n + L.cols - 1) / L.cols;
    }
    const int base = n / L.cols, rem = n % L.cols;
    L.colStart.resize(L.cols);
    L.colCount.resize(L.cols);
    {
        int at = 0;
        for (int c = 0; c < L.cols; ++c) {
            L.colStart[c] = at;
            L.colCount[c] = base + (c < rem ? 1 : 0);
            at += L.colCount[c];
        }
    }
    // mpl filter(len, ...): trailing empty columns (n < ncols) are
    // dropped entirely — they contribute no width.
    while (L.cols > 0 && L.colCount[L.cols - 1] == 0) --L.cols;
    L.colStart.resize(L.cols);
    L.colCount.resize(L.cols);
    if (L.cols == 0) { L.boxW = L.boxH = 0; return L; }

    // mpl packs legend rows with the text's OS/2 typo extents
    // (legend.py TextArea → Text.get_window_extent), not the hhea
    // line metrics measureText() reports. Multiline labels keep the
    // hhea path (typo extents only model a single line).
    const auto legendFace = richTextFace(lg.font).face;
    const auto [typoAsc, typoDesc] =
        gpu().text().fontTypoExtents(L.scale, legendFace);

    // Measure each label once (mpl TextArea extents drive packing).
    L.itemW.resize(n);
    L.itemAbove.resize(n);
    L.itemBelow.resize(n);
    for (int i = 0; i < n; ++i) {
        auto m = measureRichText(entries[i].label, L.scale);
        L.itemW[i] = m.width;
        if (entries[i].label.find('\n') == std::string_view::npos) {
            L.itemAbove[i] = std::max(typoAsc, L.hAbove);
            L.itemBelow[i] = std::max(typoDesc, L.hBelow);
        } else {
            L.itemAbove[i] = std::max(m.ascent, L.hAbove);
            L.itemBelow[i] = std::max(m.height - m.ascent, L.hBelow);
        }
    }

    // Per-column width = handle + text gap + widest label in the column.
    // Per-column height = sum of item extents + labelspacing seps (each
    // column is its own VPacker in mpl — rows need not align).
    L.colW.assign(L.cols, 0.0f);
    std::vector<float> colH(L.cols, 0.0f);
    for (int c = 0; c < L.cols; ++c) {
        float maxW = 0, h = 0;
        for (int r = 0; r < L.colCount[c]; ++r) {
            int idx = L.colStart[c] + r;
            maxW = std::max(maxW, L.itemW[idx]);
            h += L.itemAbove[idx] + L.itemBelow[idx] + (r ? L.rowSep : 0.0f);
        }
        L.colW[c] = L.handleW + L.textGap + maxW;
        colH[c] = h;
    }
    float contentW = 0;
    for (float w : L.colW) contentW += w;
    contentW += L.colGap * (L.cols - 1);
    const float contentH = *std::ranges::max_element(colH);

    // Title row (mpl packs the title TextArea + labelspacing sep above
    // the handle box). mpl's TextArea("") has a zero extent and drops
    // out of get_visible_children, so an empty title adds neither
    // height nor the sep — gate both on titleH > 0.
    float titleW = 0.0f;
    L.titleScale = lg.titleFont.size * dpi / (72.0f * 16.0f);
    if (!lg.title.empty()) {
        auto m = measureRichText(lg.title, L.titleScale);
        titleW = m.width;
        if (lg.title.find('\n') == std::string::npos) {
            const auto [ta, td] = gpu().text().fontTypoExtents(
                L.titleScale,
                richTextFace(lg.titleFont).face);
            L.titleH = ta + td;
            L.titleAscent = ta;
        } else {
            L.titleH = m.height;
            L.titleAscent = m.ascent;
        }
    }

    L.boxW = L.pad * 2 + std::max(contentW, titleW);
    L.boxH = L.pad * 2 + L.titleH +
             (L.titleH > 0.0f ? L.rowSep : 0.0f) + contentH;

    // mpl HPacker align="baseline": the first items' baselines align
    // across columns, so the tallest first item sets the shared line.
    for (int c = 0; c < L.cols; ++c)
        L.firstAbove = std::max(L.firstAbove, L.itemAbove[L.colStart[c]]);
    return L;
}

void Renderer::drawFigureLegend(render::Cmd& cmd,
                                const plot::Figure& fig) {
    const auto& lg = fig.figureLegend();
    if (!graphicsReady_ || !textReady_ || !lg.visible) return;

    auto entries = collectFigureLegendEntries(fig);
    if (entries.empty()) return;

    auto L = measureLegend(entries, lg, fig.style().dpi);
    auto ext = backend_.extent();

    // Figure-space anchor: loc resolves against the canvas edge, flush
    // to the corner like mpl's Figure.legend (no borderaxespad inset).
    LocAnchor la = parseLegendLoc(lg.location);
    const bool hasAnchor = lg.anchorX >= 0.0f || lg.anchorY >= 0.0f;
    const float afx = hasAnchor ? lg.anchorX : la.fx;
    const float afy = hasAnchor ? lg.anchorY : la.fy;
    const bool sub = hasAnchor && lg.anchorW >= 0.0f && lg.anchorH >= 0.0f;
    plot::Point2D anchor = sub
        ? plot::Point2D{(afx + la.fx * lg.anchorW) * float(ext.width),
                        (1.0f - afy - la.fy * lg.anchorH) *
                            float(ext.height)}
        : plot::Point2D{afx * float(ext.width),
                        (1.0f - afy) * float(ext.height)};
    anchor.x += lg.dragOffset.x;
    anchor.y += lg.dragOffset.y;

    const float forceW = lg.expand
        ? (sub ? lg.anchorW * float(ext.width) : float(ext.width))
        : -1.0f;
    paintLegendBox(cmd, entries, lg, L, fig.style().textColor,
                   anchor, la.bx, la.by, forceW);
}

void Renderer::drawLegend(render::Cmd& cmd, const plot::Axes& axes,
                          plot::Rect2D rect) {
    if (!graphicsReady_ || !textReady_) return;
    const auto& style = axes.style();
    const float figDpi = axes.figure()
        ? axes.figure()->dpi() : axes.style().dpi;
    const auto& lg = style.legend;
    if (!lg.visible) { axes.setLegendBox({}); return; }

    auto entries = collectLegendEntries(axes);
    if (entries.empty()) { axes.setLegendBox({}); return; }

    auto ext = backend_.extent();

    const float scale = lg.font.size * figDpi / (72.0f * 16.0f);
    const float fontPx = 16.0f * scale;
    auto L = measureLegend(entries, lg, figDpi);
    const float boxW = L.boxW, boxH = L.boxH;

    LocAnchor la = parseLegendLoc(lg.location);
    if (lg.location == "best" || lg.location == "0") {
        // matplotlib loc='best': evaluate the anchored candidates in
        // mpl's legend-code order and pick the one where the legend box
        // overlaps the least data.
        const LocAnchor cands[10] = {
            {1, 1, 1, 1},              // upper right
            {0, 1, 0, 1},              // upper left
            {0, 0, 0, 0},              // lower left
            {1, 0, 1, 0},              // lower right
            {1, 0.5f, 1, 0.5f},        // right
            {0, 0.5f, 0, 0.5f},        // center left
            {1, 0.5f, 1, 0.5f},        // center right
            {0.5f, 0, 0.5f, 0},        // lower center
            {0.5f, 1, 0.5f, 1},        // upper center
            {0.5f, 0.5f, 0.5f, 0.5f},  // center
        };
        const float fw = boxW / std::max(float(rect.width), 1.0f);
        const float fh = boxH / std::max(float(rect.height), 1.0f);
        const float padX = lg.borderAxesPad * fontPx /
                           std::max(float(rect.width), 1.0f);
        const float padY = lg.borderAxesPad * fontPx /
                           std::max(float(rect.height), 1.0f);
        float bestScore = std::numeric_limits<float>::infinity();
        for (const auto& c : cands) {
            float fx0 = c.fx - c.bx * fw;
            float fy0 = c.fy - c.by * fh;
            if (c.bx < 0.5f) fx0 += padX;
            else if (c.bx > 0.5f) fx0 -= padX;
            if (c.by < 0.5f) fy0 += padY;
            else if (c.by > 0.5f) fy0 -= padY;
            auto d0 = axes.fractionToData({fx0, fy0});
            auto d1 = axes.fractionToData({fx0 + fw, fy0 + fh});
            plot::Range xr{std::min(d0.x, d1.x), std::max(d0.x, d1.x)};
            plot::Range yr{std::min(d0.y, d1.y), std::max(d0.y, d1.y)};
            float score = 0.0f;
            for (const auto& plot : axes.plots())
                score += plot->occupancy(xr, yr);
            if (score < bestScore) { bestScore = score; la = c; }
            if (score == 0.0f) break;
        }
    }

    // Anchor pixel position: bbox_to_anchor (anchorSpace coords) when set,
    // else the loc's axes fraction. A 4-tuple anchor (anchorW/H >= 0)
    // defines a sub-box the loc point resolves inside (mpl).
    const bool hasAnchor = lg.anchorX >= 0.0f || lg.anchorY >= 0.0f;
    float afx = hasAnchor ? lg.anchorX : la.fx;
    float afy = hasAnchor ? lg.anchorY : la.fy;
    const bool sub = hasAnchor && lg.anchorW >= 0.0f && lg.anchorH >= 0.0f;
    float px, py, subW = -1.0f;
    if (hasAnchor && lg.anchorSpace == plot::CoordSystem::Figure) {
        if (sub) {
            px = (afx + la.fx * lg.anchorW) * ext.width;
            py = (1.0f - afy - la.fy * lg.anchorH) * ext.height;
            subW = lg.anchorW * ext.width;
        } else {
            px = afx * ext.width;
            py = (1.0f - afy) * ext.height;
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

    // Without an explicit anchor, inset the legend toward the axes
    // interior by borderaxespad (only for inside placements).
    if (!hasAnchor) {
        const float m = lg.borderAxesPad * fontPx;
        if (la.bx > 0.5f) px -= m;
        else if (la.bx < 0.5f) px += m;
        if (la.by > 0.5f) py += m;
        else if (la.by < 0.5f) py -= m;
    }

    // Drag offset (mpl draggable legend): pixel displacement applied
    // to the resolved anchor point.
    px += lg.dragOffset.x;
    py += lg.dragOffset.y;

    // mpl mode="expand": fill the anchor width (bbox width, else the
    // axes width minus borderaxespad margins).
    float forceW = -1.0f;
    if (lg.expand)
        forceW = subW >= 0.0f
            ? subW
            : float(rect.width) - 2.0f * lg.borderAxesPad * fontPx;

    const auto boxRect = paintLegendBox(cmd, entries, lg, L,
                                        style.textColor, {px, py},
                                        la.bx, la.by, forceW);
    axes.setLegendBox(boxRect);
}

} // namespace volcano::render

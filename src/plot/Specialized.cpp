// volcano/plot/Specialized.cpp — §15: TablePlot
#include "volcano/plot/Specialized.hpp"
#include "volcano/plot/Axes.hpp"
#include "volcano/plot/Colormap.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/primitives/SpineRenderer.hpp"
#include "volcano/text/TextRenderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "volcano/backend/Backend.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace volcano::plot {

// ═══ TablePlot ════════════════════════════════════════════════════════════

void TablePlot::draw(render::Cmd& cmd, render::Renderer& r,
                     const Axes&, Rect2D rect) {
    if (cellText.empty()) return;
    size_t rows = cellText.size() + (rowLabels.empty() ? 0 : 0);
    size_t cols = 0;
    for (const auto& row : cellText) cols = std::max(cols, row.size());
    bool hasRowLabels = !rowLabels.empty();
    bool hasColLabels = !colLabels.empty();
    size_t totalCols = cols + (hasRowLabels ? 1 : 0);
    size_t totalRows = cellText.size() + (hasColLabels ? 1 : 0);
    if (totalCols == 0 || totalRows == 0) return;
    rows = totalRows;

    float cellW = float(rect.width) / float(totalCols) * scaleX;
    float cellH = (heightFrac > 0
                       ? float(rect.height) * heightFrac / float(rows)
                       : std::min(float(rect.height) / float(rows),
                                  cellFontScale * 16.0f * 1.5f)) *
                  scaleY;
    float tableH = cellH * float(rows);
    // mpl loc='bottom' attaches the table's top edge to the bottom spine,
    // extending below the axes; 'top' extends above; 'center' overlays
    // the table centered in the axes. Y-down pixels.
    float y0 = (loc == "top") ? float(rect.y) - tableH
               : (loc == "center" || loc == "centre")
                   ? float(rect.y) + (float(rect.height) - tableH) * 0.5f
                   : float(rect.y) + float(rect.height);
    float x0 = float(rect.x);

    auto& spine = r.gpu().spine();
    auto& text = r.gpu().text();
    // The table may extend outside the axes rect — clip to the canvas.
    auto ext = r.gpu().extent();
    Rect2D clip{0, 0, ext.width, ext.height};

    auto cellRect = [&](size_t row, size_t col) {
        return plot::Rect2D{int32_t(x0 + float(col) * cellW),
                            int32_t(y0 + float(row) * cellH),
                            uint32_t(std::max(1.0f, cellW)),
                            uint32_t(std::max(1.0f, cellH))};
    };
    auto drawCell = [&](size_t row, size_t col, const std::string& str,
                        Color bg) {
        auto cr = cellRect(row, col);
        if (bg.a > 0)
            spine.drawFilledRect(cmd, clip, r.gpu().extent(), cr, bg);
        // Cell border.
        spine.drawRect(cmd, clip, r.gpu().extent(), cr, edgeColor, 1.0f);
        // Centered text — draw() takes the baseline origin, so place the
        // baseline at the cell's vertical center + (ascent - height/2).
        auto m = text.measureText(str, cellFontScale);
        float tx = float(cr.x) + (cellW - m.width) * 0.5f;
        float ty = float(cr.y) + (cellH - m.height) * 0.5f + m.ascent;
        text.draw(cmd, clip, str, tx, ty, textColor, cellFontScale);
    };

    for (size_t row = 0; row < rows; ++row) {
        for (size_t col = 0; col < totalCols; ++col) {
            bool labelCol = hasRowLabels && col == 0;
            bool labelRow = hasColLabels && row == 0;
            if (labelRow && labelCol) {
                drawCell(row, col, "", labelColor);
            } else if (labelRow) {
                size_t ci = col - (hasRowLabels ? 1 : 0);
                drawCell(row, col,
                         ci < colLabels.size() ? colLabels[ci] : "",
                         labelColor);
            } else if (labelCol) {
                size_t ri = row - (hasColLabels ? 1 : 0);
                drawCell(row, col,
                         ri < rowLabels.size() ? rowLabels[ri] : "",
                         labelColor);
            } else {
                size_t ri = row - (hasColLabels ? 1 : 0);
                size_t ci = col - (hasRowLabels ? 1 : 0);
                Color bg{0, 0, 0, 0};
                if (ri < cellColors.size() && ci < cellColors[ri].size())
                    bg = cellColors[ri][ci];
                std::string s = (ri < cellText.size() && ci < cellText[ri].size())
                                    ? cellText[ri][ci] : "";
                drawCell(row, col, s, bg);
            }
        }
    }
}

// ─── TablePlot::emitVector ────────────────────────────────────────────────
void TablePlot::emitVector(render::VectorCanvas& c, const Axes&,
                           Rect2D rect) {
    if (cellText.empty()) return;
    size_t cols = 0;
    for (const auto& row : cellText) cols = std::max(cols, row.size());
    bool hasRowLabels = !rowLabels.empty();
    bool hasColLabels = !colLabels.empty();
    size_t totalCols = cols + (hasRowLabels ? 1 : 0);
    size_t totalRows = cellText.size() + (hasColLabels ? 1 : 0);
    if (totalCols == 0 || totalRows == 0) return;

    float cellW = float(rect.width) / float(totalCols) * scaleX;
    float cellH = (heightFrac > 0
                       ? float(rect.height) * heightFrac / float(totalRows)
                       : std::min(float(rect.height) / float(totalRows),
                                  28.0f)) *
                  scaleY;
    float tableH = cellH * float(totalRows);
    float y0 = (loc == "top") ? float(rect.y) - tableH
               : (loc == "center" || loc == "centre")
                   ? float(rect.y) + (float(rect.height) - tableH) * 0.5f
                   : float(rect.y) + float(rect.height);
    float x0 = float(rect.x);
    const float sizePx = 16.0f * cellFontScale;

    auto emitCell = [&](size_t row, size_t col, const std::string& str,
                        Color bg) {
        float cx = x0 + float(col) * cellW, cy = y0 + float(row) * cellH;
        Point2D quad[4] = {{cx, cy}, {cx + cellW, cy},
                           {cx + cellW, cy + cellH}, {cx, cy + cellH}};
        if (bg.a > 0) c.polygon(std::span{quad}, bg);
        Point2D ring[5] = {quad[0], quad[1], quad[2], quad[3], quad[0]};
        render::VectorCanvas::Pen pen;
        pen.color = edgeColor; pen.width = 1.0f;
        c.polyline(std::span{ring}, pen);
        if (str.empty()) return;
        // Approximate glyph metrics (vector writers lack font metrics):
        // ~0.6em advance, baseline at ~70% of the cell height.
        float tw = 0.6f * sizePx * float(str.size());
        c.text({cx + (cellW - tw) * 0.5f, cy + cellH * 0.72f},
               str, sizePx, textColor);
    };

    for (size_t row = 0; row < totalRows; ++row) {
        for (size_t col = 0; col < totalCols; ++col) {
            bool labelCol = hasRowLabels && col == 0;
            bool labelRow = hasColLabels && row == 0;
            if (labelRow && labelCol) { emitCell(row, col, "", labelColor); continue; }
            if (labelRow) {
                size_t ci = col - (hasRowLabels ? 1 : 0);
                emitCell(row, col,
                         ci < colLabels.size() ? colLabels[ci] : "",
                         labelColor);
            } else if (labelCol) {
                size_t ri = row - (hasColLabels ? 1 : 0);
                emitCell(row, col,
                         ri < rowLabels.size() ? rowLabels[ri] : "",
                         labelColor);
            } else {
                size_t ri = row - (hasColLabels ? 1 : 0);
                size_t ci = col - (hasRowLabels ? 1 : 0);
                Color bg = Color::transparent();
                if (ri < cellColors.size() && ci < cellColors[ri].size())
                    bg = cellColors[ri][ci];
                emitCell(row, col,
                         ri < cellText.size() && ci < cellText[ri].size()
                             ? cellText[ri][ci] : "",
                         bg);
            }
        }
    }
}

} // namespace volcano::plot

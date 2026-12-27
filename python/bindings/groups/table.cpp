// table bindings — module registration (generated)
#include "../common.hpp"
#include "table_01.hpp"
#include "table_02.hpp"

namespace vpbind {

void register_table(py::module_& m) {
    // mpl matplotlib.table.Cell — (row, col) cell handle.
    auto cellRectPx = [](const PyCell& c)
        -> std::optional<std::array<float, 4>> {
        if (!c.table || !c.ax) return std::nullopt;
        const auto& t = *c.table;
        const auto rect = c.ax->rect;
        size_t cols = 0;
        for (const auto& row : t.cellText)
            cols = std::max(cols, row.size());
        const size_t totalCols =
            cols + (t.rowLabels.empty() ? 0 : 1);
        const size_t totalRows =
            t.cellText.size() + (t.colLabels.empty() ? 0 : 1);
        if (!totalCols || !totalRows) return std::nullopt;
        // Same geometry as TablePlot::draw (pixel space, y-down).
        const float cellW = float(rect.width) / float(totalCols) *
                            t.scaleX;
        const float cellH =
            (t.heightFrac > 0
                 ? float(rect.height) * t.heightFrac /
                       float(totalRows)
                 : std::min(float(rect.height) / float(totalRows),
                            t.cellFontScale * 16.0f * 1.5f)) *
            t.scaleY;
        const float tableH = cellH * float(totalRows);
        const float y0 = (t.loc == "top") ? float(rect.y) - tableH
                         : (t.loc == "center" || t.loc == "centre")
                             ? float(rect.y) +
                                   (float(rect.height) - tableH) * 0.5f
                             : float(rect.y) + float(rect.height);
        // mpl cell indices: row 0 = top data row; column labels sit
        // above (grid row -1), row labels left (grid col -1).
        const int grow =
            c.row + (t.colLabels.empty() ? 0 : 1);
        const int gcol =
            c.col + (t.rowLabels.empty() ? 0 : 1);
        if (grow < 0 || gcol < 0 || grow >= (int)totalRows ||
            gcol >= (int)totalCols)
            return std::nullopt;
        return std::array<float, 4>{float(rect.x) +
                                        float(gcol) * cellW,
                                    y0 + float(grow) * cellH, cellW,
                                    cellH};
    };
    auto cls_table_1 = py::class_<PyCell>(m, "Cell");
    table_001(cellRectPx, cls_table_1);
    auto cls_table_2 = py::class_<PyCustomCell, PyCell>(m, "CustomCell");
    // mpl matplotlib.table.CustomCell — Cell + visible_edges kwarg.
    table_002(cls_table_2);
    auto cls_table_3 = py::class_<PyCellText>(m, "_CellText");
    // mpl matplotlib.table.Cell's inner Text proxy — text props live
    // on the cell's "_textprops" dict so set_text_props persists.
    table_003(cls_table_3);
    auto cls_table_4 = py::class_<PyTable>(m, "Table");
    // mpl matplotlib.table.Table artist (ax.table result).
    table_004(cls_table_4);
    table_005(m);
}

} // namespace vpbind

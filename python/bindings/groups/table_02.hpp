// table bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void table_004(py::class_<PyTable>& cls_table_4) {
    cls_table_4.def("remove", [](PyTable& t) {
            if (t.owned) return;
            if (auto o = detachArtist(*t.owner, t.plot)) t.owned = std::move(o);
        });
    cls_table_4.def("get_visible",
             [](const PyTable& t) { return t.plot->visible; });
    cls_table_4.def("set_visible",
             [](PyTable& t, bool v) {
                 t.plot->visible = v; t.plot->touch();
             },
             py::arg("b"));
    cls_table_4.def_property_readonly("figure",
             [](const PyTable& t) { return t.owner; });
    cls_table_4.def_property_readonly("axes",
                               [](const PyTable& t) {
                                   return PyAxes{t.owner, t.ax};
                               });
        // mpl Table.__getitem__((row, col)) → Cell.
    cls_table_4.def("__getitem__",
             [](PyTable& t, std::pair<int, int> rc) {
                 auto* tp = dynamic_cast<plot::TablePlot*>(t.plot);
                 if (!tp)
                     throw py::key_error("cell out of range");
                 return PyCell{t.owner, t.ax, tp, rc.first,
                               rc.second};
             });
    cls_table_4.def("__contains__",
             [](PyTable& t, std::pair<int, int> rc) {
                 auto* tp = dynamic_cast<plot::TablePlot*>(t.plot);
                 if (!tp) return false;
                 const auto [r, c] = rc;
                 if (r == -1)
                     return c < (int)tp->colLabels.size();
                 if (c == -1)
                     return r < (int)tp->rowLabels.size();
                 return r >= 0 && r < (int)tp->cellText.size() &&
                        c >= 0 &&
                        c < (int)tp->cellText[size_t(r)].size();
             });
        // mpl Table.add_cell(row, col, *args, **kwargs) → Cell.
    cls_table_4.def("add_cell",
             [](PyTable& t, int row, int col,
                const py::args& args, const py::kwargs& kw) {
                 auto* tp = dynamic_cast<plot::TablePlot*>(t.plot);
                 if (!tp)
                     throw std::invalid_argument("not a table");
                 // Grow the text grid to cover (row, col).
                 if (row >= 0 && col >= 0) {
                     if (row >= (int)tp->cellText.size())
                         tp->cellText.resize(size_t(row) + 1);
                     auto& r = tp->cellText[size_t(row)];
                     if (col >= (int)r.size())
                         r.resize(size_t(col) + 1);
                 }
                 PyCell cell{t.owner, t.ax, tp, row, col};
                 if (args.size() >= 4)
                     cell.setCellText(
                         args[3].cast<std::string>());
                 if (kw.contains("text"))
                     cell.setCellText(
                         kw["text"].cast<std::string>());
                 if (kw.contains("facecolor")) {
                     const auto cc = parseColor(kw["facecolor"]);
                     cell.props_["facecolor"] = colorToPy(cc);
                     if (row >= 0 && col >= 0) {
                         if (row >= (int)tp->cellColors.size())
                             tp->cellColors.resize(size_t(row) + 1);
                         auto& r2 = tp->cellColors[size_t(row)];
                         if (col >= (int)r2.size())
                             r2.resize(size_t(col) + 1,
                                       plot::Color{1, 1, 1, 1});
                         r2[size_t(col)] = cc;
                     }
                 }
                 if (kw.contains("edgecolor")) {
                     const auto cc = parseColor(kw["edgecolor"]);
                     cell.props_["edgecolor"] = colorToPy(cc);
                     tp->edgeColor = cc;
                 }
                 if (kw.contains("loc"))
                     cell.props_["loc"] = kw["loc"];
                 t.ax->touch();
                 return cell;
             });
        // mpl Table.get_celld → {(row, col): Cell}.
    cls_table_4.def("get_celld",
             [](PyTable& t) {
                 py::dict out;
                 auto* tp = dynamic_cast<plot::TablePlot*>(t.plot);
                 if (!tp) return out;
                 for (size_t r = 0; r < tp->cellText.size(); ++r)
                     for (size_t c = 0; c < tp->cellText[r].size(); ++c)
                         out[py::make_tuple(int(r), int(c))] =
                             py::cast(PyCell{t.owner, t.ax, tp,
                                             int(r), int(c)});
                 for (size_t r = 0; r < tp->rowLabels.size(); ++r)
                     out[py::make_tuple(int(r), -1)] =
                         py::cast(PyCell{t.owner, t.ax, tp, int(r),
                                         -1});
                 for (size_t c = 0; c < tp->colLabels.size(); ++c)
                     out[py::make_tuple(-1, int(c))] =
                         py::cast(PyCell{t.owner, t.ax, tp, -1,
                                         int(c)});
                 return out;
             });
    cls_table_4.def("get_children",
             [](PyTable& t) {
                 // mpl Table.get_child_artists → the cell list.
                 py::list out;
                 auto* tp = dynamic_cast<plot::TablePlot*>(t.plot);
                 if (!tp) return out;
                 for (size_t r = 0; r < tp->cellText.size(); ++r)
                     for (size_t c = 0; c < tp->cellText[r].size();
                          ++c)
                         out.append(py::cast(PyCell{t.owner, t.ax, tp,
                                                    int(r), int(c)}));
                 return out;
             });
    cls_table_4.def("get_child_artists",
             [](PyTable& t) {
                 py::list out;
                 auto* tp = dynamic_cast<plot::TablePlot*>(t.plot);
                 if (!tp) return out;
                 for (size_t r = 0; r < tp->cellText.size(); ++r)
                     for (size_t c = 0; c < tp->cellText[r].size();
                          ++c)
                         out.append(py::cast(PyCell{t.owner, t.ax, tp,
                                                    int(r), int(c)}));
                 return out;
             });
        // mpl Table.scale(xscale, yscale).
    cls_table_4.def("scale",
             [](PyTable& t, float xs, float ys) {
                 auto* tp = dynamic_cast<plot::TablePlot*>(t.plot);
                 if (!tp) return;
                 tp->scaleX = xs; tp->scaleY = ys;
                 tp->touch();
             },
             py::arg("xscale"), py::arg("yscale"));
    cls_table_4.def("set_fontsize",
             [](PyTable& t, float size) {
                 auto* tp = dynamic_cast<plot::TablePlot*>(t.plot);
                 if (!tp) return;
                 // mpl FONTSIZE default 10 ↔ cellFontScale ≈ .85
                 // (16px base glyphs): scale ≈ size / 12.
                 tp->cellFontScale = size / 12.0f;
                 tp->touch();
             },
             py::arg("size"));
    cls_table_4.def("auto_set_font_size",
             [](PyTable& t, bool v) {
                 t.props_["auto_fontsize"] = py::bool_(v);
                 t.plot->touch();
             },
             py::arg("value"));
    cls_table_4.def("auto_set_column_width",
             [](PyTable& t, const py::object& cols) {
                 t.props_["auto_column_width"] = cols;
                 t.plot->touch();
             },
             py::arg("col"));
    cls_table_4.def("get_window_extent",
             [](PyTable& t, const py::object&) {
                 // mpl returns the table bbox in display px.
                 auto* tp = dynamic_cast<plot::TablePlot*>(t.plot);
                 if (!tp || !t.ax)
                     return py::cast(PyBbox{0, 0, 0, 0});
                 const auto rect = t.ax->rect;
                 size_t cols = 0;
                 for (const auto& row : tp->cellText)
                     cols = std::max(cols, row.size());
                 const size_t totalRows =
                     tp->cellText.size() +
                     (tp->colLabels.empty() ? 0 : 1);
                 const float cellH =
                     (tp->heightFrac > 0
                          ? float(rect.height) * tp->heightFrac /
                                float(totalRows)
                          : std::min(
                                float(rect.height) /
                                    float(totalRows),
                                tp->cellFontScale * 16.0f * 1.5f)) *
                     tp->scaleY;
                 const float tableH = cellH * float(totalRows);
                 const float y0 =
                     (tp->loc == "top") ? float(rect.y) - tableH
                     : (tp->loc == "center" || tp->loc == "centre")
                         ? float(rect.y) +
                               (float(rect.height) - tableH) * 0.5f
                         : float(rect.y) + float(rect.height);
                 return py::cast(PyBbox{
                     float(rect.x), y0,
                     float(rect.x) + float(rect.width) * tp->scaleX,
                     y0 + tableH});
             },
             py::arg("renderer") = py::none());
    cls_table_4.def("draw",
             [](PyTable& t, const py::object&) { t.plot->touch(); },
             py::arg("renderer") = py::none());
}

inline void table_005(py::module_& m) {
    // mpl matplotlib.table submodule.
    {
        auto tb = m.def_submodule("table");
        tb.attr("Table") = m.attr("Table");
        tb.attr("Cell") = m.attr("Cell");
        tb.attr("CustomCell") = m.attr("CustomCell");
        // `vp.table(...)` keeps working as the pyplot forward.
        py::exec(R"PY(
import types as _vp_tb_types
class _CallableTableModule(_vp_tb_types.ModuleType):
    def __call__(self, ax=None, **kw):
        import volcanoplot as _vp
        if ax is None:
            ax = _vp.gca()
        return ax.table(**kw)
del _vp_tb_types
)PY", m.attr("__dict__"));
        tb.attr("__class__") = m.attr("_CallableTableModule");
    }
}

} // namespace vpbind

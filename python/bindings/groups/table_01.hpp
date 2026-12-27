// table bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void table_001(auto&& cellRectPx, py::class_<PyCell>& cls_table_1) {
    cls_table_1.def(py::init([](const py::object& xy, float width,
                         float height, const py::object& edgecolor,
                         const py::object& facecolor, bool fill,
                         const std::string& text,
                         const std::string& loc,
                         const py::object& fontproperties,
                         const py::object& visibleEdges) {
                 PyCell c;
                 c.text = text;
                 if (!xy.is_none()) {
                     auto p = xy.cast<std::pair<float, float>>();
                     c.props_["xy"] = py::make_tuple(p.first, p.second);
                 }
                 c.props_["width"] = py::float_(width);
                 c.props_["height"] = py::float_(height);
                 c.props_["loc"] = py::str(loc);
                 c.props_["visible_edges"] =
                     visibleEdges.is_none() ? py::str("closed")
                     : visibleEdges;
                 if (!facecolor.is_none())
                     c.props_["facecolor"] = colorToPy(
                         parseColor(facecolor));
                 if (!edgecolor.is_none())
                     c.props_["edgecolor"] = colorToPy(
                         parseColor(edgecolor));
                 c.props_["fill"] = py::bool_(fill);
                 return c;
             }),
             py::arg("xy"), py::arg("width"), py::arg("height"),
             py::arg("edgecolor") = py::none(),
             py::arg("facecolor") = py::none(), py::arg("fill") = true,
             py::arg("text") = "", py::arg("loc") = "right",
             py::arg("fontproperties") = py::none(),
             py::arg("visible_edges") = py::none());
        // mpl Cell.get_text → the cell's Text artist.
    cls_table_1.def("get_text",
             [](PyCell& c) { return PyCellText{c, {}}; });
    cls_table_1.def("set_text_props",
             [](PyCell& c, const py::kwargs& kw) {
                 py::dict tp;
                 if (c.props_.contains("_textprops"))
                     tp = c.props_["_textprops"].cast<py::dict>();
                 for (auto [k, v] : kw)
                     tp[py::str(k).cast<std::string>().c_str()] =
                         py::reinterpret_borrow<py::object>(v);
                 c.props_["_textprops"] = tp;
                 c.touch();
             });
        // mpl Cell face/edge colors.
    cls_table_1.def("get_facecolor",
             [](const PyCell& c) {
                 if (c.props_.contains("facecolor"))
                     return c.props_["facecolor"].cast<py::tuple>();
                 if (c.table && c.row >= 0 && c.col >= 0 &&
                     c.row < (int)c.table->cellColors.size() &&
                     c.col <
                         (int)c.table->cellColors[size_t(c.row)].size())
                     return colorToPy(
                         c.table->cellColors[size_t(c.row)]
                                            [size_t(c.col)]);
                 if (c.table && (c.row == -1 || c.col == -1))
                     return colorToPy(c.table->labelColor);
                 return colorToPy(plot::Color{1, 1, 1, 1});
             });
    cls_table_1.def("set_facecolor",
             [](PyCell& c, const py::object& col) {
                 const auto cc = parseColor(col);
                 if (c.table && c.row >= 0 && c.col >= 0) {
                     if (c.row >= (int)c.table->cellColors.size())
                         c.table->cellColors.resize(size_t(c.row) + 1);
                     auto& row = c.table->cellColors[size_t(c.row)];
                     if (c.col >= (int)row.size()) {
                         const auto ncols =
                             c.table->cellText.empty()
                                 ? size_t(c.col) + 1
                                 : c.table->cellText[0].size();
                         row.resize(std::max(ncols, size_t(c.col) + 1),
                                    plot::Color{1, 1, 1, 1});
                     }
                     row[size_t(c.col)] = cc;
                     c.table->touch();
                 }
                 c.props_["facecolor"] = colorToPy(cc);
             },
             py::arg("color"));
    cls_table_1.def("get_edgecolor",
             [](const PyCell& c) {
                 if (c.props_.contains("edgecolor"))
                     return c.props_["edgecolor"].cast<py::tuple>();
                 return colorToPy(c.table ? c.table->edgeColor
                                          : plot::Color{0, 0, 0, 1});
             });
    cls_table_1.def("set_edgecolor",
             [](PyCell& c, const py::object& col) {
                 const auto cc = parseColor(col);
                 if (c.table) {
                     c.table->edgeColor = cc;
                     c.table->touch();
                 }
                 c.props_["edgecolor"] = colorToPy(cc);
             },
             py::arg("color"));
    cls_table_1.def("set_linewidth",
             [](PyCell& c, float w) {
                 c.props_["linewidth"] = py::float_(w);
                 c.touch();
             },
             py::arg("w"));
    cls_table_1.def("get_linewidth",
             [](const PyCell& c) -> py::object {
                 return c.props_.contains("linewidth")
                            ? c.props_["linewidth"]
                            : py::object(py::float_(0.8));
             });
        // mpl Cell.visible_edges ('closed'|'open'|'horizontal'|
        // 'vertical'|BTLR subset).
    cls_table_1.def_property("visible_edges",
                      [](const PyCell& c) -> py::object {
                          return c.props_.contains("visible_edges")
                                     ? c.props_["visible_edges"]
                                     : py::object(py::str("closed"));
                      },
                      [](PyCell& c, const py::object& v) {
                          c.props_["visible_edges"] = v;
                          c.touch();
                      });
    cls_table_1.def("get_visible",
             [](const PyCell& c) {
                 return !c.props_.contains("visible") ||
                        c.props_["visible"].cast<bool>();
             });
    cls_table_1.def("set_visible",
             [](PyCell& c, bool v) {
                 c.props_["visible"] = py::bool_(v);
                 c.touch();
             },
             py::arg("b"));
    cls_table_1.def("auto_set_font_size",
             [](PyCell& c, const py::object&) {
                 // mpl returns bool: True when the font was shrunk to
                 // fit the cell.
                 return c.table ? true : false;
             },
             py::arg("renderer") = py::none());
    cls_table_1.def_property_readonly("fontsize",
                               [](const PyCell& c) {
                                   return c.props_.contains("fontsize")
                                              ? c.props_["fontsize"]
                                                  .cast<float>()
                                              : (c.table
                                                     ? c.table
                                                           ->cellFontScale *
                                                       12.0f
                                                     : 10.0f);
                               });
    cls_table_1.def("required_fontsize",
             [](const PyCell&, const py::object&) { return 10.0f; },
             py::arg("renderer") = py::none());
    cls_table_1.def("get_window_extent",
             [&](const PyCell& c, const py::object&) {
                 if (auto r = cellRectPx(c)) {
                     const auto& a = *r;
                     return py::cast(
                         PyBbox{a[0], a[1], a[0] + a[2], a[1] + a[3]});
                 }
                 return py::cast(PyBbox{0, 0, 0, 0});
             },
             py::arg("renderer") = py::none());
    cls_table_1.def("get_path",
             [](const PyCell& c) {
                 // mpl returns the cell's unit rect path.
                 return py::cast(plot::Path::unitRectangle());
             });
    cls_table_1.def_property_readonly("xy",
                               [](const PyCell& c) -> py::object {
                                   if (c.props_.contains("xy"))
                                       return c.props_["xy"];
                                   return py::make_tuple(0.0f, 0.0f);
                               });
    cls_table_1.def("get_figure",
             [](const PyCell& c) -> py::object {
                 return c.owner ? py::cast(c.owner) : py::none();
             });
    cls_table_1.def("get_axes",
             [](const PyCell& c) -> py::object {
                 return c.ax ? py::cast(PyAxes{c.owner, c.ax})
                             : py::none();
             });
}

inline void table_002(py::class_<PyCustomCell, PyCell>& cls_table_2) {
    cls_table_2.def(py::init([](const py::object& xy, float width,
                         float height, const py::object& edgecolor,
                         const py::object& facecolor, bool fill,
                         const std::string& text,
                         const std::string& loc,
                         const py::object& fontproperties,
                         const py::object& visibleEdges) {
                 PyCustomCell c;
                 c.text = text;
                 c.props_["width"] = py::float_(width);
                 c.props_["height"] = py::float_(height);
                 c.props_["loc"] = py::str(loc);
                 c.props_["visible_edges"] =
                     visibleEdges.is_none() ? py::str("closed")
                     : visibleEdges;
                 if (!facecolor.is_none())
                     c.props_["facecolor"] =
                         colorToPy(parseColor(facecolor));
                 if (!edgecolor.is_none())
                     c.props_["edgecolor"] =
                         colorToPy(parseColor(edgecolor));
                 return c;
             }),
             py::arg("xy"), py::arg("width"), py::arg("height"),
             py::arg("edgecolor") = py::none(),
             py::arg("facecolor") = py::none(), py::arg("fill") = true,
             py::arg("text") = "", py::arg("loc") = "right",
             py::arg("fontproperties") = py::none(),
             py::arg("visible_edges") = py::none());
}

inline void table_003(py::class_<PyCellText>& cls_table_3) {
    cls_table_3.def("get_text",
             [](const PyCellText& t) { return t.cell.cellText(); });
    cls_table_3.def("set_text",
             [](PyCellText& t, const std::string& s) {
                 t.cell.setCellText(s);
             },
             py::arg("s"));
    cls_table_3.def("get_fontsize",
             [](const PyCellText& t) {
                 if (t.cell.props_.contains("_textprops")) {
                     auto tp =
                         t.cell.props_["_textprops"].cast<py::dict>();
                     if (tp.contains("fontsize"))
                         return tp["fontsize"].cast<float>();
                     if (tp.contains("size"))
                         return tp["size"].cast<float>();
                 }
                 return 10.0f;
             });
    cls_table_3.def("set_fontsize",
             [](PyCellText& t, float s) {
                 py::dict tp;
                 if (t.cell.props_.contains("_textprops"))
                     tp = t.cell.props_["_textprops"]
                              .cast<py::dict>();
                 tp["fontsize"] = py::float_(s);
                 t.cell.props_["_textprops"] = tp;
                 t.cell.touch();
             },
             py::arg("s"));
    cls_table_3.def("get_color",
             [](const PyCellText& t) -> py::object {
                 if (t.cell.props_.contains("_textprops")) {
                     auto tp =
                         t.cell.props_["_textprops"].cast<py::dict>();
                     if (tp.contains("color"))
                         return py::reinterpret_borrow<py::object>(
                             tp["color"]);
                 }
                 return py::none();
             });
    cls_table_3.def("set_color",
             [](PyCellText& t, const py::object& c) {
                 py::dict tp;
                 if (t.cell.props_.contains("_textprops"))
                     tp = t.cell.props_["_textprops"]
                              .cast<py::dict>();
                 tp["color"] = c;
                 t.cell.props_["_textprops"] = tp;
                 t.cell.touch();
             },
             py::arg("c"));
    cls_table_3.def("set",
             [](PyCellText& t, const py::kwargs& kw) {
                 py::dict tp;
                 if (t.cell.props_.contains("_textprops"))
                     tp = t.cell.props_["_textprops"]
                              .cast<py::dict>();
                 for (auto [k, v] : kw)
                     tp[py::str(k).cast<std::string>().c_str()] =
                         py::reinterpret_borrow<py::object>(v);
                 t.cell.props_["_textprops"] = tp;
                 t.cell.touch();
             });
}

} // namespace vpbind

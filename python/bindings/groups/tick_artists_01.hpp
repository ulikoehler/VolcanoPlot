// tick_artists bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void tick_artists_001(py::class_<PyTickLabel>& cls_tick_artists_1, py::module_& m, auto&& tickLabelSetText) {
    cls_tick_artists_1.def("get_text",
             [](const PyTickLabel& t) { return tickLabelText(t); });
    cls_tick_artists_1.def("set_text", tickLabelSetText);
    cls_tick_artists_1.def("set_label", tickLabelSetText); // mpl Text.set_label alias
    cls_tick_artists_1.def("get_position",
             [](const PyTickLabel& t) {
                 // mpl label position: (loc, axis-frac 0) for x,
                 // (0, loc) for y — the label sits at the near side.
                 return t.isX ? std::make_tuple(t.loc, 0.0f)
                              : std::make_tuple(0.0f, t.loc);
             });
    cls_tick_artists_1.def("set_rotation",
             [](PyTickLabel& t, const py::object& r) {
                 auto& fp = t.index < 0 ? t.as().labelFont
                                        : t.as().tickFont;
                 fp.rotation = rotationDeg(r) * float(M_PI) / 180.0f;
                 t.touch();
             });
    cls_tick_artists_1.def("get_rotation",
             [](const PyTickLabel& t) {
                 const auto& fp = t.index < 0 ? t.as().labelFont
                                              : t.as().tickFont;
                 return fp.rotation * 180.0f / float(M_PI);
             });
    cls_tick_artists_1.def("set_rotation_mode",
             [](PyTickLabel& t, const std::string& m) {
                 if (t.index >= 0) t.tc().labelRotationMode = m;
                 t.touch();
             });
    cls_tick_artists_1.def("get_rotation_mode",
             [](const PyTickLabel& t) {
                 return t.index >= 0 ? t.tc().labelRotationMode
                                     : std::string("default");
             });
    cls_tick_artists_1.def("set_fontsize",
             [](PyTickLabel& t, const py::object& v) {
                 float s = fontSizePt(v);
                 (t.index < 0 ? t.as().labelFont : t.as().tickFont).size =
                     s;
                 t.touch();
             });
    cls_tick_artists_1.def("get_fontsize",
             [](const PyTickLabel& t) {
                 return (t.index < 0 ? t.as().labelFont : t.as().tickFont)
                     .size;
             });
    cls_tick_artists_1.def("set_fontfamily",
             [](PyTickLabel& t, const std::string& f) {
                 (t.index < 0 ? t.as().labelFont : t.as().tickFont)
                     .family = f;
                 t.touch();
             });
    cls_tick_artists_1.def("get_fontfamily",
             [](const PyTickLabel& t) {
                 return std::vector<std::string>{
                     (t.index < 0 ? t.as().labelFont : t.as().tickFont)
                         .family};
             });
    cls_tick_artists_1.def("set_fontstyle",
             [](PyTickLabel& t, const std::string& s) {
                 (t.index < 0 ? t.as().labelFont : t.as().tickFont).style =
                     s;
                 t.touch();
             });
    cls_tick_artists_1.def("get_fontstyle",
             [](const PyTickLabel& t) {
                 return (t.index < 0 ? t.as().labelFont : t.as().tickFont)
                     .style;
             });
    cls_tick_artists_1.def("set_fontvariant",
             [](PyTickLabel& t, const std::string& s) {
                 (t.index < 0 ? t.as().labelFont : t.as().tickFont)
                     .variant = s;
                 t.touch();
             });
    cls_tick_artists_1.def("get_fontvariant",
             [](const PyTickLabel& t) {
                 return (t.index < 0 ? t.as().labelFont : t.as().tickFont)
                     .variant;
             });
    cls_tick_artists_1.def("set_fontstretch",
             [](PyTickLabel& t, const std::string& s) {
                 (t.index < 0 ? t.as().labelFont : t.as().tickFont)
                     .stretch = s;
                 t.touch();
             });
    cls_tick_artists_1.def("get_fontstretch",
             [](const PyTickLabel& t) {
                 return (t.index < 0 ? t.as().labelFont : t.as().tickFont)
                     .stretch;
             });
    cls_tick_artists_1.def("set_fontproperties",
             [](PyTickLabel& t, const py::object& fp) {
                 applyFontPropertiesArg(
                     t.index < 0 ? t.as().labelFont : t.as().tickFont,
                     fp);
                 t.touch();
             },
             py::arg("fontproperties"));
    cls_tick_artists_1.def("get_fontweight",
             [](const PyTickLabel& t) {
                 return (t.index < 0 ? t.as().labelFont : t.as().tickFont)
                     .weight;
             });
    cls_tick_artists_1.def("set_fontweight",
             [](PyTickLabel& t, const py::object& w) {
                 auto& fp =
                     t.index < 0 ? t.as().labelFont : t.as().tickFont;
                 fp.weight = fontWeightName(w);
                 t.touch();
             });
    cls_tick_artists_1.def("set_color",
             [](PyTickLabel& t, const py::object& c) {
                 if (t.index < 0) t.as().labelColor = parseColor(c);
                 else t.tc().labelColor = parseColor(c);
                 t.touch();
             });
    cls_tick_artists_1.def("get_color",
             [](const PyTickLabel& t) {
                 plot::Color c =
                     t.index < 0
                         ? t.as().labelColor
                         : t.tc().labelColor.value_or(t.as().color);
                 return colorToPy(c);
             });
    cls_tick_artists_1.def("set_ha",
             [](PyTickLabel& t, const std::string& h) {
                 (t.index < 0 ? t.as().labelFont : t.as().tickFont)
                     .halign = parseHAlign(h);
                 t.touch();
             });
    cls_tick_artists_1.def("set_horizontalalignment",
             [](PyTickLabel& t, const std::string& h) {
                 (t.index < 0 ? t.as().labelFont : t.as().tickFont)
                     .halign = parseHAlign(h);
                 t.touch();
             });
    cls_tick_artists_1.def("set_va",
             [](PyTickLabel& t, const std::string& v) {
                 (t.index < 0 ? t.as().labelFont : t.as().tickFont)
                     .valign = parseVAlign(v);
                 t.touch();
             });
    cls_tick_artists_1.def("set_verticalalignment",
             [](PyTickLabel& t, const std::string& v) {
                 (t.index < 0 ? t.as().labelFont : t.as().tickFont)
                     .valign = parseVAlign(v);
                 t.touch();
             });
    cls_tick_artists_1.def("set_visible",
             [](PyTickLabel& t, bool v) {
                 if (t.index < 0) {
                     t.as().visible = v;
                 } else {
                     auto& hidden = t.minor ? t.tc().hiddenMinorLabels
                                            : t.tc().hiddenLabels;
                     if (v) hidden.erase(t.index);
                     else hidden.insert(t.index);
                 }
                 t.touch();
             });
    cls_tick_artists_1.def("get_visible",
             [](const PyTickLabel& t) {
                 if (t.index < 0) return t.as().visible;
                 const auto& hidden = t.minor ? t.tc().hiddenMinorLabels
                                              : t.tc().hiddenLabels;
                 if (hidden.contains(t.index)) return false;
                 // tick_params(labelbottom/labelleft=False) turns off the
                 // whole label side (mpl sets the label visibility).
                 const auto& furn =
                     t.isX ? t.ax->xFurniture() : t.ax->yFurniture();
                 return furn.labelsNear || furn.labelsFar;
             });
    cls_tick_artists_1.def("get_figure", [](const PyTickLabel& t) { return t.owner; });
    cls_tick_artists_1.def_property_readonly("figure",
                               [](const PyTickLabel& t) { return t.owner; });
    cls_tick_artists_1.def_property_readonly("axes",
                               [](const PyTickLabel& t) {
                                   return PyAxes{t.owner, t.ax, nullptr};
                               });
}

inline void tick_artists_002(py::class_<PyTickLine>& cls_tick_artists_2) {
    cls_tick_artists_2.def("get_xdata",
             [](const PyTickLine& l) {
                 const auto& v = l.ax->viewport().y;
                 return l.isX
                            ? std::vector<float>{l.loc, l.loc}
                            : std::vector<float>{v.min, v.max};
             });
    cls_tick_artists_2.def("get_ydata",
             [](const PyTickLine& l) {
                 const auto& v = l.ax->viewport().x;
                 return l.isX
                            ? std::vector<float>{v.min, v.max}
                            : std::vector<float>{l.loc, l.loc};
             });
    cls_tick_artists_2.def("get_loc", [](const PyTickLine& l) { return l.loc; });
    cls_tick_artists_2.def("get_visible", [](const PyTickLine&) { return true; });
    cls_tick_artists_2.def("get_figure", [](const PyTickLine& l) { return l.owner; });
}

inline void tick_artists_003(py::class_<PyTick>& cls_tick_artists_3, auto&& tickLabelSetText) {
    cls_tick_artists_3.def("get_loc", [](const PyTick& t) { return t.loc; });
    cls_tick_artists_3.def("get_label",
             [](const PyTick& t) {
                 return tickLabelText(PyTickLabel{t.owner, t.ax, t.isX,
                                                  t.minor, t.index,
                                                  t.loc});
             });
    cls_tick_artists_3.def_property_readonly("label",
                               [](const PyTick& t) {
                                   return PyTickLabel{t.owner, t.ax,
                                                      t.isX, t.minor,
                                                      t.index, t.loc};
                               });
    cls_tick_artists_3.def_property_readonly("label1",
                               [](const PyTick& t) {
                                   return PyTickLabel{t.owner, t.ax,
                                                      t.isX, t.minor,
                                                      t.index, t.loc};
                               });
    cls_tick_artists_3.def_property_readonly("label2",
                               [](const PyTick& t) {
                                   return PyTickLabel{t.owner, t.ax,
                                                      t.isX, t.minor,
                                                      t.index, t.loc};
                               });
    cls_tick_artists_3.def_property_readonly("tick1line",
                               [](const PyTick& t) {
                                   return PyTickLine{t.owner, t.ax, t.isX,
                                                     t.minor, false,
                                                     t.loc};
                               });
    cls_tick_artists_3.def_property_readonly("tick2line",
                               [](const PyTick& t) {
                                   return PyTickLine{t.owner, t.ax, t.isX,
                                                     t.minor, false,
                                                     t.loc};
                               });
    cls_tick_artists_3.def_property_readonly("gridline",
                               [](const PyTick& t) {
                                   return PyTickLine{t.owner, t.ax, t.isX,
                                                     t.minor, true,
                                                     t.loc};
                               });
        // mpl Tick.axes / figure.
    cls_tick_artists_3.def_property_readonly("axes",
                               [](const PyTick& t) {
                                   return PyAxes{t.owner, t.ax};
                               });
    cls_tick_artists_3.def("get_axes",
             [](const PyTick& t) { return PyAxes{t.owner, t.ax}; });
    cls_tick_artists_3.def_property_readonly("figure",
                               [](const PyTick& t) {
                                   return py::cast(t.owner);
                               });
        // mpl Tick.get_tickdir — direction string from the axis style.
    cls_tick_artists_3.def("get_tickdir",
             [](const PyTick& t) {
                 return (t.isX ? t.ax->style().xAxis.ticks
                               : t.ax->style().yAxis.ticks).direction;
             });
        // mpl Tick.get_pad / set_pad — tick-label pad in points.
    cls_tick_artists_3.def("get_pad",
             [](const PyTick& t) {
                 const auto& c = t.isX ? t.ax->style().xAxis.ticks
                                       : t.ax->style().yAxis.ticks;
                 return t.minor ? c.minorPad : c.majorPad;
             });
    cls_tick_artists_3.def("set_pad",
             [](PyTick& t, float val) {
                 auto& c = t.isX ? t.ax->style().xAxis.ticks
                                 : t.ax->style().yAxis.ticks;
                 (t.minor ? c.minorPad : c.majorPad) = val;
                 t.ax->touch();
             },
             py::arg("val"));
        // mpl Tick.get_tick_padding — length of the tick outside the
        // Axes: size * {in: 0, inout: 0.5, out: 1.0}[tickdir].
    cls_tick_artists_3.def("get_tick_padding",
             [](const PyTick& t) {
                 const auto& c = t.isX ? t.ax->style().xAxis.ticks
                                       : t.ax->style().yAxis.ticks;
                 const float size = t.minor ? c.minorSize : c.majorSize;
                 const float f = c.direction == "in"    ? 0.0f
                                 : c.direction == "inout" ? 0.5f
                                                          : 1.0f;
                 return size * f;
             });
        // mpl Tick.get_view_interval / get_data_interval.
    cls_tick_artists_3.def("get_view_interval",
             [](const PyTick& t) {
                 const auto r =
                     t.isX ? t.ax->xlim() : t.ax->ylim();
                 return std::pair<float, float>{r.min, r.max};
             });
    cls_tick_artists_3.def("get_data_interval",
             [](const PyTick& t) {
                 const auto& dl = t.ax->dataLim();
                 return std::pair<float, float>{
                     t.isX ? dl.x.min : dl.y.min,
                     t.isX ? dl.x.max : dl.y.max};
             });
        // mpl Tick.update_position(loc) — set the data-coord location.
    cls_tick_artists_3.def("update_position",
             [](PyTick& t, float loc) { t.loc = loc; },
             py::arg("loc"));
        // mpl Tick.get_msize / get_ms — marker size of the tick line.
    cls_tick_artists_3.def("get_msize",
             [](const PyTick& t) {
                 const auto& c = t.isX ? t.ax->style().xAxis.ticks
                                       : t.ax->style().yAxis.ticks;
                 return t.minor ? c.minorSize : c.majorSize;
             });
    cls_tick_artists_3.def("get_ms",
             [](const PyTick& t) {
                 const auto& c = t.isX ? t.ax->style().xAxis.ticks
                                       : t.ax->style().yAxis.ticks;
                 return t.minor ? c.minorSize : c.majorSize;
             });
        // mpl Tick.set_label1 / set_label2 — set the label text on the
        // tick's Text artist (axis-wide, like the label mutators).
    cls_tick_artists_3.def("set_label1",
             [tickLabelSetText](PyTick& t, const std::string& s) {
                 PyTickLabel lbl{t.owner, t.ax, t.isX, t.minor,
                                 t.index, t.loc};
                 tickLabelSetText(lbl, s);
             },
             py::arg("s"));
    cls_tick_artists_3.def("set_label2",
             [tickLabelSetText](PyTick& t, const std::string& s) {
                 PyTickLabel lbl{t.owner, t.ax, t.isX, t.minor,
                                 t.index, t.loc};
                 tickLabelSetText(lbl, s);
             },
             py::arg("s"));
        // mpl Tick.get_loc on the view interval (alias of get_loc for
        // our locator-driven model).
    cls_tick_artists_3.def("get_loc_position",
             [](const PyTick& t) { return t.loc; });
}

} // namespace vpbind

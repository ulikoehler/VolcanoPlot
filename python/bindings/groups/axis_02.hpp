// axis bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axis_002(py::class_<PyAxis>& cls_axis_1) {
    cls_axis_1.def("set_label_text",
             [](PyAxis& s, const std::string& l,
                const py::object& fontdict, const py::kwargs& kw) {
                 auto& as = s.isX ? s.ax->style().xAxis
                                  : s.ax->style().yAxis;
                 as.label = l;
                 auto applyFontKw = [&](const py::dict& d) {
                     for (auto item : d) {
                         auto k = item.first.cast<std::string>();
                         py::object v = py::reinterpret_borrow<py::object>(
                             item.second);
                         if (k == "size" || k == "fontsize")
                             as.labelFont.size = fontSizePt(v);
                         else if (k == "family" || k == "fontfamily")
                             as.labelFont.family = v.cast<std::string>();
                         else if (k == "style" || k == "fontstyle")
                             as.labelFont.style = v.cast<std::string>();
                         else if (k == "weight" || k == "fontweight")
                             as.labelFont.weight = fontWeightName(v);
                         else if (k == "color")
                             as.labelColor = parseColor(v);
                         else if (k == "rotation")
                             as.labelFont.rotation =
                                 rotationDeg(v) * float(M_PI) / 180.0f;
                         else
                             throw py::type_error(std::format(
                                 "unexpected label keyword '{}'", k));
                     }
                 };
                 if (!fontdict.is_none() &&
                     py::isinstance<py::dict>(fontdict))
                     applyFontKw(fontdict.cast<py::dict>());
                 if (kw.size()) applyFontKw(py::dict(kw));
                 s.ax->touch();
             },
             py::arg("label"), py::arg("fontdict") = py::none());
        // mpl Axis.set_ticks(ticks, labels=None, *, minor=False).
        // Expands the view interval to cover the ticks (mpl
        // _set_tick_locations → set_view_interval), preserving any
        // inversion.
    cls_axis_1.def("set_ticks",
             [](PyAxis& s, const py::object& ticks,
                const py::object& labels, bool minor,
                const py::kwargs& kw) {
                 axisSetTicks(*s.ax, s.isX, ticks, labels, minor, kw);
             },
             py::arg("ticks"), py::arg("labels") = py::none(),
             py::arg("minor") = false);
        // mpl Axis.set_ticklabels(labels, minor=False, fontdict=None).
    cls_axis_1.def("set_ticklabels",
             [](PyAxis& s, const py::object& labels, bool minor,
                const py::object& fontdict, const py::kwargs& kw) {
                 auto& as = s.isX ? s.ax->style().xAxis
                                  : s.ax->style().yAxis;
                 auto& tc = as.ticks;
                 auto strs = toStrings(labels);
                 if (minor) {
                     // mpl installs a FixedFormatter on the minor axis
                     // and, unless ticks were given, a FixedLocator at
                     // the current minor positions.
                     if (!tc.minorLocator)
                         tc.minorLocator =
                             std::make_shared<plot::FixedLocator>(
                                 axisTickLocs(*s.ax, s.isX, true));
                     tc.minorFormatter =
                         std::make_shared<plot::FixedFormatter>(
                             std::move(strs));
                 } else {
                     // mpl: FixedFormatter + FixedLocator pinned to the
                     // current major locs when positions aren't set.
                     if (!tc.positions)
                         tc.positions =
                             axisMajorTickLocs(*s.ax, s.isX);
                     tc.labels = std::move(strs);
                     s.ax->markMajorTicksSet(s.isX);
                 }
                 // fontdict + kwargs style the labels (mpl behavior).
                 auto applyKw = [&](const py::dict& d) {
                     for (auto item : d) {
                         auto k = item.first.cast<std::string>();
                         py::object v = py::reinterpret_borrow<py::object>(
                             item.second);
                         if (k == "fontsize" || k == "size")
                             as.tickFont.size = fontSizePt(v);
                         else if (k == "fontfamily" || k == "family")
                             as.tickFont.family = v.cast<std::string>();
                         else if (k == "fontstyle" || k == "style")
                             as.tickFont.style = v.cast<std::string>();
                         else if (k == "fontweight" || k == "weight")
                             as.tickFont.weight = fontWeightName(v);
                         else if (k == "color" || k == "labelcolor")
                             tc.labelColor = parseColor(v);
                         else if (k == "rotation")
                             as.tickFont.rotation =
                                 rotationDeg(v) * float(M_PI) / 180.0f;
                         else
                             throw py::type_error(std::format(
                                 "unexpected ticklabels keyword '{}'",
                                 k));
                     }
                 };
                 if (!fontdict.is_none() &&
                     py::isinstance<py::dict>(fontdict))
                     applyKw(fontdict.cast<py::dict>());
                 if (kw.size()) applyKw(py::dict(kw));
                 s.ax->touch();
             },
             py::arg("labels"), py::arg("minor") = false,
             py::arg("fontdict") = py::none());
        // mpl Axis.set_tick_params(which='major', reset=False, **kw).
    cls_axis_1.def("set_tick_params",
             [](PyAxis& s, const std::string& which, bool reset,
                const py::kwargs& kw) {
                 applyTickParams(*s.ax, s.isX, which, reset, kw);
             },
             py::arg("which") = "major", py::arg("reset") = false);
        // mpl Axis.minorticks_on/off.
    cls_axis_1.def("minorticks_on",
             [](PyAxis& s) { s.ax->minorticksOnAxis(s.isX); });
    cls_axis_1.def("minorticks_off",
             [](PyAxis& s) { s.ax->minorticksOffAxis(s.isX); });
        // mpl Axis.set_inverted / get_inverted / inverted.
    cls_axis_1.def("set_inverted",
             [](PyAxis& s, bool inverted) {
                 if (s.isX) s.ax->setXInverted(inverted);
                 else s.ax->setYInverted(inverted);
             },
             py::arg("inverted"));
    cls_axis_1.def("get_inverted",
             [](const PyAxis& s) {
                 return s.isX ? s.ax->xAxisInverted()
                              : s.ax->yAxisInverted();
             });
    cls_axis_1.def("inverted",
             [](const PyAxis& s) {
                 return s.isX ? s.ax->xAxisInverted()
                              : s.ax->yAxisInverted();
             });
    cls_axis_1.def("get_tick_padding",
             [](const PyAxis& s) {
                 return (s.isX ? s.ax->style().xAxis.ticks
                               : s.ax->style().yAxis.ticks).majorPad;
             });
    cls_axis_1.def("get_ticks_direction",
             [](const PyAxis& s) {
                 return (s.isX ? s.ax->style().xAxis.ticks
                               : s.ax->style().yAxis.ticks).direction;
             });
        // mpl Axis.reset_ticks — restore auto locator/formatter, tick
        // geometry, and furniture defaults.
    cls_axis_1.def("reset_ticks",
             [](PyAxis& s) {
                 auto& as = s.isX ? s.ax->style().xAxis
                                  : s.ax->style().yAxis;
                 as.ticks = plot::TickConfig{};
                 (s.isX ? s.ax->xFurniture() : s.ax->yFurniture()) =
                     plot::Axes::AxisFurniture{};
                 s.ax->touch();
             });
}

inline void axis_003(py::class_<PyXAxis, PyAxis>& cls_axis_2) {
    cls_axis_2.def(py::init([](const PyAxes& a) {
                 PyXAxis x;
                 static_cast<PyAxis&>(x) = PyAxis{a.owner, a.ax, true};
                 return x;
             }),
             py::arg("axes"));
    cls_axis_2.def("get_major_ticks",
             [](const PyXAxis& s, int numticks) {
                 return axisTickObjects<PyXTick>(s, false, numticks);
             },
             py::arg("numticks") = 0);
    cls_axis_2.def("get_minor_ticks",
             [](const PyXAxis& s, int numticks) {
                 return axisTickObjects<PyXTick>(s, true, numticks);
             },
             py::arg("numticks") = 0);
    cls_axis_2.def("get_view_interval",
             [](const PyXAxis& s) {
                 const auto r = s.ax->xlim();
                 return std::pair<float, float>{r.min, r.max};
             });
    cls_axis_2.def("set_view_interval",
             [](PyXAxis& s, float vmin, float vmax,
                bool ignore) {
                 s.ax->setXlim(vmin, vmax);
             },
             py::arg("vmin"), py::arg("vmax"),
             py::arg("ignore") = false);
    cls_axis_2.def("get_data_interval",
             [](const PyXAxis& s) {
                 const auto& dl = s.ax->dataLim();
                 return std::pair<float, float>{dl.x.min, dl.x.max};
             });
    cls_axis_2.def_property_readonly("axis_name",
                               [](const PyXAxis&) { return "x"; });
}

inline void axis_004(py::class_<PyYAxis, PyAxis>& cls_axis_3) {
    cls_axis_3.def(py::init([](const PyAxes& a) {
                 PyYAxis y;
                 static_cast<PyAxis&>(y) = PyAxis{a.owner, a.ax, false};
                 return y;
             }),
             py::arg("axes"));
    cls_axis_3.def("get_major_ticks",
             [](const PyYAxis& s, int numticks) {
                 return axisTickObjects<PyYTick>(s, false, numticks);
             },
             py::arg("numticks") = 0);
    cls_axis_3.def("get_minor_ticks",
             [](const PyYAxis& s, int numticks) {
                 return axisTickObjects<PyYTick>(s, true, numticks);
             },
             py::arg("numticks") = 0);
    cls_axis_3.def("get_view_interval",
             [](const PyYAxis& s) {
                 const auto r = s.ax->ylim();
                 return std::pair<float, float>{r.min, r.max};
             });
    cls_axis_3.def("set_view_interval",
             [](PyYAxis& s, float vmin, float vmax,
                bool ignore) {
                 s.ax->setYlim(vmin, vmax);
             },
             py::arg("vmin"), py::arg("vmax"),
             py::arg("ignore") = false);
    cls_axis_3.def("get_data_interval",
             [](const PyYAxis& s) {
                 const auto& dl = s.ax->dataLim();
                 return std::pair<float, float>{dl.y.min, dl.y.max};
             });
    cls_axis_3.def_property_readonly("axis_name",
                               [](const PyYAxis&) { return "y"; });
}

inline void axis_005(py::class_<PyXTick, PyTick>& cls_axis_4) {
    cls_axis_4.def(py::init([](const PyAxes& a, float loc, bool major) {
                 PyXTick t;
                 static_cast<PyTick&>(t) =
                     PyTick{a.owner, a.ax, true, !major, 0, loc};
                 return t;
             }),
             py::arg("axes"), py::arg("loc"), py::arg("major") = true);
}

inline void axis_006(py::class_<PyYTick, PyTick>& cls_axis_5) {
    cls_axis_5.def(py::init([](const PyAxes& a, float loc, bool major) {
                 PyYTick t;
                 static_cast<PyTick&>(t) =
                     PyTick{a.owner, a.ax, false, !major, 0, loc};
                 return t;
             }),
             py::arg("axes"), py::arg("loc"), py::arg("major") = true);
}

} // namespace vpbind

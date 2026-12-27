// axis bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axis_001(py::class_<PyAxis>& cls_axis_1) {
    cls_axis_1.def_property("units",
                      [](const PyAxis& s) {
                          return axisUnits(s.ax, s.isX);
                      },
                      [](PyAxis& s, const py::object& u) {
                          setAxisUnits(s.ax, s.isX, u);
                      });
    cls_axis_1.def("set_units",
             [](PyAxis& s, const py::object& u) {
                 setAxisUnits(s.ax, s.isX, u);
             },
             py::arg("u"));
    cls_axis_1.def("get_units",
             [](const PyAxis& s) { return axisUnits(s.ax, s.isX); });
        // mpl Axis.update_units → bool: look up a converter for x,
        // create/update the axis units, and apply its AxisInfo.
    cls_axis_1.def("update_units",
             [](PyAxis& s, const py::object& x) {
                 py::object conv = unitsGetConverter(x);
                 if (conv.is_none()) return false;
                 py::object axisObj = py::cast(s);
                 py::object units = axisUnits(s.ax, s.isX);
                 py::object nu =
                     conv.attr("default_units")(x, axisObj);
                 if (units.is_none() && !nu.is_none())
                     setAxisUnits(s.ax, s.isX, nu);
                 units = axisUnits(s.ax, s.isX);
                 py::object info =
                     conv.attr("axisinfo")(units, axisObj);
                 if (!info.is_none())
                     applyAxisInfo(s.ax, s.isX, info);
                 return true;
             },
             py::arg("x"));
        // mpl Axis.convert_units — convert via the axis's unit
        // converter (no-op when the axis has no units).
    cls_axis_1.def("convert_units",
             [](PyAxis& s, const py::object& x) -> py::object {
                 py::object units = axisUnits(s.ax, s.isX);
                 if (units.is_none()) return x;
                 py::object conv = unitsGetConverter(x);
                 if (conv.is_none()) return x;
                 py::object axisObj = py::cast(s);
                 return conv.attr("convert")(x, units, axisObj);
             },
             py::arg("x"));
    cls_axis_1.def("set_major_locator",
             [](PyAxis& s, std::shared_ptr<plot::Locator> l) {
                 if (s.isX) s.ax->setXLocator(std::move(l));
                 else s.ax->setYLocator(std::move(l));
                 s.ax->touch();
             },
             py::arg("locator"));
    cls_axis_1.def("set_minor_locator",
             [](PyAxis& s, std::shared_ptr<plot::Locator> l) {
                 if (s.isX) s.ax->setXMinorLocator(std::move(l));
                 else s.ax->setYMinorLocator(std::move(l));
                 s.ax->touch();
             },
             py::arg("locator"));
    cls_axis_1.def("set_major_formatter",
             [](PyAxis& s, std::shared_ptr<plot::Formatter> f) {
                 if (s.isX) s.ax->setXFormatter(std::move(f));
                 else s.ax->setYFormatter(std::move(f));
                 s.ax->touch();
             },
             py::arg("formatter"));
    cls_axis_1.def("set_minor_formatter",
             [](PyAxis& s, std::shared_ptr<plot::Formatter> f) {
                 if (s.isX) s.ax->setXMinorFormatter(std::move(f));
                 else s.ax->setYMinorFormatter(std::move(f));
                 s.ax->touch();
             },
             py::arg("formatter"));
        // mpl Axis.set_ticks_position: x ∈ {top,bottom,both,default,
        // none}; y ∈ {left,right,both,default,none}.
    cls_axis_1.def("set_ticks_position",
             [](PyAxis& s, const std::string& pos) {
                 if (s.isX) s.ax->setXTicksPosition(pos);
                 else s.ax->setYTicksPosition(pos);
             },
             py::arg("position"));
    cls_axis_1.def("get_ticks_position",
             [](const PyAxis& s) {
                 return std::string(s.isX ? s.ax->xTicksPosition()
                                          : s.ax->yTicksPosition());
             });
    cls_axis_1.def("set_label_position",
             [](PyAxis& s, const std::string& pos) {
                 if (s.isX) s.ax->setXLabelPosition(pos);
                 else s.ax->setYLabelPosition(pos);
             },
             py::arg("position"));
    cls_axis_1.def("get_label_position",
             [](const PyAxis& s) {
                 return std::string(s.isX ? s.ax->xLabelPosition()
                                          : s.ax->yLabelPosition());
             });
        // mpl Axis.tick_top()/tick_bottom()/tick_left()/tick_right().
    cls_axis_1.def("tick_top",
             [](PyAxis& s) {
                 if (s.isX) s.ax->xaxisTickTop();
                 else throw py::attribute_error(
                     "'YAxis' object has no attribute 'tick_top'");
             });
    cls_axis_1.def("tick_bottom",
             [](PyAxis& s) {
                 if (s.isX) s.ax->xaxisTickBottom();
                 else throw py::attribute_error(
                     "'YAxis' object has no attribute 'tick_bottom'");
             });
    cls_axis_1.def("tick_left",
             [](PyAxis& s) {
                 if (!s.isX) s.ax->yaxisTickLeft();
                 else throw py::attribute_error(
                     "'XAxis' object has no attribute 'tick_left'");
             });
    cls_axis_1.def("tick_right",
             [](PyAxis& s) {
                 if (!s.isX) s.ax->yaxisTickRight();
                 else throw py::attribute_error(
                     "'XAxis' object has no attribute 'tick_right'");
             });
        // ── mpl Axis introspection ──────────────────────────────
    cls_axis_1.def_property_readonly("axis_name",
                               [](const PyAxis& s) {
                                   return s.isX ? "x" : "y";
                               });
    cls_axis_1.def("get_major_locator",
             [](const PyAxis& s) {
                 return s.isX ? s.ax->xLocator() : s.ax->yLocator();
             });
    cls_axis_1.def("get_minor_locator",
             [](const PyAxis& s) {
                 return s.isX ? s.ax->xMinorLocator()
                              : s.ax->yMinorLocator();
             });
    cls_axis_1.def("get_major_formatter",
             [](const PyAxis& s) {
                 return s.isX ? s.ax->xFormatter() : s.ax->yFormatter();
             });
    cls_axis_1.def("get_minor_formatter",
             [](const PyAxis& s) {
                 return s.isX ? s.ax->xMinorFormatter()
                              : s.ax->yMinorFormatter();
             });
        // mpl attributes isDefault_majloc / isDefault_minloc /
        // isDefault_majfmt / isDefault_minfmt.
    cls_axis_1.def_property_readonly("isDefault_majloc",
                               [](const PyAxis& s) {
                                   return s.ax->isDefaultMajLoc(s.isX);
                               });
    cls_axis_1.def_property_readonly("isDefault_minloc",
                               [](const PyAxis& s) {
                                   return s.ax->isDefaultMinLoc(s.isX);
                               });
    cls_axis_1.def_property_readonly("isDefault_majfmt",
                               [](const PyAxis& s) {
                                   return s.ax->isDefaultMajFmt(s.isX);
                               });
    cls_axis_1.def_property_readonly("isDefault_minfmt",
                               [](const PyAxis& s) {
                                   return s.ax->isDefaultMinFmt(s.isX);
                               });
    cls_axis_1.def("get_majorticklocs",
             [](const PyAxis& s) {
                 return axisTickLocs(*s.ax, s.isX, false);
             });
    cls_axis_1.def("get_minorticklocs",
             [](const PyAxis& s) {
                 return axisTickLocs(*s.ax, s.isX, true);
             });
    cls_axis_1.def("get_ticklocs",
             [](const PyAxis& s, bool minor) {
                 return axisTickLocs(*s.ax, s.isX, minor);
             },
             py::arg("minor") = false);
    cls_axis_1.def("get_majorticklabels",
             [](const PyAxis& s) {
                 auto locs = axisTickLocs(*s.ax, s.isX, false);
                 std::vector<PyTickLabel> out;
                 for (size_t i = 0; i < locs.size(); ++i)
                     out.push_back({s.owner, s.ax, s.isX, false,
                                    int(i), locs[i]});
                 return out;
             });
    cls_axis_1.def("get_minorticklabels",
             [](const PyAxis& s) {
                 auto locs = axisTickLocs(*s.ax, s.isX, true);
                 std::vector<PyTickLabel> out;
                 for (size_t i = 0; i < locs.size(); ++i)
                     out.push_back({s.owner, s.ax, s.isX, true,
                                    int(i), locs[i]});
                 return out;
             });
    cls_axis_1.def("get_ticklabels",
             [](const PyAxis& s, bool minor) {
                 auto locs = axisTickLocs(*s.ax, s.isX, minor);
                 std::vector<PyTickLabel> out;
                 for (size_t i = 0; i < locs.size(); ++i)
                     out.push_back({s.owner, s.ax, s.isX, minor,
                                    int(i), locs[i]});
                 return out;
             },
             py::arg("minor") = false);
    cls_axis_1.def("get_majorticklines",
             [](const PyAxis& s) {
                 auto locs = axisTickLocs(*s.ax, s.isX, false);
                 std::vector<PyTickLine> out;
                 for (float l : locs)
                     out.push_back({s.owner, s.ax, s.isX, false,
                                    false, l});
                 return out;
             });
    cls_axis_1.def("get_minorticklines",
             [](const PyAxis& s) {
                 auto locs = axisTickLocs(*s.ax, s.isX, true);
                 std::vector<PyTickLine> out;
                 for (float l : locs)
                     out.push_back({s.owner, s.ax, s.isX, true,
                                    false, l});
                 return out;
             });
    cls_axis_1.def("get_ticklines",
             [](const PyAxis& s, bool minor) {
                 auto locs = axisTickLocs(*s.ax, s.isX, minor);
                 std::vector<PyTickLine> out;
                 for (float l : locs)
                     out.push_back({s.owner, s.ax, s.isX, minor,
                                    false, l});
                 return out;
             },
             py::arg("minor") = false);
    cls_axis_1.def("get_gridlines",
             [](const PyAxis& s) {
                 auto locs = axisTickLocs(*s.ax, s.isX, false);
                 std::vector<PyTickLine> out;
                 for (float l : locs)
                     out.push_back({s.owner, s.ax, s.isX, false,
                                    true, l});
                 return out;
             });
    cls_axis_1.def("get_major_ticks",
             [](const PyAxis& s, int numticks) {
                 return axisTickObjects<PyTick>(s, false, numticks);
             },
             py::arg("numticks") = 0);
    cls_axis_1.def("get_minor_ticks",
             [](const PyAxis& s, int numticks) {
                 return axisTickObjects<PyTick>(s, true, numticks);
             },
             py::arg("numticks") = 0);
        // mpl Axis.label — the axis-label Text artist.
    cls_axis_1.def("get_label",
             [](const PyAxis& s) {
                 return PyTickLabel{s.owner, s.ax, s.isX, false, -1,
                                    0.0f};
             });
    cls_axis_1.def_property_readonly("label",
                               [](const PyAxis& s) {
                                   return PyTickLabel{s.owner, s.ax,
                                                      s.isX, false, -1,
                                                      0.0f};
                               });
    cls_axis_1.def("set_label",
             [](PyAxis& s, const std::string& l) {
                 auto& as = s.isX ? s.ax->style().xAxis
                                  : s.ax->style().yAxis;
                 as.label = l;
                 s.ax->touch();
             });
}

} // namespace vpbind

// colorbar_class bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void colorbar_class_001(py::class_<PyColorbar>& cls_colorbar_class_1) {
    cls_colorbar_class_1.def_property_readonly("mappable",
                               [](PyColorbar& c) { return c.mappable; });
    cls_colorbar_class_1.def_property_readonly("ax",
                               [](PyColorbar& c) {
                                   return PyAxes{c.owner, c.ax};
                               });
    cls_colorbar_class_1.def_property_readonly("orientation",
                               [](PyColorbar& c) {
                                   return c.cbs().orientation;
                               });
    cls_colorbar_class_1.def("set_label",
             [](PyColorbar& c, const std::string& l) {
                 c.cbs().label = l;
                 c.touch();
             });
    cls_colorbar_class_1.def("set_ticks",
             [](PyColorbar& c, const py::object& ticks,
                bool updateTicks, bool minor) {
                 (void)updateTicks;
                 c.cbs().ticks = toFloats(ticks);
                 if (minor) c.cbs().minorTicksOn = true;
                 c.touch();
             },
             py::arg("ticks"), py::arg("update_ticks") = true,
             py::arg("minor") = false,
             "mpl Colorbar.set_ticks — explicit major tick values.");
    cls_colorbar_class_1.def("set_ticklabels",
             [](PyColorbar& c, const py::object& labels) {
                 auto& tl = c.cbs().tickLabels;
                 tl.clear();
                 for (auto item : py::reinterpret_borrow<py::sequence>(labels))
                     tl.push_back(py::str(item).cast<std::string>());
                 c.touch();
             },
             py::arg("ticklabels"),
             "mpl Colorbar.set_ticklabels — positional labels.");
    cls_colorbar_class_1.def("get_ticks",
             [](PyColorbar& c) {
                 return py::cast(c.cbs().ticks);
             });
    cls_colorbar_class_1.def("minorticks_on",
             [](PyColorbar& c) {
                 c.cbs().minorTicksOn = true;
                 c.touch();
             });
    cls_colorbar_class_1.def("minorticks_off",
             [](PyColorbar& c) {
                 c.cbs().minorTicksOn = false;
                 c.touch();
             });
    cls_colorbar_class_1.def("remove",
             [](PyColorbar& c) {
                 c.cbs().visible = false;
                 c.touch();
             },
             "Hide the colorbar (mpl Colorbar.remove).");
    cls_colorbar_class_1.def("set_alpha",
             [](PyColorbar& c, float a) {
                 c.cbs().alpha = a;
                 c.touch();
             },
             "mpl Colorbar.set_alpha — strip alpha.");
    cls_colorbar_class_1.def("update_normal",
             [](PyColorbar& c, const py::object& mappable) {
                 // mpl: pull cmap+norm from the mappable.
                 c.mappable = mappable;
                 auto& cb = c.cbs();
                 if (auto* mp = mappableFrom(mappable)) {
                     cb.mappable = mp;
                     if (mp->norm()) cb.norm = mp->norm();
                     if (mp->cmap()) cb.cmapPtr = mp->cmap();
                 }
                 c.touch();
             },
             py::arg("mappable"),
             "mpl Colorbar.update_normal — sync cmap/norm.");
    cls_colorbar_class_1.def("update_ticks",
             [](PyColorbar& c) { c.touch(); },
             "mpl Colorbar.update_ticks — recompute tick positions.");
    cls_colorbar_class_1.def("add_lines",
             [](PyColorbar& c, py::args args, py::kwargs kw) {
                 // mpl draws LineCollections over the strip; we record
                 // them on the handle for introspection.
                 py::list l;
                 for (auto a : args) l.append(a);
                 c.props_["_colorbar_lines"] = l;
                 return py::none();
             },
             "mpl Colorbar.add_lines — overlay line artists.");
    cls_colorbar_class_1.def("drag_pan", [](PyColorbar&, const py::object&,
                            const py::object&) {},
             py::arg("button"), py::arg("key"),
             "mpl Colorbar.drag_pan — no-op in headless mode.");
    cls_colorbar_class_1.def_property("locator",
             [](PyColorbar& c) {
                 return aProp(c.props_, "locator", py::none());
             },
             [](PyColorbar& c, const py::object& v) {
                 c.props_["locator"] = v;
                 c.touch();
             });
    cls_colorbar_class_1.def_property("formatter",
             [](PyColorbar& c) {
                 return aProp(c.props_, "formatter", py::none());
             },
             [](PyColorbar& c, const py::object& v) {
                 c.props_["formatter"] = v;
                 c.touch();
             });
    cls_colorbar_class_1.def_property("minorlocator",
             [](PyColorbar& c) {
                 return aProp(c.props_, "minorlocator", py::none());
             },
             [](PyColorbar& c, const py::object& v) {
                 c.props_["minorlocator"] = v;
             });
    cls_colorbar_class_1.def_property("minorformatter",
             [](PyColorbar& c) {
                 return aProp(c.props_, "minorformatter", py::none());
             },
             [](PyColorbar& c, const py::object& v) {
                 c.props_["minorformatter"] = v;
             });
    cls_colorbar_class_1.def_property("n_rasterize",
             [](PyColorbar& c) {
                 return aProp(c.props_, "n_rasterize", py::int_(50));
             },
             [](PyColorbar& c, const py::object& v) {
                 c.props_["n_rasterize"] = v;
             });
    cls_colorbar_class_1.def_property_readonly("long_axis",
             [](PyColorbar& c) {
                 // mpl Colorbar.long_axis — the colorbar axes' long
                 // axis object.
                 PyAxes a{c.owner, c.ax};
                 return c.cbs().orientation == "horizontal"
                     ? py::cast(a).attr("xaxis")
                     : py::cast(a).attr("yaxis");
             });
    cls_colorbar_class_1.def_property_readonly("solids",
             [](PyColorbar& c) {
                 return aProp(c.props_, "solids", py::none());
             });
    cls_colorbar_class_1.def_property_readonly("lines",
             [](PyColorbar& c) {
                 return aProp(c.props_, "_colorbar_lines", py::none());
             });
    cls_colorbar_class_1.def_property_readonly("patch",
             [](PyColorbar& c) {
                 return aProp(c.props_, "patch", py::none());
             });
    cls_colorbar_class_1.def_property_readonly("outline",
             [](PyColorbar& c) {
                 return aProp(c.props_, "outline", py::none());
             });
    cls_colorbar_class_1.def_property_readonly("divider",
             [](PyColorbar& c) {
                 return aProp(c.props_, "divider", py::none());
             });
}

} // namespace vpbind

// axes bindings — generated part 17
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_027(py::class_<PyLambertAxes, PyGeoAxes>& lamAx) {
    lamAx.def(py::init([](const std::shared_ptr<PyFigure>& fig,
                          const py::object& rect,
                          const py::kwargs& kw) {
                  return makeProjAxes<PyLambertAxes>(fig, rect,
                                                     "lambert", kw);
              }),
              py::arg("fig"), py::arg("rect") = py::none());
    lamAx.def_property_readonly_static(
               "name", [](py::object) { return "lambert"; });
}

inline void axes_028(py::class_<PyMollweideAxes, PyGeoAxes>& molAx) {
    molAx.def(py::init([](const std::shared_ptr<PyFigure>& fig,
                          const py::object& rect,
                          const py::kwargs& kw) {
                  return makeProjAxes<PyMollweideAxes>(fig, rect,
                                                       "mollweide", kw);
              }),
              py::arg("fig"), py::arg("rect") = py::none());
    molAx.def_property_readonly_static(
               "name", [](py::object) { return "mollweide"; });
}

inline void axes_029(py::class_<PyProjectionRegistry>& cls_axes_7) {
    cls_axes_7.def(py::init<>());
    cls_axes_7.def("register",
             [](PyProjectionRegistry&, const py::args& args) {
                 for (auto a : args) {
                     auto cls = py::reinterpret_borrow<py::object>(a);
                     std::string n =
                         py::cast<std::string>(cls.attr("name"));
                     PyProjectionRegistry::types()[n] = cls;
                 }
             });
    cls_axes_7.def("get_projection_class",
             [](PyProjectionRegistry&, const std::string& name) {
                 auto& t = PyProjectionRegistry::types();
                 auto it = t.find(name);
                 if (it == t.end()) throw py::key_error(name);
                 return it->second;
             }, py::arg("name"));
    cls_axes_7.def("get_projection_names",
             [](PyProjectionRegistry&) {
                 py::list out;
                 for (auto& [k, v] : PyProjectionRegistry::types())
                     out.append(k);
                 return out;
             });
}

inline void axes_030(auto&& pm) {
    pm.def("register_projection",
           [](const py::object& cls) {
               PyProjectionRegistry::types()[
                   py::cast<std::string>(cls.attr("name"))] = cls;
           }, py::arg("projection_class"));
}

inline void axes_031(auto&& pm) {
    pm.def("get_projection_class",
           [](const std::string& name) {
               auto& t = PyProjectionRegistry::types();
               auto it = t.find(name);
               if (it == t.end()) throw py::key_error(name);
               return it->second;
           }, py::arg("projection"));
}

inline void axes_032(auto&& pm) {
    pm.def("get_projection_names",
           []() {
               py::list out;
               for (auto& [k, v] : PyProjectionRegistry::types())
                   out.append(k);
               return out;
           });
}

inline void axes_033(py::module_& m) {
    auto pm = m.def_submodule("projections");
    auto polar = pm.def_submodule("polar");
    auto geo = pm.def_submodule("geo");
    // --- polar module classes ---
    py::class_<PyPolarAxes, PyAxes> polAx(polar, "PolarAxes");
    axes_017(polAx);
    auto cls_axes_2 = py::class_<PyProjectionTransform, plot::Transform,
               std::shared_ptr<PyProjectionTransform>>(
        polar, "PolarTransform");
    axes_018(cls_axes_2);
    auto cls_axes_3 = py::class_<PyInvertedPolarTransform, PyProjectionTransform,
               std::shared_ptr<PyInvertedPolarTransform>>(
        polar, "InvertedPolarTransform");
    axes_019(cls_axes_3);
    axes_020(polar);
    auto cls_axes_4 = py::class_<PyThetaFormatter, plot::Formatter,
               std::shared_ptr<PyThetaFormatter>>(polar, "ThetaFormatter");
    axes_021(cls_axes_4);
    auto cls_axes_5 = py::class_<PyThetaLocator, plot::Locator,
               std::shared_ptr<PyThetaLocator>>(polar, "ThetaLocator");
    axes_022(cls_axes_5);
    auto cls_axes_6 = py::class_<PyRadialLocator, plot::Locator,
               std::shared_ptr<PyRadialLocator>>(polar, "RadialLocator");
    axes_023(cls_axes_6);
    // mpl polar.ThetaAxis/RadialAxis/ThetaTick/RadialTick are Axis/
    // Tick subclasses — alias the registered types.
    polar.attr("ThetaAxis") = m.attr("Axis");
    polar.attr("RadialAxis") = m.attr("Axis");
    polar.attr("ThetaTick") = m.attr("Tick");
    polar.attr("RadialTick") = m.attr("Tick");
    polar.attr("Spine") = m.attr("Spine");
    // --- geo module classes ---
    py::class_<PyGeoAxes, PyAxes> geoAx(geo, "GeoAxes");
    axes_024(geoAx);
    py::class_<PyAitoffAxes, PyGeoAxes> aitAx(geo, "AitoffAxes");
    axes_025(aitAx);
    py::class_<PyHammerAxes, PyGeoAxes> hamAx(geo, "HammerAxes");
    axes_026(hamAx);
    py::class_<PyLambertAxes, PyGeoAxes> lamAx(geo, "LambertAxes");
    axes_027(lamAx);
    py::class_<PyMollweideAxes, PyGeoAxes> molAx(geo, "MollweideAxes");
    axes_028(molAx);
    auto cls_axes_7 = py::class_<PyProjectionRegistry>(pm, "ProjectionRegistry");
    // --- registry ---
    axes_029(cls_axes_7);
    axes_030(pm);
    axes_031(pm);
    axes_032(pm);
    pm.attr("projection_registry") = py::cast(PyProjectionRegistry{});
    pm.attr("polar") = polar;
    pm.attr("geo") = geo;
    pm.attr("PolarAxes") = polar.attr("PolarAxes");
    pm.attr("AitoffAxes") = geo.attr("AitoffAxes");
    pm.attr("HammerAxes") = geo.attr("HammerAxes");
    pm.attr("LambertAxes") = geo.attr("LambertAxes");
    pm.attr("MollweideAxes") = geo.attr("MollweideAxes");
    // Seed the registry with the built-ins (mpl registers these
    // plus '3d'/Axes3D which we don't bind).
    auto& reg = PyProjectionRegistry::types();
    reg["polar"] = polar.attr("PolarAxes");
    reg["aitoff"] = geo.attr("AitoffAxes");
    reg["hammer"] = geo.attr("HammerAxes");
    reg["lambert"] = geo.attr("LambertAxes");
    reg["mollweide"] = geo.attr("MollweideAxes");
    reg["rectilinear"] = m.attr("Axes");
}

inline void axes_034(py::class_<plot::LegendStyle>& cls_axes_8) {
    cls_axes_8.def_readwrite("location", &plot::LegendStyle::location);
    cls_axes_8.def_readwrite("visible", &plot::LegendStyle::visible);
    cls_axes_8.def_readwrite("frameAlpha", &plot::LegendStyle::frameAlpha);
}

} // namespace vpbind

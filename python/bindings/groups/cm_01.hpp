// cm bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void cm_001(py::module_& m) {
    // ── mpl matplotlib.cm ────────────────────────────────────────────
    // get_cmap / register_cmap / ScalarMappable / colormaps registry.
    {
        auto cmm = m.def_submodule("cm");
        cmm.attr("LUTSIZE") = 256;
        cmm.def("get_cmap",
                [](const py::object& name) {
                    if (name.is_none())
                        return PyColormap{&plot::colormaps::viridis()};
                    if (py::isinstance<PyColormap>(name))
                        return name.cast<PyColormap>();
                    return PyColormap{&plot::Colormap::byName(
                        name.cast<std::string>())};
                },
                py::arg("name") = py::none());
        // mpl cm.register_cmap(name=None, cmap=None, *,
        //                      override_builtin=False). `cmap` accepts a
        // Colormap object; `name` defaults to the colormap's own name.
        cmm.def("register_cmap",
                [](const py::object& name, const py::object& cmap,
                   bool override_builtin) {
                    if (cmap.is_none() ||
                        !py::isinstance<PyColormap>(cmap))
                        throw std::invalid_argument(
                            "register_cmap needs a Colormap");
                    auto cp = *cmap.cast<PyColormap>().cm;
                    if (!name.is_none()) cp.name = name.cast<std::string>();
                    plot::Colormap::registerCmap(std::move(cp),
                                                 override_builtin);
                },
                py::arg("name") = py::none(), py::arg("cmap") = py::none(),
                py::arg("override_builtin") = false);
        cmm.def("colormaps", [] { return plot::Colormap::availableNames(); });

        py::class_<PyScalarMappable>(cmm, "ScalarMappable")
            .def(py::init([](const py::object& norm,
                             const py::object& cmap) {
                     PyScalarMappable sm;
                     if (!norm.is_none())
                         sm.norm = normArg(norm);
                     sm.cm = &cmapArg(cmap);
                     return sm;
                 }),
                 py::arg("norm") = py::none(), py::arg("cmap") = py::none())
            .def("set_array",
                 [](PyScalarMappable& sm, const py::object& a) {
                     sm.arr = flat2d(a).first;
                 },
                 py::arg("A"))
            .def("get_array",
                 [](const PyScalarMappable& sm) {
                     return sm.arr.empty() ? py::none()
                                           : py::cast(sm.arr);
                 })
            .def("set_clim",
                 [](PyScalarMappable& sm, const py::object& vmin,
                    const py::object& vmax) {
                     sm.norm->setVmin(vmin.is_none() ? std::nanf("")
                                                   : vmin.cast<float>());
                     sm.norm->setVmax(vmax.is_none() ? std::nanf("")
                                                   : vmax.cast<float>());
                 },
                 py::arg("vmin") = py::none(), py::arg("vmax") = py::none())
            .def("get_clim",
                 [](const PyScalarMappable& sm) {
                     return py::make_tuple(sm.norm->vmin(),
                                           sm.norm->vmax());
                 })
            .def("set_norm",
                 [](PyScalarMappable& sm, const py::object& n) {
                     sm.norm = normArg(n);
                 })
            .def("get_norm",
                 [](const PyScalarMappable& sm) { return sm.norm; })
            .def("set_cmap",
                 [](PyScalarMappable& sm, const py::object& c) {
                     sm.cm = &cmapArg(c);
                 })
            .def("get_cmap",
                 [](const PyScalarMappable& sm) {
                     return PyColormap{sm.cm};
                 })
            // mpl ScalarMappable.to_rgba(x, alpha=None, bytes=False,
            // norm=True) — map data through norm+cmap.
            .def("to_rgba",
                 [](PyScalarMappable& sm, const py::object& x,
                    const py::object& alpha, bool bytes,
                    bool norm) -> py::object {
                     sm.norm->autoscale(sm.arr);
                     auto map1 = [&](float v) -> py::object {
                         auto c = sm.cm->sample(norm ? (*sm.norm)(v) : v);
                         if (!alpha.is_none()) c.a = alpha.cast<float>();
                         if (bytes) {
                             auto to8 = [](float f) {
                                 return int(std::clamp(f, 0.0f, 1.0f) *
                                            255.0f + 0.5f);
                             };
                             return py::make_tuple(to8(c.r), to8(c.g),
                                                   to8(c.b), to8(c.a));
                         }
                         return py::make_tuple(c.r, c.g, c.b, c.a);
                     };
                     if (py::isinstance<py::sequence>(x) &&
                         !py::isinstance<py::str>(x)) {
                         py::list out;
                         for (auto item :
                              py::reinterpret_borrow<py::sequence>(x))
                             out.append(map1(
                                 py::reinterpret_borrow<py::object>(item)
                                     .cast<float>()));
                         return std::move(out);
                     }
                     return map1(x.cast<float>());
                 },
                 py::arg("x"), py::arg("alpha") = py::none(),
                 py::arg("bytes") = false, py::arg("norm") = true)
            .def("autoscale",
                 [](PyScalarMappable& sm) { sm.norm->autoscaleForce(sm.arr); })
            .def("autoscale_None",
                 [](PyScalarMappable& sm) { sm.norm->autoscale(sm.arr); })
            // mpl ScalarMappable.norm/.cmap properties.
            .def_property("norm",
                 [](const PyScalarMappable& sm) { return sm.norm; },
                 [](PyScalarMappable& sm, const py::object& n) {
                     sm.norm = normArg(n);
                 })
            .def_property("cmap",
                 [](const PyScalarMappable& sm) {
                     return PyColormap{sm.cm};
                 },
                 [](PyScalarMappable& sm, const py::object& c) {
                     sm.cm = &cmapArg(c);
                 });
    }
}

inline void cm_002(py::module_& m) {
    m.def("get_cmap",
          [m](const py::object& name) {
              return m.attr("cm").attr("get_cmap")(name);
          },
          py::arg("name") = py::none());
}

inline void cm_003(py::module_& m) {
    m.def("register_cmap",
          [m](const py::object& name, const py::object& cmap,
              bool override_builtin) {
              m.attr("cm").attr("register_cmap")(
                  name, cmap, override_builtin);
          },
          py::arg("name") = py::none(), py::arg("cmap") = py::none(),
          py::arg("override_builtin") = false);
}

inline void cm_004(py::module_& m) {
    m.def("colormaps",
          [] { return plot::Colormap::availableNames(); });
}

} // namespace vpbind

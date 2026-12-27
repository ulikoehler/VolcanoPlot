// path bindings — generated part 03
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void path_006(py::module_& m) {
    // mpl matplotlib.layout_engine submodule.
    {
        auto le = m.def_submodule("layout_engine");
        auto kwSet = [](PyLayoutEngine& e, const py::kwargs& kw) {
            for (auto kv : kw) {
                if (kv.second.is_none()) continue;
                std::string k =
                    py::str(kv.first).cast<std::string>();
                e.params[py::str(k)] =
                    py::reinterpret_borrow<py::object>(kv.second);
            }
        };
        py::class_<PyLayoutEngine> eng(le, "LayoutEngine");
        eng.def(py::init([](const py::kwargs& kw) {
                    PyLayoutEngine e;
                    for (auto kv : kw) {
                        std::string k =
                            py::str(kv.first).cast<std::string>();
                        e.params[py::str(k)] =
                            py::reinterpret_borrow<py::object>(
                                kv.second);
                    }
                    return e;
                }))
           .def_property("adjust_compatible",
                [](const PyLayoutEngine& e) {
                    return e.adjustCompatible; },
                [](PyLayoutEngine& e, bool v) {
                    e.adjustCompatible = v; })
           .def_property("colorbar_gridspec",
                [](const PyLayoutEngine& e) {
                    return e.colorbarGridspec; },
                [](PyLayoutEngine& e, bool v) {
                    e.colorbarGridspec = v; })
           .def("get",
                [](const PyLayoutEngine& e) {
                    return py::dict(e.params);
                })
           .def("set",
                [](PyLayoutEngine&, const py::kwargs&) {
                    throw py::type_error(
                        "cannot set params on a plain LayoutEngine");
                })
           .def("execute",
                [](PyLayoutEngine& e, PyFigure& f) {
                    std::string n = e.engineName();
                    f.fig().setTightLayout(n == "tight");
                    f.fig().setConstrainedLayout(
                        n == "constrained");
                    e.applyTo(f.fig());
                },
                py::arg("fig"))
           .def_property_readonly("_engine_type",
                [](const PyLayoutEngine& e) { return e.engineName(); });
        py::class_<PyLayoutTight, PyLayoutEngine>
            te(le, "TightLayoutEngine");
        te.def(py::init([](const py::object& pad,
                           const py::object& hPad,
                           const py::object& wPad,
                           const py::object& rect,
                           const py::kwargs& kw) {
                   PyLayoutTight e;
                   if (!pad.is_none()) e.params["pad"] = pad;
                   if (!hPad.is_none()) e.params["h_pad"] = hPad;
                   if (!wPad.is_none()) e.params["w_pad"] = wPad;
                   if (!rect.is_none()) e.params["rect"] = rect;
                   for (auto kv : kw) {
                       std::string k =
                           py::str(kv.first).cast<std::string>();
                       e.params[py::str(k)] =
                           py::reinterpret_borrow<py::object>(
                               kv.second);
                   }
                   return e;
               }),
               py::arg("pad") = py::none(),
               py::arg("h_pad") = py::none(),
               py::arg("w_pad") = py::none(),
               py::arg("rect") = py::none())
          .def("set", [kwSet](PyLayoutTight& e,
                              const py::kwargs& kw) {
                  kwSet(e, kw);
              });
        py::class_<PyLayoutConstrained, PyLayoutEngine>
            ce(le, "ConstrainedLayoutEngine");
        ce.def(py::init([](const py::object& hPad,
                           const py::object& wPad,
                           const py::object& hspace,
                           const py::object& wspace,
                           const py::object& rect,
                           bool compress,
                           const py::kwargs& kw) {
                   PyLayoutConstrained e;
                   if (!hPad.is_none()) e.params["h_pad"] = hPad;
                   if (!wPad.is_none()) e.params["w_pad"] = wPad;
                   if (!hspace.is_none()) e.params["hspace"] = hspace;
                   if (!wspace.is_none()) e.params["wspace"] = wspace;
                   if (!rect.is_none()) e.params["rect"] = rect;
                   e.params["compress"] = compress;
                   for (auto kv : kw) {
                       std::string k =
                           py::str(kv.first).cast<std::string>();
                       e.params[py::str(k)] =
                           py::reinterpret_borrow<py::object>(
                               kv.second);
                   }
                   return e;
               }),
               py::arg("h_pad") = py::none(),
               py::arg("w_pad") = py::none(),
               py::arg("hspace") = py::none(),
               py::arg("wspace") = py::none(),
               py::arg("rect") = py::none(),
               py::arg("compress") = false)
          .def("set", [kwSet](PyLayoutConstrained& e,
                              const py::kwargs& kw) {
                  kwSet(e, kw);
              });
        py::class_<PyLayoutPlaceHolder, PyLayoutEngine>
            ph(le, "PlaceHolderLayoutEngine");
        ph.def(py::init([](const py::kwargs& kw) {
               PyLayoutPlaceHolder e;
               for (auto kv : kw) {
                   std::string k =
                       py::str(kv.first).cast<std::string>();
                   e.params[py::str(k)] =
                       py::reinterpret_borrow<py::object>(kv.second);
               }
               return e;
           }));
        // mpl do_constrained_layout(fig) — installs the constrained
        // engine; returns None.
        le.def("do_constrained_layout",
               [](PyFigure& f) {
                   installLayoutEngine(
                       f, py::cast(PyLayoutConstrained{}),
                       py::kwargs());
               },
               py::arg("fig"));
        // mpl get_tight_layout_figure(fig, ...) — runs the tight
        // engine and returns the figure.
        le.def("get_tight_layout_figure",
               [](py::object fig, const py::kwargs& kw) {
                   installLayoutEngine(fig.cast<PyFigure&>(),
                                       py::cast(PyLayoutTight{}),
                                       kw);
                   return fig;
               },
               py::arg("fig"));
        // mpl get_subplotspec_list(ax_list, grid_spec=None) — the
        // SubplotSpec of each axes (None when not grid-placed).
        le.def("get_subplotspec_list",
               [](const py::object& axList,
                  const py::object& gridSpec) {
                   (void)gridSpec;
                   py::list out;
                   if (axList.is_none()) return out;
                   for (auto item : axList) {
                       py::object ss = py::none();
                       try {
                           ss = item.attr("get_subplotspec")();
                       } catch (...) {
                       }
                       out.append(ss);
                   }
                   return out;
               },
               py::arg("ax_list"),
               py::arg("grid_spec") = py::none());
    }
}

} // namespace vpbind

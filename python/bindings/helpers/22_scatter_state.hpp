// Helper module: 22_scatter_state
#pragma once
#include "21_patches_plot.hpp"
namespace vpbind {
template<typename T>
inline void defArtistAPI_part2(auto&& def, auto&& defProp);

/// Register the generic mpl `Artist` methods on a bound handle class.
/// `cls` is the already-registered class object (fetched via
/// `m.attr("Name")`); only missing names are added.
template<typename T>
void defArtistAPI(const py::object& cls) {
    auto def = [&](const char* name, auto&& f, auto&&... extra) {
        if (!py::hasattr(cls, name)) {
            // InstanceMethod so `obj.m(...)` binds the handle as the
            // first (self) argument — plain setattr'd cpp_functions
            // don't implement the descriptor protocol.
            py::object cf = py::cpp_function(
                std::forward<decltype(f)>(f), py::arg("self"),
                std::forward<decltype(extra)>(extra)...);
            cls.attr(name) = py::reinterpret_steal<py::object>(
                PyInstanceMethod_New(cf.ptr()));
        }
    };
    auto defProp = [&](const char* name, auto&& get, auto&& set) {
        if (!py::hasattr(cls, name)) {
            const auto propType = py::reinterpret_borrow<py::object>(
                reinterpret_cast<PyObject*>(&PyProperty_Type));
            cls.attr(name) = propType(
                py::cpp_function(std::forward<decltype(get)>(get)),
                py::cpp_function(std::forward<decltype(set)>(set)));
        }
    };

    // ── figure / axes wiring ─────────────────────────────────────
    def("get_figure", [](T& t) -> py::object {
        auto o = artistOwner(t);
        return o ? py::cast(o) : py::none();
    });
    def("set_figure", [](T& t, std::shared_ptr<PyFigure> f) {
        if constexpr (requires { t.owner = f; }) {
            if (f) t.owner = f;
        }
        artistTouch(t);
    }, py::arg("fig"));
    def("is_figure_set", [](T& t) {
        return static_cast<bool>(artistOwner(t));
    });
    def("get_axes", [](T& t) -> py::object {
        if (auto* ax = artistAxes(t)) {
            if (auto o = artistOwner(t)) return py::cast(PyAxes{o, ax});
        }
        return py::none();
    });
    def("set_axes", [](T& t, const PyAxes& a) {
        if constexpr (requires { t.ax = a.ax; }) {
            if (a.ax) {
                t.ax = a.ax;
                if constexpr (requires { t.owner = a.owner; })
                    if (a.owner) t.owner = a.owner;
            }
        }
        artistTouch(t);
    }, py::arg("axes"));
    defProp("figure", [](T& t) -> py::object {
                auto o = artistOwner(t);
                return o ? py::cast(o) : py::none();
            },
            [](T& t, std::shared_ptr<PyFigure> f) {
                if constexpr (requires { t.owner = f; })
                    if (f) t.owner = f;
            });
    defProp("axes", [](T& t) -> py::object {
                if (auto* ax = artistAxes(t))
                    if (auto o = artistOwner(t))
                        return py::cast(PyAxes{o, ax});
                return py::object(py::none());
            },
            [](T& t, const PyAxes& a) {
                if constexpr (requires { t.ax = a.ax; }) {
                    if (a.ax) t.ax = a.ax;
                    if constexpr (requires { t.owner = a.owner; })
                        if (a.owner) t.owner = a.owner;
                }
            });

    // ── free-form artist properties (props_-backed) ─────────────
    def("get_label", [](T& t) {
        return aProp(t.props_, "label", py::str(""));
    });
    def("set_label", [](T& t, const py::object& s) {
        t.props_["label"] = s;
        artistTouch(t);
    }, py::arg("s"));
    defProp("label", [](T& t) { return aProp(t.props_, "label", py::str("")); },
            [](T& t, const py::object& s) { t.props_["label"] = s; });
    def("get_gid", [](T& t) { return aProp(t.props_, "gid", py::str("")); });
    def("set_gid", [](T& t, const py::object& g) {
        t.props_["gid"] = g;
        artistTouch(t);
    }, py::arg("gid"));
    def("get_url", [](T& t) { return aProp(t.props_, "url", py::str("")); });
    def("set_url", [](T& t, const py::object& u) {
        t.props_["url"] = u;
        artistTouch(t);
    }, py::arg("url"));
    def("get_urls", [](T& t) {
        return aProp(t.props_, "urls", py::list());
    });
    def("set_urls", [](T& t, const py::object& u) {
        t.props_["urls"] = u;
        artistTouch(t);
    }, py::arg("urls"));
    def("get_picker", [](T& t) {
        return aProp(t.props_, "picker", py::none());
    });
    def("set_picker", [](T& t, const py::object& p) {
        t.props_["picker"] = p;
    }, py::arg("picker"));
    def("pickable", [](T& t) {
        return t.props_.contains("picker") && !t.props_["picker"].is_none();
    });
    def("pick", [](T& t) { artistTouch(t); });
    def("set_pickradius", [](T& t, float r) {
        t.props_["pickradius"] = py::float_(r);
    }, py::arg("r"));
    def("get_pickradius", [](T& t) {
        return aProp(t.props_, "pickradius", py::float_(15.0));
    });
    def("get_snap", [](T& t) {
        return aProp(t.props_, "snap", py::none());
    });
    def("set_snap", [](T& t, const py::object& s) {
        t.props_["snap"] = s;
        artistTouch(t);
    }, py::arg("s"));
    def("get_sketch_params", [](T& t) {
        return aProp(t.props_, "sketch_params",
                     py::make_tuple(py::none(), py::none(), py::none()));
    });
    def("set_sketch_params", [](T& t, const py::object& scale,
                                const py::object& length,
                                const py::object& randomness) {
        t.props_["sketch_params"] = py::make_tuple(scale, length, randomness);
        artistTouch(t);
    }, py::arg("scale") = py::none(), py::arg("length") = py::none(),
       py::arg("randomness") = py::none());
    def("get_path_effects", [](T& t) {
        return aProp(t.props_, "path_effects", py::list());
    });
    def("set_path_effects", [](T& t, const py::object& e) {
        t.props_["path_effects"] = e;
        artistTouch(t);
    }, py::arg("path_effects"));
    def("get_rasterized", [](T& t) {
        return aProp(t.props_, "rasterized", py::none());
    });
    def("set_rasterized", [](T& t, const py::object& r) {
        t.props_["rasterized"] = r;
        artistTouch(t);
    }, py::arg("rasterized"));
    def("get_animated", [](T& t) {
        return aProp(t.props_, "animated", py::bool_(false));
    });
    def("set_animated", [](T& t, bool b) {
        t.props_["animated"] = py::bool_(b);
        if (auto* p = artistPlot(t)) p->animated = b;
    }, py::arg("b"));
    def("get_alpha", [](T& t) {
        return aProp(t.props_, "alpha", py::none());
    });
    def("set_alpha", [](T& t, const py::object& a) {
        t.props_["alpha"] = a;
        artistTouch(t);
    }, py::arg("alpha"));
    def("get_visible", [](T& t) {
        return aProp(t.props_, "visible", py::bool_(true));
    });
    def("set_visible", [](T& t, bool b) {
        t.props_["visible"] = py::bool_(b);
        if (auto* p = artistPlot(t)) { p->visible = b; p->touch(); }
        else artistTouch(t);
    }, py::arg("b"));
    def("get_zorder", [](T& t) {
        return aProp(t.props_, "zorder",
                     py::float_(artistZorderDefault(t)));
    });
    def("set_zorder", [](T& t, const py::object& z) {
        t.props_["zorder"] = z;
        artistTouch(t);
    }, py::arg("level"));
    // mpl Artist.zorder property — delegates to whichever get/set the
    // class resolved (native or props_-backed).
    defProp("zorder",
            [](const py::object& self) {
                return self.attr("get_zorder")();
            },
            [](const py::object& self, const py::object& v) {
                self.attr("set_zorder")(v);
            });
    def("get_mouseover", [](T& t) {
        return aProp(t.props_, "mouseover", py::bool_(false));
    });
    def("set_mouseover", [](T& t, bool b) {
        t.props_["mouseover"] = py::bool_(b);
    }, py::arg("mouseover"));
    defProp("mouseover", [](T& t) {
                return aProp(t.props_, "mouseover", py::bool_(false));
            },
            [](T& t, bool b) { t.props_["mouseover"] = py::bool_(b); });
    def("get_in_layout", [](T& t) {
        return aProp(t.props_, "in_layout", py::bool_(true));
    });
    def("set_in_layout", [](T& t, bool b) {
        t.props_["in_layout"] = py::bool_(b);
    }, py::arg("in_layout"));
    def("get_agg_filter", [](T& t) {
        return aProp(t.props_, "agg_filter", py::none());
    });
    def("set_agg_filter", [](T& t, const py::object& f) {
        t.props_["agg_filter"] = f;
    }, py::arg("filter_func"));
    defArtistAPI_part2<T>(def, defProp);
}
} // namespace vpbind

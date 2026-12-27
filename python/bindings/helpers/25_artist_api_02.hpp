// Helper module: 25_artist_api_02
#pragma once
#include "24_artist_api_01.hpp"
namespace vpbind {
/// ── mpl Collection extras ──────────────────────────────────────────
/// The facecolors/edgecolors/linewidths/dashes/hatch/offsets surface,
/// backed by `tgt()` (a `plot::Collection&`) where the handle has one
/// and by props_ otherwise.
template<typename T>
void defCollectionAPI(const py::object& cls) {
    auto def = [&](const char* name, auto&& f, auto&&... extra) {
        if (!py::hasattr(cls, name)) {
            py::object cf = py::cpp_function(
                std::forward<decltype(f)>(f), py::arg("self"),
                std::forward<decltype(extra)>(extra)...);
            cls.attr(name) = py::reinterpret_steal<py::object>(
                PyInstanceMethod_New(cf.ptr()));
        }
    };
    def("get_facecolors", [](T& t) {
        if constexpr (requires { t.tgt(); })
            return colorsToPy(t.tgt().faceColors);
        else
            return colorsToPy({});
    });
    def("set_facecolors", [](T& t, const py::object& c) {
        if constexpr (requires { t.tgt(); }) {
            t.tgt().faceColors = toColorVec(c);
            t.touch();
        }
    }, py::arg("c"));
    def("set_facecolor", [](py::object self, const py::object& c) {
        self.attr("set_facecolors")(c);
    }, py::arg("c"));
    def("get_facecolor", [](const py::object& self) {
        return self.attr("get_facecolors")();
    });
    def("get_fc", [](const py::object& self) {
        return self.attr("get_facecolors")();
    });
    def("set_fc", [](py::object self, const py::object& c) {
        self.attr("set_facecolors")(c);
    }, py::arg("c"));
    def("get_edgecolors", [](T& t) {
        if constexpr (requires { t.tgt(); })
            return colorsToPy(t.tgt().edgeColors);
        else
            return colorsToPy({});
    });
    def("set_edgecolors", [](T& t, const py::object& c) {
        if constexpr (requires { t.tgt(); }) {
            if (py::isinstance<py::str>(c) &&
                c.cast<std::string>() == "face") {
                t.tgt().edgeColors = t.tgt().faceColors;
            } else {
                t.tgt().edgeColors = toColorVec(c);
            }
            t.touch();
        }
    }, py::arg("c"));
    def("set_edgecolor", [](py::object self, const py::object& c) {
        self.attr("set_edgecolors")(c);
    }, py::arg("c"));
    def("get_edgecolor", [](const py::object& self) {
        return self.attr("get_edgecolors")();
    });
    def("get_ec", [](const py::object& self) {
        return self.attr("get_edgecolors")();
    });
    def("set_ec", [](py::object self, const py::object& c) {
        self.attr("set_edgecolors")(c);
    }, py::arg("c"));
    def("set_color", [](py::object self, const py::object& c) {
        self.attr("set_facecolors")(c);
        self.attr("set_edgecolors")(c);
    }, py::arg("c"));
    def("get_linewidths", [](T& t) {
        if constexpr (requires { t.tgt(); }) {
            // lineWidths are stored in points (mpl units).
            py::list out;
            for (const float w : t.tgt().lineWidths)
                out.append(w);
            return py::cast<py::object>(out);
        }
        return py::cast<py::object>(
            aProp(t.props_, "linewidths", py::list()));
    });
    def("get_linewidth", [](const py::object& self) {
        return self.attr("get_linewidths")();
    });
    def("set_linewidths", [](T& t, const py::object& w) {
        if constexpr (requires { t.tgt(); }) {
            // mpl linewidths are points — same unit as the native
            // lineWidths (converted to px at render time).
            if (py::isinstance<py::int_>(w) ||
                py::isinstance<py::float_>(w))
                t.tgt().lineWidths = {w.cast<float>()};
            else {
                t.tgt().lineWidths = toFloats(w);
            }
            t.touch();
        } else {
            t.props_["linewidths"] = w;
        }
    }, py::arg("lw"));
    def("set_linewidth", [](py::object self, const py::object& w) {
        self.attr("set_linewidths")(w);
    }, py::arg("lw"));
    def("get_lw", [](const py::object& self) {
        return self.attr("get_linewidths")();
    });
    def("set_lw", [](py::object self, const py::object& w) {
        self.attr("set_linewidths")(w);
    }, py::arg("lw"));
    def("get_linestyle", [](T& t) -> py::object {
        if constexpr (requires { t.tgt(); })
            return py::cast<py::object>(
                py::str(lineStyleToSpec(t.tgt().lineStyle)));
        return aProp(t.props_, "linestyle", py::str("-"));
    });
    def("get_linestyles", [](const py::object& self) {
        py::list out;
        out.append(self.attr("get_linestyle")());
        return out;
    });
    def("set_linestyle", [](T& t, const py::object& ls) {
        if constexpr (requires { t.tgt(); }) {
            if (auto s = plot::lineStyleFromString(
                    ls.cast<std::string>()))
                t.tgt().lineStyle = *s;
            t.touch();
        } else {
            t.props_["linestyle"] = ls;
            artistTouch(t);
        }
    }, py::arg("ls"));
    def("set_linestyles", [](py::object self, const py::object& ls) {
        self.attr("set_linestyle")(ls);
    }, py::arg("ls"));
    def("get_ls", [](const py::object& self) {
        return self.attr("get_linestyle")();
    });
    def("set_ls", [](py::object self, const py::object& ls) {
        self.attr("set_linestyle")(ls);
    }, py::arg("ls"));
    def("get_dashes", [](T& t) {
        py::list out;
        if constexpr (requires { t.tgt(); }) {
            py::list seg;
            for (const float d : t.tgt().dashes) seg.append(d);
            out.append(py::make_tuple(0.0f, seg));
        } else if (t.props_.contains("dashes")) {
            out.append(py::make_tuple(0.0f, t.props_["dashes"]));
        }
        return out;
    });
    def("set_dashes", [](T& t, const py::object& ls) {
        if constexpr (requires { t.tgt(); }) {
            if (py::isinstance<py::sequence>(ls) ||
                py::isinstance<py::array>(ls))
                t.tgt().dashes = toFloats(ls);
            else if (auto s = plot::lineStyleFromString(
                         ls.cast<std::string>()))
                t.tgt().lineStyle = *s;
            t.touch();
        } else {
            t.props_["dashes"] = ls;
            artistTouch(t);
        }
    }, py::arg("ls"));
    def("get_antialiased", [](T& t) {
        return aProp(t.props_, "antialiased", py::bool_(true));
    });
    def("get_antialiaseds", [](const py::object& self) {
        py::list out;
        out.append(self.attr("get_antialiased")());
        return out;
    });
    def("set_antialiased", [](T& t, const py::object& a) {
        t.props_["antialiased"] = a;
        artistTouch(t);
    }, py::arg("aa"));
    def("set_antialiaseds", [](py::object self, const py::object& a) {
        self.attr("set_antialiased")(a);
    }, py::arg("aa"));
    def("get_aa", [](const py::object& self) {
        return self.attr("get_antialiased")();
    });
    def("set_aa", [](py::object self, const py::object& a) {
        self.attr("set_antialiased")(a);
    }, py::arg("aa"));
    def("get_capstyle", [](T& t) {
        return aProp(t.props_, "capstyle", py::str("butt"));
    });
    def("set_capstyle", [](T& t, const std::string& s) {
        t.props_["capstyle"] = py::str(s);
        artistTouch(t);
    }, py::arg("cs"));
    def("get_joinstyle", [](T& t) {
        return aProp(t.props_, "joinstyle", py::str("round"));
    });
    def("set_joinstyle", [](T& t, const std::string& s) {
        t.props_["joinstyle"] = py::str(s);
        artistTouch(t);
    }, py::arg("js"));
    def("get_hatch", [](T& t) -> py::object {
        if constexpr (requires { t.tgt(); }) {
            if (!t.tgt().hatch.empty())
                return py::cast<py::object>(py::str(t.tgt().hatch));
        }
        return aProp(t.props_, "hatch", py::none());
    });
    def("set_hatch", [](T& t, const py::object& h) {
        if constexpr (requires { t.tgt(); }) {
            t.tgt().hatch = h.is_none() ? "" : h.cast<std::string>();
            t.touch();
        } else {
            t.props_["hatch"] = h;
        }
    }, py::arg("hatch"));
    def("get_hatch_linewidth", [](T& t) {
        return aProp(t.props_, "hatch_linewidth", py::float_(1.0));
    });
    def("set_hatch_linewidth", [](T& t, float w) {
        t.props_["hatch_linewidth"] = py::float_(w);
    }, py::arg("lw"));
    def("get_fill", [](T& t) {
        if constexpr (requires { t.tgt(); })
            return !t.tgt().faceColors.empty() &&
                   t.tgt().faceColors[0].a > 0;
        return true;
    });
    def("get_offsets", [](T& t) {
        py::list out;
        if constexpr (requires { t.tgt(); })
            for (const auto& o : t.tgt().offsets)
                out.append(py::make_tuple(o.x, o.y));
        return out;
    });
    def("set_offsets", [](T& t, const py::object& offs) {
        if constexpr (requires { t.tgt(); }) {
            std::vector<plot::Point2D> pts;
            for (const auto h : py::cast<py::sequence>(offs)) {
                auto p = toFloats(
                    py::reinterpret_borrow<py::object>(h));
                if (p.size() >= 2) pts.push_back({p[0], p[1]});
            }
            t.tgt().offsets = std::move(pts);
            t.touch();
        }
    }, py::arg("offs"));
    def("get_offset_transform", [](T& t) -> py::object {
        if constexpr (requires { t.tgt(); }) {
            if (t.tgt().offsetTransform)
                return py::cast(t.tgt().offsetTransform);
        }
        return aProp(t.props_, "offset_transform", py::none());
    });
    def("set_offset_transform", [](T& t, const py::object& tr) {
        if constexpr (requires { t.tgt(); }) {
            if (tr.is_none()) {
                t.tgt().offsetTransform.reset();
            } else {
                t.tgt().offsetTransform =
                    tr.cast<std::shared_ptr<plot::Transform>>();
            }
            t.touch();
        } else {
            t.props_["offset_transform"] = tr;
        }
    }, py::arg("transOffset"));
    def("get_transOffset", [](const py::object& self) {
        return self.attr("get_offset_transform")();
    });
    def("set_transOffset", [](py::object self, const py::object& tr) {
        self.attr("set_offset_transform")(tr);
    }, py::arg("transOffset"));
    def("get_transforms", [](T& t) {
        py::list out;
        if constexpr (requires {
                          dynamic_cast<plot::PathCollection*>(&t.tgt());
                      }) {
            if (auto* pc =
                    dynamic_cast<plot::PathCollection*>(&t.tgt()))
                for (const auto& tr : pc->transforms)
                    out.append(py::cast(tr));
        }
        return out;
    });
    def("get_paths", [](T& t) {
        py::list out;
        if constexpr (requires {
                          dynamic_cast<plot::PathCollection*>(&t.tgt());
                      }) {
            if (auto* pc =
                    dynamic_cast<plot::PathCollection*>(&t.tgt()))
                out.append(py::cast(pc->path));
        }
        return out;
    });
    def("set_paths", [](T& t, const py::args& args) {
        if constexpr (requires {
                          dynamic_cast<plot::PathCollection*>(&t.tgt());
                      }) {
            if (auto* pc =
                    dynamic_cast<plot::PathCollection*>(&t.tgt())) {
                if (!args.empty()) {
                    auto seq = py::cast<py::sequence>(
                        py::reinterpret_borrow<py::object>(args[0]));
                    if (seq.size() > 0)
                        pc->path = py::cast<plot::Path>(
                            py::reinterpret_borrow<py::object>(
                                seq[0]));
                    pc->markTemplateDirty();
                }
            }
        }
    });
    def("legend_elements", [](T&) {
        return py::make_tuple(py::list(), py::list());
    });
    def("get_datalim", [](T& t, const py::object&) {
        PyBbox b = PyBbox::null();
        if constexpr (requires { t.tgt(); }) {
            for (const auto& o : t.tgt().offsets) {
                b.x0 = std::min(b.x0, double(o.x));
                b.x1 = std::max(b.x1, double(o.x));
                b.y0 = std::min(b.y0, double(o.y));
                b.y1 = std::max(b.y1, double(o.y));
            }
        }
        return py::cast(b);
    }, py::arg("transData") = py::none());
}
} // namespace vpbind

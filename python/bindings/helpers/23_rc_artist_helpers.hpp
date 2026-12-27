// Helper module: 23_rc_artist_helpers
#pragma once
#include "22_scatter_state.hpp"
namespace vpbind {
template<typename T>
inline void defArtistAPI_part2(auto&& def, auto&& defProp) {
    // ── clipping ─────────────────────────────────────────────────
    def("get_clip_on", [](T& t) {
        return aProp(t.props_, "clip_on", py::bool_(true));
    });
    def("set_clip_on", [](T& t, bool b) {
        t.props_["clip_on"] = py::bool_(b);
        artistTouch(t);
    }, py::arg("b"));
    def("get_clip_box", [](T& t) {
        return aProp(t.props_, "clip_box", py::none());
    });
    def("set_clip_box", [](T& t, const py::object& b) {
        t.props_["clip_box"] = b;
        artistTouch(t);
    }, py::arg("clipbox"));
    def("get_clip_path", [](T& t) {
        return aProp(t.props_, "clip_path", py::none());
    });
    def("set_clip_path", [](T& t, const py::args& args,
                          const py::kwargs& kw) {
        t.props_["clip_path"] =
            args.empty() ? py::none() : py::cast<py::object>(args[0]);
        artistTouch(t);
    });
    def("get_transformed_clip_path_and_affine", [](T& t) {
        return aProp(t.props_, "clip_path", py::none());
    });

    // ── transforms / extents ─────────────────────────────────────
    def("get_transform", [](T& t) {
        return aProp(t.props_, "transform", py::none());
    });
    def("set_transform", [](T& t, const py::object& tr) {
        t.props_["transform"] = tr;
        artistTouch(t);
    }, py::arg("t"));
    def("is_transform_set", [](T& t) {
        return t.props_.contains("transform") &&
               !t.props_["transform"].is_none();
    });
    def("get_window_extent", [](T& t, const py::object&) {
        return py::cast(PyBbox{0, 0, 0, 0});
    }, py::arg("renderer") = py::none());
    def("get_tightbbox", [](T& t, const py::object&, bool) -> py::object {
        return aProp(t.props_, "tightbbox", py::none());
    }, py::arg("renderer") = py::none(), py::arg("for_layout_only") = false);
    def("get_datalim", [](T& t, const py::object&) {
        if (auto* ax = artistAxes(t)) {
            const auto& dl = ax->dataLim();
            return py::cast(
                PyBbox{dl.x.min, dl.y.min, dl.x.max, dl.y.max});
        }
        return py::cast(PyBbox{});
    }, py::arg("transData") = py::none());

    // ── stale / callbacks ────────────────────────────────────────
    def("pchanged", [](T&) {});
    def("is_stale", [](T& t) {
        return aProp(t.props_, "stale", py::bool_(true));
    });
    defProp("stale", [](T& t) {
                return aProp(t.props_, "stale", py::bool_(true));
            },
            [](T& t, bool b) { t.props_["stale"] = py::bool_(b); });
    def("add_callback", [](T& t, const py::object& func) {
        if (!t.props_.contains("_cbs")) t.props_["_cbs"] = py::dict();
        py::dict cbs = py::cast<py::dict>(t.props_["_cbs"]);
        int cid = 0;
        while (cbs.contains(py::int_(cid))) ++cid;
        cbs[py::int_(cid)] = func;
        return cid;
    }, py::arg("func"));
    def("remove_callback", [](T& t, int oid) {
        if (t.props_.contains("_cbs"))
            py::cast<py::dict>(t.props_["_cbs"]).attr("pop")(oid);
    }, py::arg("oid"));

    // ── contains / picking ───────────────────────────────────────
    def("contains", [](T& t, const py::object& ev) {
        // mpl: transform event display px → data coords, hit-test the
        // artist. Plot-backed handles use the native hit test.
        if (auto* p = artistPlot(t)) {
            if (auto* ax = artistAxes(t)) {
                try {
                    const float x = ev.attr("x").cast<float>();
                    const float y = ev.attr("y").cast<float>();
                    const auto& r = ax->rect;
                    const float fx =
                        r.width > 0 ? (x - r.x) / float(r.width) : 0;
                    const float fy =
                        r.height > 0
                            ? 1.0f - (y - r.y) / float(r.height)
                            : 0;
                    if (p->contains(*ax, ax->fractionToData({fx, fy})))
                        return py::make_tuple(true, py::dict());
                } catch (const py::error_already_set&) {
                }
            }
        }
        return py::make_tuple(false, py::dict());
    }, py::arg("mouseevent"));
    def("containsx", [](T&, const py::object&) { return false; },
        py::arg("mouseevent"));
    def("containsy", [](T&, const py::object&) { return false; },
        py::arg("mouseevent"));
    def("get_cursor_data", [](T&, const py::object&) -> py::object {
        return py::none();
    }, py::arg("event"));
    def("format_cursor_data", [](T&, const py::object& data) {
        return std::format("[{}]", py::str(data).cast<std::string>());
    }, py::arg("data"));

    // ── introspection / housekeeping ─────────────────────────────
    def("get_children", [](T&) { return py::list(); });
    def("findobj", [](const py::object& self, const py::object& match,
                      bool includeSelf, bool) {
        py::list out;
        auto test = [&](const py::object& o) {
            if (match.is_none()) return true;
            if (py::isinstance<py::type>(match))
                return py::isinstance(o, match);
            if (py::hasattr(match, "__call__"))
                return match(o).cast<bool>();
            return false;
        };
        if (includeSelf && test(self)) out.append(self);
        if (py::hasattr(self, "get_children")) {
            for (auto h : self.attr("get_children")()) {
                py::object c = py::reinterpret_borrow<py::object>(h);
                if (test(c)) out.append(c);
            }
        }
        return out;
    }, py::arg("match") = py::none(), py::arg("include_self") = true,
       py::arg("recurse") = true);
    def("have_units", [](T&) { return false; });
    def("convert_xunits", [](T&, const py::object& d) { return d; },
        py::arg("x"));
    def("convert_yunits", [](T&, const py::object& d) { return d; },
        py::arg("y"));
    defProp("sticky_edges", [](T& t) {
                if (t.props_.contains("sticky_edges"))
                    return py::cast<py::object>(t.props_["sticky_edges"]);
                auto se = py::cast(PyStickyEdges{artistOwner(t)});
                t.props_["sticky_edges"] = se;
                return se;
            },
            [](T& t, const PyStickyEdges& se) {
                t.props_["sticky_edges"] = py::cast(se);
            });
    def("draw", [](T& t, const py::object&) {
        if (auto o = artistOwner(t)) o->fig().markStale();
    }, py::arg("renderer") = py::none());
    def("remove", [](T& t) {
        artistTouch(t);
        t.props_["_removed"] = py::bool_(true);
    });

    // ── bulk property access (mpl `set`/`update`/`update_from`) ──
    def("set", [](const py::object& self, const py::kwargs& kw) {
        for (const auto& [k, v] : kw) {
            const std::string key = k.cast<std::string>();
            const std::string name = "set_" + key;
            if (!py::hasattr(self, name.c_str()))
                throw py::attribute_error(std::format(
                    "{} object has no property '{}'",
                    py::str(self.attr("__class__").attr("__name__"))
                        .cast<std::string>(),
                    key));
            self.attr(name.c_str())(v);
        }
    });
    def("update", [](const py::object& self, const py::dict& props) {
        for (const auto& [k, v] : props) {
            const std::string name =
                "set_" + k.cast<std::string>();
            if (!py::hasattr(self, name.c_str()))
                throw py::attribute_error(std::format(
                    "unknown property '{}'", k.cast<std::string>()));
            self.attr(name.c_str())(v);
        }
    }, py::arg("props"));
    def("update_from", [](const py::object& self, const py::object& other) {
        self.attr("update")(other.attr("properties")());
    }, py::arg("other"));
    def("properties", [](const py::object& self) {
        // mpl Artist.properties — the kwarg dict reflecting the
        // artist's current get_* values.
        py::dict d;
        const char* keys[] = {"label",  "gid",      "url",
                              "picker", "snap",     "sketch_params",
                              "path_effects",       "rasterized",
                              "animated", "alpha",  "visible",
                              "zorder", "mouseover", "in_layout",
                              "clip_on", "clip_box", "clip_path",
                              "agg_filter", "transform"};
        for (const char* k : keys) {
            const std::string g = std::format("get_{}", k);
            if (py::hasattr(self, g.c_str()))
                d[k] = self.attr(g.c_str())();
        }
        return d;
    });
    def("set_props", [](const py::object& self, const py::kwargs& kw) {
        self.attr("set")(**kw);
    });
}
/// Wrap an IPlot* child in the right mpl-style handle (used by plot
/// methods returning artists and by introspection like ax.artists).
// ── Channel artists (mpl container children) ────────────────────────
/// A channel artist is a virtual sub-artist of a composite plot —
/// e.g. ErrorbarContainer's data_line / caplines / barlinecols or
/// StemContainer's markerline / stemlines / baseline. Style mutations
/// route through `channel` to the matching native config field.
inline PyArtist channelArtist(const std::shared_ptr<PyFigure>& owner,
                              plot::Axes* ax, plot::IPlot* p,
                              std::string ch) {
    PyArtist a{owner, ax, p, nullptr, std::move(ch)};
    return a;
}
/// The native Color slot a channel artist writes to, or nullptr when
/// the channel/plot combination has none.
inline plot::Color* channelColor(PyArtist& a) {
    if (a.channel.empty()) return nullptr;
    if (auto* p = dynamic_cast<plot::ErrorbarPlot*>(a.artist)) {
        if (a.channel == "data_line") return &p->config().color;
        return &p->config().errorbarColor;  // caplines, barlinecols
    }
    if (auto* p = dynamic_cast<plot::StemPlot*>(a.artist)) {
        if (a.channel == "markerline") return &p->config().markerColor;
        if (a.channel == "baseline")   return &p->config().baselineColor;
        return &p->config().lineColor;      // stemlines
    }
    if (auto* p = dynamic_cast<plot::BarPlot*>(a.artist)) {
        if (a.channel.rfind("bar:", 0) == 0) {
            size_t i = std::stoul(a.channel.substr(4));
            auto& d = p->mutableData();
            if (d.colors.size() < d.heights.size()) {
                plot::Color def =
                    d.colors.empty()
                        ? plot::Color::fromRgba8(31, 119, 180)
                        : d.colors.back();
                d.colors.assign(d.heights.size(), def);
            }
            if (i < d.colors.size()) return &d.colors[i];
        }
    }
    if (auto* p = dynamic_cast<plot::StreamPlot*>(a.artist)) {
        // mpl StreamplotSet: lines → LineCollection color, arrows →
        // PatchCollection (arrowheads follow the line color here).
        if (a.channel == "lines" || a.channel == "arrows")
            return &p->mutableConfig().color;
    }
    if (auto* p = dynamic_cast<plot::BarbsPlot*>(a.artist)) {
        if (a.channel == "barbs") return &p->mutableConfig().color;
    }
    return nullptr;
}
/// The native line-width slot a channel artist writes to.
inline float* channelWidth(PyArtist& a) {
    if (a.channel.empty()) return nullptr;
    if (auto* p = dynamic_cast<plot::ErrorbarPlot*>(a.artist)) {
        if (a.channel == "data_line") return &p->config().lineWidth;
        return &p->config().errorbarWidth;
    }
    if (auto* p = dynamic_cast<plot::StemPlot*>(a.artist)) {
        if (a.channel == "markerline") return nullptr;
        if (a.channel == "baseline") return &p->config().baselineWidth;
        return &p->config().lineWidth;
    }
    if (auto* p = dynamic_cast<plot::StreamPlot*>(a.artist)) {
        if (a.channel == "lines" || a.channel == "arrows")
            return &p->mutableConfig().lineWidth;
    }
    if (auto* p = dynamic_cast<plot::BarbsPlot*>(a.artist)) {
        if (a.channel == "barbs") return &p->mutableConfig().lineWidth;
    }
    return nullptr;
}
/// mpl child remove(): hide just this component when the native plot
/// supports it, else fall back to a transparent color.
inline void channelRemove(PyArtist& a) {
    if (auto* p = dynamic_cast<plot::ErrorbarPlot*>(a.artist)) {
        if (a.channel == "data_line") {
            p->config().drawLine = false;
            p->config().drawMarker = false;
        } else if (a.channel == "caplines") {
            p->config().drawCaps = false;
        } else {
            p->config().xerr.clear();
            p->config().yerr.clear();
            p->config().xerrLower.clear();
            p->config().xerrUpper.clear();
            p->config().yerrLower.clear();
            p->config().yerrUpper.clear();
        }
        a.artist->touch();
        return;
    }
    if (auto* p = dynamic_cast<plot::StemPlot*>(a.artist)) {
        if (a.channel == "markerline")
            p->config().markers = false;
        else if (a.channel == "baseline")
            p->config().showBaseline = false;
        else
            p->config().lineColor.a = 0;
        a.artist->touch();
        return;
    }
    a.props_["visible"] = py::bool_(false);
}
} // namespace vpbind

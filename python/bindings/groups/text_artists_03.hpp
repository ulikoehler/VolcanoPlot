// text_artists bindings — generated part 03
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void text_artists_006(py::class_<PyBarbs>& cls_text_artists_6) {
    cls_text_artists_6.def("set_visible",
             [](PyBarbs& b, bool v) {
                 b.barbs->visible = v; b.barbs->touch();
             });
    cls_text_artists_6.def("get_visible",
             [](const PyBarbs& b) { return b.barbs->visible; });
    cls_text_artists_6.def("set_zorder",
             [](PyBarbs& b, float z) {
                 b.barbs->zorder = z; b.barbs->touch();
             });
    cls_text_artists_6.def("get_zorder",
             [](const PyBarbs& b) { return b.barbs->zorder; });
    cls_text_artists_6.def("remove", [](PyBarbs& b) {
                 if (auto o = detachArtist(*b.owner, b.barbs))
                     b.owned = std::move(o);
             });
        // mpl Barbs kwargs mirrored as property accessors.
    cls_text_artists_6.def("set_color",
             [](PyBarbs& b, const py::object& c) {
                 b.barbs->mutableConfig().color = parseColor(c);
                 b.barbs->touch();
             },
             py::arg("color"));
    cls_text_artists_6.def("get_color",
             [](const PyBarbs& b) {
                 return colorToPy(b.barbs->config().color);
             });
    cls_text_artists_6.def("set_linewidth",
             [](PyBarbs& b, float w) {
                 b.barbs->mutableConfig().lineWidth = w;
                 b.barbs->touch();
             },
             py::arg("w"));
    cls_text_artists_6.def("get_linewidth",
             [](const PyBarbs& b) {
                 return b.barbs->config().lineWidth;
             });
    cls_text_artists_6.def_property("length",
                      [](const PyBarbs& b) {
                          return b.barbs->config().length;
                      },
                      [](PyBarbs& b, float v) {
                          b.barbs->mutableConfig().length = v;
                          b.barbs->touch();
                      });
    cls_text_artists_6.def_property("flip",
                      [](const PyBarbs& b) {
                          return b.barbs->config().flip;
                      },
                      [](PyBarbs& b, bool v) {
                          b.barbs->mutableConfig().flip = v;
                          b.barbs->touch();
                      });
    cls_text_artists_6.def_property("rounding",
                      [](const PyBarbs& b) {
                          return b.barbs->config().rounding;
                      },
                      [](PyBarbs& b, bool v) {
                          b.barbs->mutableConfig().rounding = v;
                          b.barbs->touch();
                      });
    cls_text_artists_6.def("get_label",
             [](const PyBarbs& b) { return b.barbs->config().label; });
    cls_text_artists_6.def("set_label",
             [](PyBarbs& b, const std::string& l) {
                 b.barbs->mutableConfig().label = l;
                 b.barbs->touch();
             },
             py::arg("s"));
}

inline void text_artists_007(py::class_<PyStreamplotSet>& cls_text_artists_7) {
    cls_text_artists_7.def_property_readonly("lines",
                               [](PyStreamplotSet& s) {
                                   return channelArtist(s.owner, s.ax,
                                                        s.sp, "lines");
                               });
    cls_text_artists_7.def_property_readonly("arrows",
                               [](PyStreamplotSet& s) {
                                   return channelArtist(s.owner, s.ax,
                                                        s.sp, "arrows");
                               });
    cls_text_artists_7.def("set_visible",
             [](PyStreamplotSet& s, bool v) {
                 s.sp->visible = v; s.sp->touch();
             });
    cls_text_artists_7.def("get_visible",
             [](const PyStreamplotSet& s) { return s.sp->visible; });
    cls_text_artists_7.def("set_zorder",
             [](PyStreamplotSet& s, float z) {
                 s.sp->zorder = z; s.sp->touch();
             });
    cls_text_artists_7.def("get_zorder",
             [](const PyStreamplotSet& s) { return s.sp->zorder; });
    cls_text_artists_7.def("remove", [](PyStreamplotSet& s) {
                 if (auto o = detachArtist(*s.owner, s.sp))
                     s.owned = std::move(o);
             });
    cls_text_artists_7.def("set_color",
             [](PyStreamplotSet& s, const py::object& c) {
                 s.sp->mutableConfig().color = parseColor(c);
                 s.sp->touch();
             },
             py::arg("color"));
    cls_text_artists_7.def("get_color",
             [](const PyStreamplotSet& s) {
                 return colorToPy(s.sp->config().color);
             });
    cls_text_artists_7.def("set_linewidth",
             [](PyStreamplotSet& s, float w) {
                 s.sp->mutableConfig().lineWidth = w;
                 s.sp->touch();
             },
             py::arg("w"));
    cls_text_artists_7.def("get_linewidth",
             [](const PyStreamplotSet& s) {
                 return s.sp->config().lineWidth;
             });
    cls_text_artists_7.def_property("arrowsize",
                      [](const PyStreamplotSet& s) {
                          return s.sp->config().arrowsize;
                      },
                      [](PyStreamplotSet& s, float v) {
                          s.sp->mutableConfig().arrowsize = v;
                          s.sp->touch();
                      });
    cls_text_artists_7.def("get_label",
             [](const PyStreamplotSet& s) {
                 return s.sp->config().label;
             });
    cls_text_artists_7.def("set_label",
             [](PyStreamplotSet& s, const std::string& l) {
                 s.sp->mutableConfig().label = l;
                 s.sp->touch();
             },
             py::arg("s"));
}

inline void text_artists_008(py::class_<PyArtist>& cls_text_artists_8, py::module_& m) {
    cls_text_artists_8.def("set_visible",
             [](PyArtist& a, bool v) {
                 a.artist->visible = v; a.artist->touch();
             });
    cls_text_artists_8.def("get_visible",
             [](const PyArtist& a) { return a.artist->visible; });
    cls_text_artists_8.def("set_zorder",
             [](PyArtist& a, float z) {
                 a.artist->zorder = z; a.artist->touch();
             });
    cls_text_artists_8.def("get_zorder",
             [](const PyArtist& a) { return a.artist->zorder; });
    cls_text_artists_8.def("set_clip_on",
             [](PyArtist& a, bool v) {
                 a.artist->clipOn = v; a.artist->touch();
             });
    cls_text_artists_8.def("get_clip_on",
             [](const PyArtist& a) { return a.artist->clipOn; });
    cls_text_artists_8.def("get_label",
             [](const PyArtist& a) { return a.artist->label(); });
    cls_text_artists_8.def("remove", [](PyArtist& a) {
                 if (!a.channel.empty()) {
                     channelRemove(a);
                     return;
                 }
                 if (auto o = detachArtist(*a.owner, a.artist))
                     a.owned = std::move(o);
             });
        // ── Channel-artist style routing (container children) ──
    cls_text_artists_8.def("set_color",
             [](PyArtist& a, const py::object& c) {
                 if (auto* col = channelColor(a)) {
                     *col = parseColor(c);
                     a.artist->touch();
                     return;
                 }
                 a.props_["color"] = c;
             },
             py::arg("color"));
    cls_text_artists_8.def("get_color",
             [](PyArtist& a) -> py::object {
                 if (auto* col = channelColor(a))
                     return colorToPy(*col);
                 if (a.props_.contains("color"))
                     return a.props_["color"];
                 return py::none();
             });
    cls_text_artists_8.def("set_linewidth",
             [](PyArtist& a, float w) {
                 if (auto* lw = channelWidth(a)) {
                     *lw = w * pt2px(*a.ax);
                     a.artist->touch();
                     return;
                 }
                 a.props_["linewidth"] = py::float_(w);
             },
             py::arg("linewidth"));
    cls_text_artists_8.def("get_linewidth",
             [](PyArtist& a) -> py::object {
                 if (auto* lw = channelWidth(a))
                     // channel widths are stored in points (mpl).
                     return py::float_(*lw);
                 if (a.props_.contains("linewidth"))
                     return a.props_["linewidth"];
                 return py::none();
             });
    cls_text_artists_8.def("set_linestyle",
             [](PyArtist& a, const py::object& ls) {
                 // Channels store the linestyle request; native dash
                 // support varies by channel.
                 a.props_["linestyle"] = ls;
             },
             py::arg("linestyle"));
    cls_text_artists_8.def("get_linestyle",
             [](const PyArtist& a) -> py::object {
                 if (a.props_.contains("linestyle"))
                     return a.props_["linestyle"];
                 return py::str("-");
             });
    cls_text_artists_8.def("set_ls",
             [](PyArtist& a, const py::object& ls) {
                 a.props_["linestyle"] = ls;
             },
             py::arg("ls"));
    cls_text_artists_8.def("set_marker",
             [](PyArtist& a, const py::object& m) {
                 a.props_["marker"] = m;
             },
             py::arg("marker"));
    cls_text_artists_8.def("set_markersize",
             [](PyArtist& a, float s) {
                 if (auto* p =
                         dynamic_cast<plot::ErrorbarPlot*>(a.artist))
                     p->config().markerSize = s;  // points
                 else if (auto* p =
                              dynamic_cast<plot::StemPlot*>(a.artist))
                     p->config().markerSize = s;  // points
                 a.artist->touch();
             },
             py::arg("markersize"));
    cls_text_artists_8.def("get_xdata",
             [](const PyArtist& a) -> py::object {
                 if (auto* p =
                         dynamic_cast<plot::ErrorbarPlot*>(a.artist))
                     return py::cast(p->xs());
                 if (auto* p =
                         dynamic_cast<plot::StemPlot*>(a.artist))
                     return py::cast(p->xs());
                 return py::none();
             });
    cls_text_artists_8.def("get_ydata",
             [](const PyArtist& a) -> py::object {
                 if (auto* p =
                         dynamic_cast<plot::ErrorbarPlot*>(a.artist))
                     return py::cast(p->ys());
                 if (auto* p =
                         dynamic_cast<plot::StemPlot*>(a.artist))
                     return py::cast(p->ys());
                 return py::none();
             });
}

} // namespace vpbind

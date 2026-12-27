// containers bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void containers_001(py::class_<PyGrouperView>& cls_containers_1) {
    cls_containers_1.def("joined",
             [](const PyGrouperView& g, PyAxes& a, PyAxes& b) {
                 auto grp = a.ax == g.ax ? g.group()
                          : b.ax == g.ax ? (g.xaxis ? b.ax->sharedX()
                                                    : b.ax->sharedY())
                                         : g.group();
                 auto isIn = [&](plot::Axes* t) {
                     return t == g.ax ||
                            std::ranges::find(grp, t) != grp.end();
                 };
                 return isIn(a.ax) && isIn(b.ax);
             },
             py::arg("a"), py::arg("b"));
    cls_containers_1.def("get_siblings",
             [](const PyGrouperView& g, const PyAxes& a) {
                 py::list out;
                 out.append(py::cast(PyAxes{g.owner, g.ax}));
                 for (auto* s : g.group())
                     out.append(py::cast(PyAxes{g.owner, s}));
                 return out;
             },
             py::arg("a"));
    cls_containers_1.def("__iter__",
             [](const PyGrouperView& g) {
                 py::list out;
                 out.append(py::cast(PyAxes{g.owner, g.ax}));
                 for (auto* s : g.group())
                     out.append(py::cast(PyAxes{g.owner, s}));
                 return py::iter(out);
             });
}

inline void containers_002(py::class_<PyStickyEdges>& cls_containers_2) {
    cls_containers_2.def_property("x",
             [](const PyStickyEdges& s) {
                 return py::cast(s.e->x);
             },
             [](PyStickyEdges& s, const py::object& v) {
                 s.e->x = toFloats(v);
             });
    cls_containers_2.def_property("y",
             [](const PyStickyEdges& s) {
                 return py::cast(s.e->y);
             },
             [](PyStickyEdges& s, const py::object& v) {
                 s.e->y = toFloats(v);
             });
}

inline void containers_003(py::class_<PyBarContainer>& cls_containers_3) {
    cls_containers_3.def_property_readonly("patches",
             [](PyBarContainer& b) {
                 py::list out;
                 size_t n = b.x.size();
                 for (size_t i = 0; i < n; ++i)
                     out.append(py::cast(
                         channelArtist(b.owner, b.ax, b.plot,
                                       std::format("bar:{}", i))));
                 return out;
             });
    cls_containers_3.def_property_readonly("datavalues",
             [](const PyBarContainer& b) { return py::cast(b.heights); });
    cls_containers_3.def_property_readonly("orientation",
             [](const PyBarContainer& b) {
                 return b.horizontal ? "horizontal" : "vertical";
             });
    cls_containers_3.def_readonly("errorbar", &PyBarContainer::errorbar_);
    cls_containers_3.def("get_children",
             [](const py::object& self) {
                 return self.attr("patches");
             });
    cls_containers_3.def("remove", [](PyBarContainer& b) {
                 if (auto o = detachArtist(*b.owner, b.plot))
                     b.owned = std::move(o);
             });
    cls_containers_3.def("__len__", [](const PyBarContainer& b) { return b.x.size(); });
    cls_containers_3.def("__iter__",
             [](const py::object& self) {
                 return py::iter(self.attr("patches"));
             });
    cls_containers_3.def("__getitem__",
             [](const py::object& self, const py::object& i) {
                 return self.attr("patches").attr("__getitem__")(i);
             });
    cls_containers_3.def("count",
             [](const py::object& self, const py::object& v) {
                 return self.attr("patches").attr("count")(v);
             },
             py::arg("value"));
    cls_containers_3.def("index",
             [](const py::object& self, const py::object& v) {
                 return self.attr("patches").attr("index")(v);
             },
             py::arg("value"));
    cls_containers_3.def("__repr__",
             [](const PyBarContainer& b) {
                 return std::format(
                     "<BarContainer object of {} artists>",
                     b.x.size());
             });
}

inline void containers_004(py::class_<PyErrorbarContainer>& cls_containers_4) {
    cls_containers_4.def_property_readonly("lines",
             [](PyErrorbarContainer& c) {
                 // mpl: (data_line, caplines, barlinecols); caplines
                 // gets 2 entries per error direction when caps are
                 // drawn, barlinecols 1 per direction.
                 py::list caps, cols;
                 auto mk = [&](const char* ch) {
                     return py::cast(
                         channelArtist(c.owner, c.ax, c.plot, ch));
                 };
                 py::object data = mk("data_line");
                 if (c.plot->config().drawCaps) {
                     if (c.hasXerr) {
                         caps.append(mk("caplines"));
                         caps.append(mk("caplines"));
                     }
                     if (c.hasYerr) {
                         caps.append(mk("caplines"));
                         caps.append(mk("caplines"));
                     }
                 }
                 if (c.hasXerr) cols.append(mk("barlinecols"));
                 if (c.hasYerr) cols.append(mk("barlinecols"));
                 return py::make_tuple(data, py::tuple(caps),
                                       py::tuple(cols));
             });
    cls_containers_4.def_readonly("has_xerr", &PyErrorbarContainer::hasXerr);
    cls_containers_4.def_readonly("has_yerr", &PyErrorbarContainer::hasYerr);
    cls_containers_4.def("get_children",
             [](const py::object& self) {
                 // mpl flattens the lines tuple.
                 py::list out;
                 for (auto item : self.attr("lines")) {
                     auto o = py::reinterpret_borrow<py::object>(item);
                     if (py::isinstance<py::tuple>(o))
                         for (auto sub : o)
                             out.append(
                                 py::reinterpret_borrow<py::object>(
                                     sub));
                     else
                         out.append(o);
                 }
                 return out;
             });
    cls_containers_4.def("remove", [](PyErrorbarContainer& c) {
                 if (auto o = detachArtist(*c.owner, c.plot))
                     c.owned = std::move(o);
             });
    cls_containers_4.def("__len__", [](const PyErrorbarContainer&) { return 3; });
    cls_containers_4.def("__iter__",
             [](const py::object& self) {
                 return py::iter(self.attr("lines"));
             });
    cls_containers_4.def("__getitem__",
             [](const py::object& self, const py::object& i) {
                 return self.attr("lines").attr("__getitem__")(i);
             });
    cls_containers_4.def("__repr__",
             [](const PyErrorbarContainer&) {
                 // mpl repr uses len(container) == len(lines) == 3.
                 return std::string("<ErrorbarContainer object of 3 artists>");
             });
}

inline void containers_005(py::class_<PyStemContainer>& cls_containers_5) {
    cls_containers_5.def_property_readonly("markerline",
             [](PyStemContainer& c) {
                 return py::cast(channelArtist(
                     c.owner, c.ax, c.plot, "markerline"));
             });
    cls_containers_5.def_property_readonly("stemlines",
             [](PyStemContainer& c) {
                 return py::cast(channelArtist(
                     c.owner, c.ax, c.plot, "stemlines"));
             });
    cls_containers_5.def_property_readonly("baseline",
             [](PyStemContainer& c) {
                 return py::cast(channelArtist(
                     c.owner, c.ax, c.plot, "baseline"));
             });
    cls_containers_5.def("get_children",
             [](const py::object& self) {
                 py::list out;
                 for (const char* n :
                      {"markerline", "stemlines", "baseline"})
                     out.append(self.attr(n));
                 return out;
             });
    cls_containers_5.def("remove", [](PyStemContainer& c) {
                 if (auto o = detachArtist(*c.owner, c.plot))
                     c.owned = std::move(o);
             });
    cls_containers_5.def("__len__", [](const PyStemContainer&) { return 3; });
    cls_containers_5.def("__iter__",
             [](const py::object& self) {
                 return py::iter(self.attr("get_children")());
             });
    cls_containers_5.def("__getitem__",
             [](const py::object& self, const py::object& i) {
                 return self.attr("get_children")()
                     .attr("__getitem__")(i);
             });
    cls_containers_5.def("__repr__",
             [](const PyStemContainer&) {
                 return "<StemContainer object of 3 artists>";
             });
}

inline void containers_006(py::class_<PyEventCollection>& cls_containers_6) {
    cls_containers_6.def("get_positions",
             [](const PyEventCollection& e) {
                 return py::cast(e.plot->positions(e.row));
             });
    cls_containers_6.def("set_positions",
             [](PyEventCollection& e, const py::object& pos) {
                 e.plot->setPositions(e.row, toFloats(pos));
             },
             py::arg("pos"));
    cls_containers_6.def("add_positions",
             [](PyEventCollection& e, const py::object& pos) {
                 e.plot->appendPositions(e.row, toFloats(pos));
             },
             py::arg("pos"));
    cls_containers_6.def("append_positions",
             [](PyEventCollection& e, const py::object& pos) {
                 e.plot->appendPositions(e.row, toFloats(pos));
             },
             py::arg("pos"));
    cls_containers_6.def("extend_positions",
             [](PyEventCollection& e, const py::object& pos) {
                 e.plot->appendPositions(e.row, toFloats(pos));
             },
             py::arg("pos"));
    cls_containers_6.def("get_orientation",
             [](const PyEventCollection& e) {
                 return e.plot->orientation;
             });
    cls_containers_6.def("set_orientation",
             [](PyEventCollection& e, const std::string& o) {
                 if (o != "horizontal" && o != "vertical")
                     throw std::invalid_argument(
                         "orientation must be 'horizontal' or "
                         "'vertical'");
                 e.plot->orientation = o;
                 e.plot->touch();
             },
             py::arg("orientation"));
    cls_containers_6.def("switch_orientation",
             [](PyEventCollection& e) {
                 e.plot->orientation =
                     e.plot->orientation == "horizontal" ? "vertical"
                                                         : "horizontal";
                 e.plot->touch();
             });
    cls_containers_6.def("is_horizontal",
             [](const PyEventCollection& e) {
                 return e.plot->orientation == "horizontal";
             });
    cls_containers_6.def("get_color",
             [](const PyEventCollection& e) -> py::object {
                 if (e.row < e.plot->colors.size())
                     return colorToPy(e.plot->colors[e.row]);
                 return colorToPy(e.plot->color);
             });
    cls_containers_6.def("set_color",
             [](PyEventCollection& e, const py::object& c) {
                 auto col = parseColor(c);
                 if (e.plot->colors.size() < e.plot->rowCount())
                     e.plot->colors.assign(e.plot->rowCount(),
                                           e.plot->color);
                 e.plot->colors[e.row] = col;
                 e.plot->touch();
             },
             py::arg("color"));
    cls_containers_6.def("get_lineoffset",
             [](const PyEventCollection& e) {
                 return e.row < e.plot->lineoffsets.size()
                            ? e.plot->lineoffsets[e.row]
                            : float(e.row);
             });
    cls_containers_6.def("set_lineoffset",
             [](PyEventCollection& e, float off) {
                 if (e.plot->lineoffsets.size() < e.plot->rowCount()) {
                     e.plot->lineoffsets.resize(e.plot->rowCount());
                     for (size_t i = 0; i < e.plot->rowCount(); ++i)
                         if (e.plot->lineoffsets[i] == 0.0f &&
                             i != 0)
                             e.plot->lineoffsets[i] = float(i);
                 }
                 e.plot->lineoffsets[e.row] = off;
                 e.plot->touch();
             },
             py::arg("offset"));
    cls_containers_6.def("get_linelength",
             [](const PyEventCollection& e) {
                 return e.row < e.plot->linelengths.size()
                            ? e.plot->linelengths[e.row]
                            : 1.0f;
             });
    cls_containers_6.def("set_linelength",
             [](PyEventCollection& e, float len) {
                 if (e.plot->linelengths.size() < e.plot->rowCount())
                     e.plot->linelengths.assign(e.plot->rowCount(),
                                                1.0f);
                 e.plot->linelengths[e.row] = len;
                 e.plot->touch();
             },
             py::arg("linelength"));
    cls_containers_6.def("get_linewidth",
             [](const PyEventCollection& e) {
                 return e.row < e.plot->linewidths.size()
                            ? e.plot->linewidths[e.row]
                            : e.plot->lineWidth;
             });
    cls_containers_6.def("set_linewidth",
             [](PyEventCollection& e, float w) {
                 if (e.plot->linewidths.size() < e.plot->rowCount())
                     e.plot->linewidths.assign(e.plot->rowCount(),
                                              e.plot->lineWidth);
                 e.plot->linewidths[e.row] = w;
                 e.plot->touch();
             },
             py::arg("linewidth"));
    cls_containers_6.def("get_segments",
             [](const PyEventCollection& e) {
                 // mpl EventCollection.get_segments — [[x0,y0],[x1,y1]]
                 // pairs per event.
                 py::list out;
                 float off = e.row < e.plot->lineoffsets.size()
                                 ? e.plot->lineoffsets[e.row]
                                 : float(e.row);
                 float half = (e.row < e.plot->linelengths.size()
                                   ? e.plot->linelengths[e.row]
                                   : 1.0f) *
                              0.5f;
                 bool horiz = e.plot->orientation == "horizontal";
                 for (float p : e.plot->positions(e.row)) {
                     if (horiz)
                         out.append(py::make_tuple(
                             py::make_tuple(p, off - half),
                             py::make_tuple(p, off + half)));
                     else
                         out.append(py::make_tuple(
                             py::make_tuple(off - half, p),
                             py::make_tuple(off + half, p)));
                 }
                 return out;
             });
    cls_containers_6.def("remove", [](PyEventCollection& e) {
                 // mpl removes the whole collection; hide this row's
                 // events by clearing its positions.
                 e.plot->setPositions(e.row, {});
             });
}

} // namespace vpbind

// contour bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void contour_001(py::class_<PyContourSet>& cls_contour_1) {
    cls_contour_1.def("remove", [](PyContourSet& cs) {
                 if (cs.cs && cs.ax) {
                     for (auto& p : cs.ax->plots())
                         if (p.get() == cs.cs) { cs.owned = p; }
                     cs.ax->removePlot(cs.cs);
                     cs.cs = nullptr;
                     cs.ax->touch();
                 }
             });
    cls_contour_1.def("get_figure",
             [](PyContourSet& cs) { return cs.owner; });
    cls_contour_1.def("get_axes",
             [](PyContourSet& cs) { return PyAxes{cs.owner, cs.ax}; });
    cls_contour_1.def_property_readonly("levels",
             [](const PyContourSet& cs) {
                 auto* c = const_cast<PyContourSet&>(cs).cfg();
                 return c ? py::cast(c->levels) : py::object(py::none());
             });
    cls_contour_1.def("get_label",
             [](const PyContourSet& cs) {
                 return cs.cs ? cs.cs->label() : std::string();
             });
    cls_contour_1.def("set_label",
             [](PyContourSet& cs, const std::string& s) {
                 if (auto* p = dynamic_cast<plot::ContourPlot*>(cs.cs))
                     p->setLabel(s);
                 else if (auto* p =
                              dynamic_cast<plot::ContourfPlot*>(cs.cs))
                     p->setLabel(s);
                 cs.touch();
             },
             py::arg("s"));
        // mpl ContourSet.axes / .ax aliases.
    cls_contour_1.def_property_readonly("axes",
                               [](PyContourSet& cs) {
                                   return PyAxes{cs.owner, cs.ax};
                               });
    cls_contour_1.def_property_readonly("ax",
                               [](PyContourSet& cs) {
                                   return PyAxes{cs.owner, cs.ax};
                               });
    cls_contour_1.def_property_readonly("figure",
                               [](PyContourSet& cs) {
                                   return py::cast(cs.owner);
                               });
        // mpl ContourSet.filled — true for contourf results.
    cls_contour_1.def_property_readonly("filled",
                               [](const PyContourSet& cs) {
                                   return dynamic_cast<
                                       plot::ContourfPlot*>(cs.cs) !=
                                       nullptr;
                               });
        // mpl ContourSet.allsegs — list per level of (N,2) polylines.
    cls_contour_1.def_property_readonly("allsegs",
                               [](const PyContourSet& cs) {
                                   py::list out;
                                   auto* cfg =
                                       const_cast<PyContourSet&>(cs)
                                           .cfg();
                                   const size_t nL =
                                       cfg ? cfg->levels.size() : 0;
                                   for (size_t i = 0; i < nL; ++i)
                                       out.append(py::list());
                                   if (auto* p = dynamic_cast<
                                           const plot::ContourPlot*>(
                                           cs.cs)) {
                                       const auto& segs =
                                           p->segments();
                                       const auto& lv =
                                           p->segLevels();
                                       for (size_t i = 0;
                                            i + 1 < segs.size();
                                            i += 2) {
                                           // segLevels_ stores the
                                           // level VALUE — map back to
                                           // its index in cfg.levels.
                                           size_t lvl = 0;
                                           if (i / 2 < lv.size() &&
                                               cfg) {
                                               auto it =
                                                   std::ranges::find(
                                                       cfg->levels,
                                                       lv[i / 2]);
                                               if (it != cfg->levels
                                                             .end())
                                                   lvl = size_t(
                                                       it - cfg->levels
                                                                .begin());
                                           }
                                           py::list seg;
                                           seg.append(py::make_tuple(
                                               segs[i].x, segs[i].y));
                                           seg.append(py::make_tuple(
                                               segs[i + 1].x,
                                               segs[i + 1].y));
                                           if (lvl < (size_t)out.size())
                                               out[lvl].attr("append")(
                                                   seg);
                                       }
                                   } else if (
                                       auto* p = dynamic_cast<
                                           const plot::ContourfPlot*>(
                                           cs.cs)) {
                                       size_t i = 0;
                                       for (const auto& rings :
                                            p->bandRings()) {
                                           for (const auto& ring :
                                                rings) {
                                               py::list poly;
                                               for (const auto& pt :
                                                    ring)
                                                   poly.append(
                                                       py::make_tuple(
                                                           pt.x, pt.y));
                                               if (i < (size_t)out
                                                           .size())
                                                   out[i].attr(
                                                       "append")(poly);
                                           }
                                           ++i;
                                       }
                                   }
                                   return out;
                               });
        // mpl ContourSet.collections — per-level artist handles
        // (channel artists over the shared native plot).
    cls_contour_1.def_property_readonly("collections",
                               [](PyContourSet& cs) {
                                   py::list out;
                                   auto* c = cs.cfg();
                                   const size_t nL =
                                       c ? c->levels.size() : 0;
                                   for (size_t i = 0; i < nL; ++i)
                                       out.append(py::cast(
                                           channelArtist(
                                               cs.owner, cs.ax, cs.cs,
                                               std::format("level:{}",
                                                           i))));
                                   return out;
                               });
        // mpl ContourSet.levels already bound above; add zmin/zmax,
        // extent, alpha, tcolors, linewidths, linestyles.
    cls_contour_1.def_property_readonly("zmin",
                               [](const PyContourSet& cs) {
                                   auto* c =
                                       const_cast<PyContourSet&>(cs)
                                           .cfg();
                                   return c && !c->levels.empty()
                                              ? c->levels.front()
                                              : 0.0f;
                               });
    cls_contour_1.def_property_readonly("zmax",
                               [](const PyContourSet& cs) {
                                   auto* c =
                                       const_cast<PyContourSet&>(cs)
                                           .cfg();
                                   return c && !c->levels.empty()
                                              ? c->levels.back()
                                              : 0.0f;
                               });
    cls_contour_1.def_property_readonly(
            "extent",
            [](PyContourSet& cs) -> py::object {
                // mpl ContourSet.extent = (xmin, xmax, ymin, ymax) of
                // the grid.
                const plot::Grid2D* g = nullptr;
                if (auto* p = dynamic_cast<plot::ContourPlot*>(cs.cs))
                    g = &p->grid();
                else if (auto* p =
                             dynamic_cast<plot::ContourfPlot*>(cs.cs))
                    g = &p->grid();
                if (!g)
                    return py::make_tuple(0.0f, 0.0f, 0.0f, 0.0f);
                return py::make_tuple(g->xRange.min, g->xRange.max,
                                      g->yRange.min, g->yRange.max);
            });
    cls_contour_1.def_property("alpha",
                      [](const PyContourSet& cs) -> py::object {
                          if (cs.props_.contains("alpha"))
                              return cs.props_["alpha"];
                          return py::none();
                      },
                      [](PyContourSet& cs, const py::object& a) {
                          cs.props_["alpha"] = a;
                          cs.touch();
                      });
    cls_contour_1.def_property_readonly("tcolors",
                               [](PyContourSet& cs) {
                                   // mpl _process_colors output per
                                   // level — one (edge, face) pair.
                                   py::list out;
                                   auto* c = cs.cfg();
                                   const size_t nL =
                                       c ? c->levels.size() : 0;
                                   for (size_t i = 0; i < nL; ++i)
                                       out.append(py::make_tuple(
                                           c->cmap
                                               ? colorToPy(
                                                     c->cmap->sample(
                                                         nL > 1
                                                             ? float(i) /
                                                                   (nL -
                                                                    1)
                                                             : 0.5f))
                                               : colorToPy(
                                                     c->lineColor),
                                           py::none()));
                                   return out;
                               });
    cls_contour_1.def_property_readonly("linewidths",
                               [](PyContourSet& cs) {
                                   auto* c = cs.cfg();
                                   return py::make_tuple(
                                       c ? c->lineWidth : 0.0f);
                               });
    cls_contour_1.def_property_readonly("tlinewidths",
                               [](PyContourSet& cs) {
                                   auto* c = cs.cfg();
                                   const size_t nL =
                                       c ? c->levels.size() : 0;
                                   py::list out;
                                   for (size_t i = 0; i < nL; ++i)
                                       out.append(py::make_tuple(
                                           c ? c->lineWidth : 0.0f));
                                   return out;
                               });
    cls_contour_1.def_property_readonly("linestyles",
                               [](PyContourSet& cs) {
                                   if (cs.props_.contains("linestyles"))
                                       return cs.props_["linestyles"]
                                           .cast<py::object>();
                                   return py::cast("solid");
                               });
        // ── mpl ContourLabeler surface (ContourSet inherits it) ──
    cls_contour_1.def("clabel",
             [](PyContourSet& cs, const py::object& levels,
                const py::kwargs& kw) {
                 auto* c = cs.cfg();
                 if (!c) return;
                 c->clabel = true;
                 if (py::isinstance<py::float_>(levels) ||
                     py::isinstance<py::int_>(levels))
                     c->clabelLevels = {levels.cast<float>()};
                 else if (!levels.is_none())
                     c->clabelLevels = toFloats(levels);
                 if (kw.contains("fontsize"))
                     c->clabelFontScale =
                         fontSizePt(kw["fontsize"]) / 10.0f * 0.45f;
                 if (kw.contains("colors"))
                     c->clabelColor = parseColor(kw["colors"]);
                 if (kw.contains("inline_spacing"))
                     cs.props_["inline_spacing"] =
                         kw["inline_spacing"];
                 if (kw.contains("fmt"))
                     cs.props_["labelFmt"] = kw["fmt"];
                 cs.touch();
             },
             py::arg("levels") = py::none());
    cls_contour_1.def_property_readonly("labelLevelList",
                               [](const PyContourSet& cs) {
                                   auto* c =
                                       const_cast<PyContourSet&>(cs)
                                           .cfg();
                                   return c ? py::cast(c->clabelLevels)
                                            : py::object(py::none());
                               });
    cls_contour_1.def_property("labelFmt",
                      [](const PyContourSet& cs) -> py::object {
                          if (cs.props_.contains("labelFmt"))
                              return cs.props_["labelFmt"];
                          return py::str("%.3f");
                      },
                      [](PyContourSet& cs, const py::object& f) {
                          cs.props_["labelFmt"] = f;
                      });
    cls_contour_1.def_property_readonly("labelTextsList",
                               [](const PyContourSet& cs) {
                                   // mpl list of Text artists created
                                   // by clabel — our labels are drawn
                                   // by the renderer; return the level
                                   // strings for introspection.
                                   auto* c =
                                       const_cast<PyContourSet&>(cs)
                                           .cfg();
                                   py::list out;
                                   if (!c) return out;
                                   const auto& lv = c->clabelLevels
                                                        .empty()
                                                        ? c->levels
                                                        : c->clabelLevels;
                                   for (float l : lv)
                                       out.append(py::str(
                                           std::format("%.3f", l)));
                                   return out;
                               });
    cls_contour_1.def("locate_label",
             [](const PyContourSet&) { return false; });
}

inline void contour_002(py::class_<PyContourSet>& cls_contour_1) {
    cls_contour_1.def("get_label_width",
             [](const PyContourSet&, float, const py::object&, float) {
                 return 0.0f;
             },
             py::arg("lev"), py::arg("fmt"), py::arg("fsize"));
    cls_contour_1.def("get_text",
             [](const PyContourSet&, float lev, const py::object& fmt) {
                 std::string f = "%.3f";
                 if (py::isinstance<py::str>(fmt)) f = fmt.cast<std::string>();
                 if (f.rfind('%', 0) == 0) {
                     char buf[64];
                     std::snprintf(buf, sizeof(buf), f.c_str(),
                                   double(lev));
                     return py::str(buf);
                 }
                 if (py::isinstance<py::dict>(fmt)) {
                     auto d = fmt.cast<py::dict>();
                     py::object key = py::float_(lev);
                     if (d.contains(key))
                         return py::str(
                             d[key].cast<std::string>());
                     return py::str(std::format("%.3f", lev));
                 }
                 return py::str(std::format("%.3f", lev));
             },
             py::arg("lev"), py::arg("fmt"));
}

inline void contour_003(py::module_& m) {
    // mpl matplotlib.contour submodule — QuadContourSet is the class
    // ax.contour/contourf actually instantiate (ContourSet stays the
    // abstract base; ContourLabeler is the mixin mpl puts the label
    // API on — our ContourSet implements it, so it aliases ContourSet).
    {
        auto ctm = m.def_submodule("contour");
        ctm.attr("ContourSet") = m.attr("ContourSet");
        ctm.attr("ContourLabeler") = m.attr("ContourSet");
        py::class_<PyQuadContourSet, PyContourSet>(ctm,
                                                   "QuadContourSet")
            .def(py::init([](const PyAxes& a) {
                     PyQuadContourSet q;
                     q.owner = a.owner;
                     q.ax = a.ax;
                     return q;
                 }),
                 py::arg("ax"));
        // `vp.contour(X, Y, Z)` keeps working as the pyplot forward.
        py::exec(R"PY(
import types as _vp_ct_types
class _CallableContourModule(_vp_ct_types.ModuleType):
    def __call__(self, *args, **kw):
        import volcanoplot as _vp
        return _vp.gca().contour(*args, **kw)
del _vp_ct_types
)PY", m.attr("__dict__"));
        ctm.attr("__class__") = m.attr("_CallableContourModule");
    }
}

} // namespace vpbind

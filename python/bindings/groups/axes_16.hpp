// axes bindings — generated part 16
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_016(py::class_<PyAxes>& cls_axes_1) {
    cls_axes_1.def("pcolor",
                 [](PyAxes& a, const py::args& args, const std::string& cmapName,
                    const std::string& shading) {
                     plot::PcolormeshConfig cfg;
                     cfg.cmap = &cmapByName(cmapName);
                     if (shading == "gouraud")
                         cfg.shading = plot::PcmShading::Gouraud;
                     std::vector<float> x, y, vals;
                     uint32_t gw, gh;
                     if (args.size() == 1) {
                         auto g = toGrid2D(args[0].cast<py::object>());
                         x.resize(g.width + 1);
                         y.resize(g.height + 1);
                         for (uint32_t i = 0; i <= g.width; ++i)
                             x[i] = float(i);
                         for (uint32_t j = 0; j <= g.height; ++j)
                             y[j] = float(j);
                         vals = std::move(g.values);
                         gw = g.width; gh = g.height;
                     } else if (args.size() == 3) {
                         x = toFloats(args[0].cast<py::object>());
                         y = toFloats(args[1].cast<py::object>());
                         auto g = toGrid2D(args[2].cast<py::object>());
                         vals = std::move(g.values);
                         gw = g.width; gh = g.height;
                         if (x.size() != gw + 1 || y.size() != gh + 1)
                             throw std::invalid_argument(
                                 "pcolor: X/Y must be edge arrays of "
                                 "len ncols+1/nrows+1");
                     } else {
                         throw std::invalid_argument(
                             "pcolor takes (C) or (X, Y, C)");
                     }
                     auto p = std::make_unique<plot::PcolormeshPlot>(
                         std::move(x), std::move(y), std::move(vals),
                         gw, gh, std::move(cfg));
                     auto* raw = p.get();
                     a.ax->addPlot(std::move(p));
                     a.ax->touch();
                     // mpl pcolor returns a QuadMesh (mpl>=3.5).
                     return py::cast(PyQuadMesh{a.owner, a.ax, raw});
                 },
                 py::arg("cmap") = "viridis", py::arg("shading") = "flat");
            // mpl ax.inset_axes(bounds) — bounds = (x0, y0, w, h) in axes
            // fraction.
    cls_axes_1.def("inset_axes",
                 [](PyAxes& a, const py::object& bounds) {
                     auto b = bounds.cast<py::sequence>();
                     if (b.size() != 4)
                         throw std::invalid_argument(
                             "inset_axes bounds must be (x0, y0, w, h)");
                     auto* inner = a.ax->insetAxes(b[0].cast<float>(),
                                                   b[1].cast<float>(),
                                                   b[2].cast<float>(),
                                                   b[3].cast<float>());
                     if (!inner)
                         throw std::runtime_error("inset_axes: no figure");
                     return wrapAxes(a.owner, inner);
                 },
                 py::arg("bounds"));
            // mpl ax.indicate_inset(bounds, inset_ax=None, **kw)
    cls_axes_1.def("indicate_inset",
                 [](PyAxes& a, const py::object& bounds,
                    const py::object& insetAx, const py::object& edgecolor,
                    float alpha) {
                     const plot::Axes* in = nullptr;
                     if (!insetAx.is_none())
                         in = insetAx.cast<PyAxes>().ax;
                     plot::InsetIndicator* ind;
                     if (bounds.is_none()) {
                         if (!in)
                             throw std::invalid_argument(
                                 "indicate_inset needs bounds or inset_ax");
                         ind = &a.ax->indicateInsetZoom(*in);
                     } else {
                         auto b = bounds.cast<py::sequence>();
                         if (b.size() != 4)
                             throw std::invalid_argument(
                                 "indicate_inset bounds must be "
                                 "(x0, y0, x1, y1)");
                         ind = &a.ax->indicateInset(b[0].cast<float>(),
                                                    b[1].cast<float>(),
                                                    b[2].cast<float>(),
                                                    b[3].cast<float>(), in);
                     }
                     if (auto c = parseColor(edgecolor); c.a > 0)
                         ind->edgeColor = c;
                     if (alpha >= 0.0f) ind->alpha = alpha;
                     a.ax->touch();
                     return PyInsetIndicator{a.owner, ind};
                 },
                 py::arg("bounds") = py::none(),
                 py::arg("inset_ax") = py::none(),
                 py::arg("edgecolor") = py::none(), py::arg("alpha") = -1.0f);
            // mpl ax.indicate_inset_zoom(inset_ax, **kw)
    cls_axes_1.def("indicate_inset_zoom",
                 [](PyAxes& a, PyAxes& insetAx, const py::object& edgecolor,
                    float alpha) {
                     auto& ind = a.ax->indicateInsetZoom(*insetAx.ax);
                     if (auto c = parseColor(edgecolor); c.a > 0)
                         ind.edgeColor = c;
                     if (alpha >= 0.0f) ind.alpha = alpha;
                     a.ax->touch();
                     return PyInsetIndicator{a.owner, &ind};
                 },
                 py::arg("inset_ax"), py::arg("edgecolor") = py::none(),
                 py::arg("alpha") = -1.0f);
}

inline void axes_017(py::class_<PyPolarAxes, PyAxes>& polAx) {
    polAx.def(py::init([](const std::shared_ptr<PyFigure>& fig,
                         const py::object& rect,
                         const py::kwargs& kw) {
                 return makeProjAxes<PyPolarAxes>(fig, rect, "polar",
                                                  kw);
             }),
             py::arg("fig"), py::arg("rect") = py::none());
    polAx.def_property_readonly_static(
            "name", [](py::object) { return "polar"; });
        // Polar-specific accessors (mpl PolarAxes methods).
    polAx.def("set_theta_offset",
             [](PyAxes& a, float v) { a.ax->setThetaOffset(v); },
             py::arg("offset"));
    polAx.def("get_theta_offset",
             [](const PyAxes& a) {
                 return a.ax->projection().thetaOffset;
             });
    polAx.def("set_theta_direction",
             [](PyAxes& a, int d) { a.ax->setThetaDirection(d); },
             py::arg("direction"));
    polAx.def("get_theta_direction",
             [](const PyAxes& a) {
                 return int(a.ax->projection().thetaDir);
             });
    polAx.def("set_theta_zero_location",
             [](PyAxes& a, const std::string& loc,
                const py::object& offset) {
                 a.ax->setThetaZeroLocation(loc);
                 if (!offset.is_none())
                     a.ax->setThetaOffset(
                         a.ax->projection().thetaOffset +
                         offset.cast<float>() * 0.017453292519943295f);
             },
             py::arg("location"), py::arg("offset") = py::float_(0.0));
    polAx.def("get_theta_zero_location",
             [](const PyAxes& a) {
                 // mpl maps thetaOffset back to a cardinal letter.
                 float off = std::fmod(
                     a.ax->projection().thetaOffset *
                         57.29577951308232f + 360.0f, 360.0f);
                 if (std::abs(off) < 1e-3f) return "E";
                 if (std::abs(off - 90.0f) < 1e-3f) return "N";
                 if (std::abs(off - 180.0f) < 1e-3f) return "W";
                 if (std::abs(off - 270.0f) < 1e-3f) return "S";
                 return "custom";
             });
    polAx.def("set_thetagrids",
             [](PyAxes& a, const std::vector<float>& angles,
                const py::object& labels, const py::object& fmt,
                const py::kwargs& kw) {
                 a.ax->setThetagrids(angles);
             },
             py::arg("angles"), py::arg("labels") = py::none(),
             py::kw_only(), py::arg("fmt") = py::none());
    polAx.def("get_thetagrids",
             [](const PyAxes& a) { return a.ax->thetagrids(); });
    polAx.def("set_rgrids",
             [](PyAxes& a, const std::vector<float>& radii,
                const py::object& labels, const py::object& angle,
                const py::object& fmt, const py::kwargs& kw) {
                 a.ax->setRgrids(radii);
             },
             py::arg("radii"), py::arg("labels") = py::none(),
             py::arg("angle") = py::none(),
             py::arg("fmt") = py::none());
    polAx.def("get_rgrids",
             [](const PyAxes& a) { return a.ax->rgrids(); });
    polAx.def("set_rlabel_position",
             [](PyAxes& a, float p) { a.ax->setRlabelPosition(p); },
             py::arg("position"));
    polAx.def("get_rlabel_position",
             [](const PyAxes& a) { return a.ax->rlabelPosition(); });
    polAx.def("set_rmin",
             [](PyAxes& a, float v) { a.ax->setRmin(v); },
             py::arg("rmin"));
    polAx.def("get_rmin",
             [](const PyAxes& a) { return a.ax->ylim().min; });
    polAx.def("set_rmax",
             [](PyAxes& a, float v) { a.ax->setRmax(v); },
             py::arg("rmax"));
    polAx.def("get_rmax",
             [](const PyAxes& a) { return a.ax->ylim().max; });
    polAx.def("set_rorigin",
             [](PyAxes& a, float v) { a.ax->setRorigin(v); },
             py::arg("rorigin"));
    polAx.def("get_rorigin",
             [](const PyAxes& a) { return a.ax->ylim().min; });
    polAx.def("set_rticks",
             [](PyAxes& a, const std::vector<float>& ticks,
                const py::object& labels, bool minor,
                const py::kwargs& kw) { a.ax->setRgrids(ticks); },
             py::arg("ticks"), py::arg("labels") = py::none(),
             py::kw_only(), py::arg("minor") = false);
    polAx.def("set_rscale",
             [](PyAxes& a, const py::object& s) {
                 setAxisScale(a, false, s, py::kwargs());
             }, py::arg("scale"));
    polAx.def("set_thetalim",
             [](PyAxes& a, const py::kwargs& kw) {
                 float mn = a.ax->xlim().min, mx = a.ax->xlim().max;
                 if (kw && kw.contains("thetamin"))
                     mn = kw["thetamin"].cast<float>() *
                          0.017453292519943295f;
                 if (kw && kw.contains("thetamax"))
                     mx = kw["thetamax"].cast<float>() *
                          0.017453292519943295f;
                 a.ax->setXlim(mn, mx);
             });
}

inline void axes_018(py::class_<PyProjectionTransform, plot::Transform,
                   std::shared_ptr<PyProjectionTransform>>& cls_axes_2) {
    cls_axes_2.def(py::init([](const py::object& axis, bool use_rmin,
                         bool apply_theta_transforms,
                         const py::object& scale_transform) {
                 auto t = std::make_shared<PyProjectionTransform>();
                 t->proj.kind = plot::ProjectionKind::Polar;
                 return t;
             }),
             py::arg("axis") = py::none(),
             py::arg("use_rmin") = true,
             py::arg("apply_theta_transforms") = true,
             py::arg("scale_transform") = py::none());
    cls_axes_2.def_property_readonly_static(
            "input_dims", [](py::object) { return 2; });
    cls_axes_2.def_property_readonly_static(
            "output_dims", [](py::object) { return 2; });
    cls_axes_2.def_property_readonly_static(
            "is_affine", [](py::object) { return false; });
}

inline void axes_019(py::class_<PyInvertedPolarTransform, PyProjectionTransform,
                   std::shared_ptr<PyInvertedPolarTransform>>& cls_axes_3) {
    cls_axes_3.def(py::init([](const py::object& axis, bool use_rmin,
                         bool apply_theta_transforms,
                         const py::object& scale_transform) {
                 auto t = std::make_shared<PyInvertedPolarTransform>();
                 t->proj.kind = plot::ProjectionKind::Polar;
                 return t;
             }),
             py::arg("axis") = py::none(),
             py::arg("use_rmin") = true,
             py::arg("apply_theta_transforms") = true,
             py::arg("scale_transform") = py::none());
    cls_axes_3.def_property_readonly_static(
            "input_dims", [](py::object) { return 2; });
    cls_axes_3.def_property_readonly_static(
            "output_dims", [](py::object) { return 2; });
    cls_axes_3.def_property_readonly_static(
            "is_affine", [](py::object) { return false; });
}

inline void axes_020(auto&& polar) {
    polar.def("PolarAffine",
        [](const py::object& scale_transform,
           const py::object& limits) {
            auto a = std::make_shared<plot::Affine2D>();
            if (py::isinstance<PyBbox>(limits)) {
                auto& b = limits.cast<PyBbox&>();
                float w = (b.x1 - b.x0) * 0.5f;
                float h = (b.y1 - b.y0) * 0.5f;
                a->a = w; a->d = h;
                a->e = (b.x0 + b.x1) * 0.5f;
                a->f = (b.y0 + b.y1) * 0.5f;
            }
            return a;
        },
        py::arg("scale_transform"), py::arg("limits"));
}

inline void axes_021(py::class_<PyThetaFormatter, plot::Formatter,
                   std::shared_ptr<PyThetaFormatter>>& cls_axes_4) {
    cls_axes_4.def(py::init<>());
}

inline void axes_022(py::class_<PyThetaLocator, plot::Locator,
                   std::shared_ptr<PyThetaLocator>>& cls_axes_5) {
    cls_axes_5.def(py::init([](const py::object& base) {
                 if (py::isinstance<plot::Locator>(base))
                     return std::make_shared<PyThetaLocator>(
                         base.cast<std::shared_ptr<plot::Locator>>());
                 return std::make_shared<PyThetaLocator>();
             }),
             py::arg("base") = py::none());
}

inline void axes_023(py::class_<PyRadialLocator, plot::Locator,
                   std::shared_ptr<PyRadialLocator>>& cls_axes_6) {
    cls_axes_6.def(py::init([](const py::object& base,
                         const py::object& axes) {
                 return std::make_shared<PyRadialLocator>(
                     py::isinstance<plot::Locator>(base)
                         ? base.cast<std::shared_ptr<plot::Locator>>()
                         : nullptr);
             }),
             py::arg("base"), py::arg("axes") = py::none());
}

inline void axes_024(py::class_<PyGeoAxes, PyAxes>& geoAx) {
    geoAx.def(py::init([](const std::shared_ptr<PyFigure>& fig,
                          const py::object& rect,
                          const py::kwargs& kw) {
                  return makeProjAxes<PyGeoAxes>(fig, rect,
                                               "aitoff", kw);
              }),
              py::arg("fig"), py::arg("rect") = py::none());
         // mpl GeoAxes.set_longitude_grid/set_latitude_grid —
         // fixed degree-step tick positions in radians.
    geoAx.def("set_longitude_grid",
              [](PyAxes& a, float degrees) {
                  constexpr float kD2R = 0.017453292519943295f;
                  std::vector<float> t;
                  for (float d = -180.0f + degrees; d < 180.0f;
                       d += degrees)
                      t.push_back(d * kD2R);
                  a.ax->style().xAxis.ticks.positions = t;
              }, py::arg("degrees"));
    geoAx.def("set_latitude_grid",
              [](PyAxes& a, float degrees) {
                  constexpr float kD2R = 0.017453292519943295f;
                  std::vector<float> t;
                  for (float d = -90.0f + degrees; d < 90.0f;
                       d += degrees)
                      t.push_back(d * kD2R);
                  a.ax->style().yAxis.ticks.positions = t;
              }, py::arg("degrees"));
    geoAx.def("set_longitude_grid_ends",
              [](PyAxes& a, float degrees) {
                  a.ax->setLongitudeGridEnds(degrees);
              }, py::arg("degrees"));
}

inline void axes_025(py::class_<PyAitoffAxes, PyGeoAxes>& aitAx) {
    aitAx.def(py::init([](const std::shared_ptr<PyFigure>& fig,
                          const py::object& rect,
                          const py::kwargs& kw) {
                  return makeProjAxes<PyAitoffAxes>(fig, rect,
                                                  "aitoff", kw);
              }),
              py::arg("fig"), py::arg("rect") = py::none());
    aitAx.def_property_readonly_static(
               "name", [](py::object) { return "aitoff"; });
}

inline void axes_026(py::class_<PyHammerAxes, PyGeoAxes>& hamAx) {
    hamAx.def(py::init([](const std::shared_ptr<PyFigure>& fig,
                          const py::object& rect,
                          const py::kwargs& kw) {
                  return makeProjAxes<PyHammerAxes>(fig, rect,
                                                  "hammer", kw);
              }),
              py::arg("fig"), py::arg("rect") = py::none());
    hamAx.def_property_readonly_static(
               "name", [](py::object) { return "hammer"; });
}

} // namespace vpbind

// axes bindings — generated part 03
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_003(py::class_<PyAxes>& cls_axes_1) {
    cls_axes_1.def("fill",
                 [](PyAxes& a, const py::args& args,
                    const py::object& color, const py::kwargs& kw) {
                     py::list out;
                     std::vector<std::vector<plot::Point2D>> polys;
                     size_t i = 0;
                     while (i + 1 < args.size()) {
                         plot::Series2D s;
                         auto xs = toFloats(
                             py::reinterpret_borrow<py::object>(args[i]));
                         auto ys = toFloats(
                             py::reinterpret_borrow<py::object>(args[i + 1]));
                         for (size_t k = 0; k < std::min(xs.size(), ys.size());
                              ++k)
                             s.points.push_back({xs[k], ys[k]});
                         i += 2;
                         if (i < args.size() &&
                             py::isinstance<py::str>(args[i])) {
                             applyFmt(s, py::cast<std::string>(
                                     py::reinterpret_borrow<py::object>(
                                         args[i])));
                             i++;
                         }
                         if (!color.is_none()) s.color = parseColor(color);
                         polys.push_back(s.points);
                         auto* p = a.ax->addPlot(
                             std::make_shared<plot::FillPlot>(std::move(s)));
                         out.append(py::cast(PyArtist{a.owner, a.ax, p, {}}));
                     }
                     if (kw)
                         addRegionOverlay(a, std::move(polys), kw,
                                          plot::Color::black());
                     return out;
                 },
                 py::arg("color") = py::none(),
                 "mpl ax.fill(x, y, [fmt], ...) — closed polygons.");
            // mpl ax.arrow(x, y, dx, dy): a FancyArrow. Implemented via the
            // annotation-arrow machinery (equivalent rendering).
    cls_axes_1.def("arrow",
                 [](PyAxes& a, float x, float y, float dx, float dy,
                    const py::object& color, float width,
                    float headWidth, float headLength) {
                     auto* ann = a.ax->annotate(x + dx, y + dy, x, y, "");
                     ann->arrowStyle = plot::ArrowStyle::Arrow;
                     if (!color.is_none()) ann->arrowColor = parseColor(color);
                     if (headWidth > 0 || headLength > 0)
                         ann->arrowHeadSize =
                             headLength > 0 ? headLength : headWidth;
                     if (width > 0) ann->arrowWidth = width;
                     return py::cast(PyAnnotation{a.owner, a.ax, ann});
                 },
                 py::arg("x"), py::arg("y"), py::arg("dx"), py::arg("dy"),
                 py::arg("color") = py::none(), py::arg("width") = 0.0f,
                 py::arg("head_width") = 0.0f, py::arg("head_length") = 0.0f,
                 "mpl ax.arrow(x, y, dx, dy) — draw an arrow.");
            // mpl ax.clim / plt.clim — set the color limits of the current
            // (last added) scalar-mappable image.
    cls_axes_1.def("clim",
                 [](PyAxes& a, const py::object& vmin,
                    const py::object& vmax) {
                     for (auto& p : a.ax->plots() | std::views::reverse) {
                         if (auto* hm =
                                 dynamic_cast<plot::HeatmapPlot*>(p.get())) {
                             auto n = hm->norm();
                             if (!n) {
                                 n = std::make_shared<plot::NormalizeLinear>();
                                 hm->setNorm(n);
                             }
                             if (!vmin.is_none())
                                 n->setVmin(vmin.cast<float>());
                             if (!vmax.is_none())
                                 n->setVmax(vmax.cast<float>());
                             a.ax->touch();
                             return;
                         }
                     }
                     throw std::runtime_error(
                         "clim: no scalar-mappable image on the axes");
                 },
                 py::arg("vmin") = py::none(), py::arg("vmax") = py::none(),
                 "mpl ax.clim(vmin, vmax).");
            // mpl ax.rgrids/set_rgrids (polar).
    cls_axes_1.def("rgrids",
                 [](PyAxes& a, const py::object& radii,
                    const py::object& angle) {
                     if (!radii.is_none())
                         a.ax->setRgrids(toFloats(radii));
                     if (!angle.is_none())
                         a.ax->setRlabelPosition(angle.cast<float>());
                     return py::cast(a.ax->rgrids());
                 },
                 py::arg("radii") = py::none(), py::arg("angle") = py::none());
    cls_axes_1.def("set_rgrids",
                 [](PyAxes& a, const py::object& radii,
                    const py::object& angle) {
                     if (!radii.is_none())
                         a.ax->setRgrids(toFloats(radii));
                     if (!angle.is_none())
                         a.ax->setRlabelPosition(angle.cast<float>());
                 },
                 py::arg("radii"), py::arg("angle") = py::none());
    cls_axes_1.def("thetagrids",
                 [](PyAxes& a, const py::object& angles) {
                     if (!angles.is_none())
                         a.ax->setThetagrids(toFloats(angles));
                     return py::cast(a.ax->thetagrids());
                 },
                 py::arg("angles") = py::none());
    cls_axes_1.def("set_thetagrids",
                 [](PyAxes& a, const py::object& angles) {
                     if (!angles.is_none())
                         a.ax->setThetagrids(toFloats(angles));
                 },
                 py::arg("angles"));
    cls_axes_1.def("boxplot",
                 [](PyAxes& a, const py::object& groups,
                    const py::object& labels) {
                     plot::BoxPlotConfig cfg;
                     std::vector<std::vector<float>> ds;
                     for (auto item : py::reinterpret_borrow<py::sequence>(groups))
                         ds.push_back(toFloats(py::reinterpret_borrow<py::object>(item)));
                     if (!labels.is_none())
                         cfg.labels = labels.cast<std::vector<std::string>>();
                     auto* p = a.ax->addPlot(
                         std::make_unique<plot::BoxPlot>(std::move(ds), cfg));
                     // mpl returns a dict of component artist lists.
                     auto h = wrapArtist(a.owner, a.ax, p);
                     py::dict d;
                     py::list one; one.append(h);
                     py::list empty;
                     d["boxes"] = one;
                     d["whiskers"] = empty;
                     d["caps"] = empty;
                     d["medians"] = one;
                     d["fliers"] = empty;
                     d["means"] = empty;
                     return d;
                 },
                 py::arg("groups"), py::arg("labels") = py::none());
    cls_axes_1.def("bxp",
                 [](PyAxes& a, const py::object& stats,
                    const py::object& positions, const py::object& widths,
                    bool showbox, bool showcaps, bool showfliers,
                    bool showmeans, bool meanline, bool shownotches,
                    bool patch_artist, bool manage_ticks) {
                     std::vector<plot::BxpStats> v;
                     for (auto item : py::reinterpret_borrow<py::sequence>(stats)) {
                         py::dict d = py::cast<py::dict>(item);
                         plot::BxpStats b;
                         b.med = d["med"].cast<float>();
                         b.q1 = d["q1"].cast<float>();
                         b.q3 = d["q3"].cast<float>();
                         b.whislo = d["whislo"].cast<float>();
                         b.whishi = d["whishi"].cast<float>();
                         if (d.contains("fliers"))
                             b.fliers = d["fliers"].cast<std::vector<float>>();
                         if (d.contains("mean"))
                             b.mean = d["mean"].cast<float>();
                         if (d.contains("cilo"))
                             b.cilo = d["cilo"].cast<float>();
                         if (d.contains("cihi"))
                             b.cihi = d["cihi"].cast<float>();
                         if (d.contains("label"))
                             b.label = d["label"].cast<std::string>();
                         v.push_back(std::move(b));
                     }
                     plot::BxpConfig cfg;
                     if (!positions.is_none())
                         cfg.positions = positions.cast<std::vector<float>>();
                     if (!widths.is_none())
                         cfg.widths = widths.cast<std::vector<float>>();
                     cfg.showbox = showbox;
                     cfg.showcaps = showcaps;
                     cfg.showfliers = showfliers;
                     cfg.showmeans = showmeans;
                     cfg.meanline = meanline;
                     cfg.shownotches = shownotches;
                     cfg.patchArtist = patch_artist;
                     cfg.manageTicks = manage_ticks;
                     auto& bp = a.ax->bxp(std::move(v), std::move(cfg));
                     auto h = wrapArtist(a.owner, a.ax, &bp);
                     py::dict d;
                     py::list one; one.append(h);
                     py::list empty;
                     d["boxes"] = one;
                     d["whiskers"] = empty;
                     d["caps"] = empty;
                     d["medians"] = one;
                     d["fliers"] = empty;
                     d["means"] = empty;
                     return d;
                 },
                 py::arg("stats"), py::arg("positions") = py::none(),
                 py::arg("widths") = py::none(), py::arg("showbox") = true,
                 py::arg("showcaps") = true, py::arg("showfliers") = true,
                 py::arg("showmeans") = false, py::arg("meanline") = false,
                 py::arg("shownotches") = false, py::arg("patch_artist") = false,
                 py::arg("manage_ticks") = true);
    cls_axes_1.def("pcolormesh",
                 [](PyAxes& a, const py::args& args,
                    const py::object& cmap, const std::string& shading,
                    const py::object& norm, const py::object& vmin,
                    const py::object& vmax) {
                     // mpl pcolormesh([X, Y,] C).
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
                                 "pcolormesh: X/Y must be edge arrays of "
                                 "len ncols+1/nrows+1");
                     } else {
                         throw std::invalid_argument(
                             "pcolormesh takes (C) or (X, Y, C)");
                     }
                     plot::PcolormeshConfig cfg;
                     cfg.cmap = &cmapArg(cmap);
                     if (auto n = normArg(norm); n) cfg.norm = std::move(n);
                     if (!vmin.is_none())
                         cfg.valueRange.min = vmin.cast<float>();
                     if (!vmax.is_none())
                         cfg.valueRange.max = vmax.cast<float>();
                     if (shading == "gouraud") cfg.shading = plot::PcmShading::Gouraud;
                     auto* p = static_cast<plot::PcolormeshPlot*>(
                         a.ax->addPlot(
                             std::make_unique<plot::PcolormeshPlot>(
                                 std::move(x), std::move(y),
                                 std::move(vals), gw, gh,
                                 std::move(cfg))));
                     // mpl returns a QuadMesh.
                     return py::cast(PyQuadMesh{a.owner, a.ax, p});
                 },
                 py::arg("cmap") = py::none(),
                 py::arg("shading") = "flat", py::arg("norm") = py::none(),
                 py::arg("vmin") = py::none(), py::arg("vmax") = py::none());
    cls_axes_1.def("set_xlim",
                 [](PyAxes& a, const py::args& args, const py::kwargs& kw) {
                     return applySetLim(a, true, args, kw);
                 });
    cls_axes_1.def("set_ylim",
                 [](PyAxes& a, const py::args& args, const py::kwargs& kw) {
                     return applySetLim(a, false, args, kw);
                 });
            // mpl set_xscale(value, **kwargs): str name or ScaleBase
            // instance; kwargs only apply to string values (axis-registered
            // scale_factory semantics).
    cls_axes_1.def("set_xscale",
                 [](PyAxes& a, const py::object& v, const py::kwargs& kw) {
                     setAxisScale(a, true, v, kw);
                 },
                 py::arg("value"));
    cls_axes_1.def("set_yscale",
                 [](PyAxes& a, const py::object& v, const py::kwargs& kw) {
                     setAxisScale(a, false, v, kw);
                 },
                 py::arg("value"));
    cls_axes_1.def("set_xlabel",
                 [](PyAxes& a, std::string s, const py::kwargs& kw) {
                     a.ax->style().xAxis.label = std::move(s);
                     applyFontKwargs(a.ax->style().xAxis.labelFont, kw);
                 },
                 py::arg("xlabel"));
    cls_axes_1.def("set_ylabel",
                 [](PyAxes& a, std::string s, const py::kwargs& kw) {
                     a.ax->style().yAxis.label = std::move(s);
                     applyFontKwargs(a.ax->style().yAxis.labelFont, kw);
                 },
                 py::arg("ylabel"));
    cls_axes_1.def("set_title",
                 [](PyAxes& a, std::string s, const py::kwargs& kw) {
                     a.ax->setTitle(std::move(s));
                     applyFontKwargs(a.ax->style().title.font, kw);
                     return PyTitle{a.owner, a.ax};
                 },
                 py::arg("label"));
    cls_axes_1.def_property_readonly("title",
                 [](PyAxes& a) { return PyTitle{a.owner, a.ax}; },
                 "mpl ax.title — the title Text artist.");
}

} // namespace vpbind

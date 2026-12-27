// axes bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_001(py::class_<PyAxes>& cls_axes_1) {
    cls_axes_1.def("__eq__",
                 [](const PyAxes& a, const py::object& other) {
                     try {
                         const auto* b = other.cast<const PyAxes*>();
                         return b && b->ax == a.ax;
                     } catch (const py::cast_error&) { return false; }
                 },
                 py::is_operator());
    cls_axes_1.def("__hash__", [](const PyAxes& a) {
                return py::hash(py::cast(uintptr_t(a.ax)));
            });
    cls_axes_1.def("plot",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& fmt, const py::object& color,
                    float linewidth, const py::object& marker,
                    const py::object& linestyle, float markersize,
                    float alpha, const std::string& label,
                    const py::object& markevery,
                    const py::object& transform,
                    const py::object& pathEffects,
                    const py::kwargs& kw) {
                     // mpl plot(...) → list[Line2D].
                     py::list out;
                     PyLine2D ln;
                     if (y.is_none())
                         ln = axesPlot(a, implicitX(x), x, fmt, color,
                                       linewidth, marker, linestyle,
                                       markersize, alpha, label, markevery,
                                       transform, pathEffects);
                     else if (py::isinstance<py::str>(y) && fmt.is_none())
                         ln = axesPlot(a, implicitX(x), x, y, color,
                                       linewidth, marker, linestyle,
                                       markersize, alpha, label, markevery,
                                       transform, pathEffects);
                     else
                         ln = axesPlot(a, x, y, fmt, color, linewidth, marker,
                                       linestyle, markersize, alpha, label,
                                       markevery, transform, pathEffects);
                     applyLineKwargs(ln, kw);
                     out.append(py::cast(ln));
                     return out;
                 },
                 py::arg("x"), py::arg("y") = py::none(),
                 py::arg("fmt") = py::none(), py::arg("color") = py::none(),
                 py::arg("linewidth") = 1.5f, py::arg("marker") = py::none(),
                 py::arg("linestyle") = py::none(),
                 py::arg("markersize") = -1.0f, py::arg("alpha") = -1.0f,
                 py::arg("label") = "", py::arg("markevery") = py::none(),
                 py::arg("transform") = py::none(),
                 py::arg("path_effects") = py::none());
    cls_axes_1.def("scatter", &axesScatter,
                 py::arg("x"), py::arg("y"), py::arg("s") = py::none(),
                 py::arg("c") = py::none(), py::arg("marker") = py::none(),
                 py::arg("cmap") = py::none(), py::arg("norm") = py::none(),
                 py::arg("vmin") = py::none(), py::arg("vmax") = py::none(),
                 py::arg("alpha") = py::none(),
                 py::arg("linewidths") = py::none(),
                 py::arg("edgecolors") = py::none(),
                 py::arg("color") = py::none(), py::arg("label") = "",
                 py::arg("transform") = py::none(),
                 py::arg("path_effects") = py::none());
    cls_axes_1.def("bar",
                 [](PyAxes& a, const py::object& x,
                    const py::object& h, const py::object& color,
                    float width, const std::string& label,
                    const py::kwargs& kw) {
                     auto hv = toFloatsUnits(h, a, false);
                     plot::BarData b;
                     b.heights = hv;
                     if (isStringSeq(x)) {
                         // mpl categorical bar: string x → category ticks.
                         std::vector<std::string> cats;
                         for (auto item : py::reinterpret_borrow<py::sequence>(x))
                             cats.push_back(item.cast<std::string>());
                         a.ax->setXCategories(cats);
                     } else {
                         auto xv = toFloats(x);
                         if (xv.size() == hv.size())
                             for (float v : xv) b.labels.push_back(std::format("{}", v));
                     }
                     b.width = width;
                     if (auto c = parseColor(color); c.a > 0)
                         b.colors.assign(hv.size(), c);
                     // mpl patch kwargs (hatch/edgecolor/linewidth) render
                     // via a collection overlay clipped to the bar rects —
                     // added after the bars so the hatch lines draw on top.
                     std::vector<std::vector<plot::Point2D>> rects;
                     if (kw) {
                         for (size_t i = 0; i < hv.size(); ++i) {
                             float x0 = float(i) - width * 0.5f;
                             float x1 = float(i) + width * 0.5f;
                             rects.push_back({{x0, 0.0f}, {x1, 0.0f},
                                              {x1, hv[i]}, {x0, hv[i]}});
                         }
                     }
                     PyBarContainer bc;
                     bc.plot = a.ax->addPlot(
                         std::make_unique<plot::BarPlot>(std::move(b)));
                     // mpl: bar edgecolor='none' → hatch = hatch.color
                     // (black); explicit edgecolor sets both hatch+stroke.
                     if (!rects.empty())
                         addRegionOverlay(a, std::move(rects), kw,
                                          plot::Color::black());
                     bc.owner = a.owner; bc.ax = a.ax; bc.heights = hv;
                     bc.x.resize(hv.size());
                     std::iota(bc.x.begin(), bc.x.end(), 0.0f);
                     a.owner->containers_[a.ax].append(py::cast(bc));
                     return bc;
                 },
                 py::arg("x"), py::arg("height"), py::arg("color") = py::none(),
                 py::arg("width") = 0.8f, py::arg("label") = "");
    cls_axes_1.def("barh",
                 [](PyAxes& a, const py::object& y,
                    const py::object& w, const py::object& color,
                    float height, const std::string& label,
                    const py::kwargs& kw) {
                     auto wv = toFloatsUnits(w, a, true);
                     plot::BarData b;
                     b.heights = wv;
                     b.horizontal = true;
                     if (isStringSeq(y)) {
                         std::vector<std::string> cats;
                         for (auto item : py::reinterpret_borrow<py::sequence>(y))
                             cats.push_back(item.cast<std::string>());
                         a.ax->setYCategories(cats);
                     } else {
                         auto yv = toFloats(y);
                         if (yv.size() == wv.size())
                             for (float v : yv) b.labels.push_back(std::format("{}", v));
                     }
                     b.width = height;
                     if (auto c = parseColor(color); c.a > 0)
                         b.colors.assign(wv.size(), c);
                     std::vector<std::vector<plot::Point2D>> rects;
                     if (kw) {
                         for (size_t i = 0; i < wv.size(); ++i) {
                             float y0 = float(i) - height * 0.5f;
                             float y1 = float(i) + height * 0.5f;
                             rects.push_back({{0.0f, y0}, {wv[i], y0},
                                              {wv[i], y1}, {0.0f, y1}});
                         }
                     }
                     PyBarContainer bc;
                     bc.plot = a.ax->addPlot(
                         std::make_unique<plot::BarPlot>(std::move(b)));
                     if (!rects.empty())
                         addRegionOverlay(a, std::move(rects), kw,
                                          plot::Color::black());
                     bc.owner = a.owner; bc.ax = a.ax; bc.heights = wv;
                     bc.horizontal = true;
                     bc.x.resize(wv.size());
                     std::iota(bc.x.begin(), bc.x.end(), 0.0f);
                     a.owner->containers_[a.ax].append(py::cast(bc));
                     return bc;
                 },
                 py::arg("y"), py::arg("width"), py::arg("color") = py::none(),
                 py::arg("height") = 0.8f, py::arg("label") = "");
    cls_axes_1.def("imshow",
                 [](PyAxes& a, const py::object& values,
                    const py::object& cmap,
                    const std::string& interpolation,
                    const std::string& aspect, const std::string& origin,
                    const py::object& norm, const py::object& vmin,
                    const py::object& vmax, const py::object& alpha,
                    const py::object& extent, const py::object& resample,
                    const py::object& filternorm,
                    const py::object& interpolation_stage,
                    const py::object& url) {
                     auto grid = toGrid2D(values);
                     if (extent.is_none()) {
                         // mpl default extent: pixel centers at integer
                         // coords — (-0.5, w-0.5, h-0.5, -0.5) for
                         // origin='upper' (y verbatim, inverted axis).
                         grid.xRange = {-0.5f, float(grid.width) - 0.5f};
                         grid.yRange =
                             origin == "lower"
                                 ? plot::Range{-0.5f, float(grid.height) - 0.5f}
                                 : plot::Range{float(grid.height) - 0.5f, -0.5f};
                     } else {
                         // mpl extent=(left, right, bottom, top) — the data
                         // coordinates of the image corners.
                         auto e = extent.cast<py::sequence>();
                         if (py::len(e) != 4)
                             throw py::value_error(
                                 "extent must be (left, right, bottom, top)");
                         grid.xRange = {e[0].cast<float>(),
                                        e[1].cast<float>()};
                         grid.yRange = {e[2].cast<float>(),
                                        e[3].cast<float>()};
                     }
                     auto& h = a.ax->imshow(std::move(grid),
                                            cmapArg(cmap),
                                            interpolation, aspect, origin);
                     if (auto n = normArg(norm); n) h.setNorm(std::move(n));
                     if (!vmin.is_none() || !vmax.is_none())
                         h.setClim(
                             vmin.is_none() ? std::optional<float>{}
                                            : std::optional{vmin.cast<float>()},
                             vmax.is_none() ? std::optional<float>{}
                                            : std::optional{vmax.cast<float>()});
                     if (!alpha.is_none()) h.setAlpha(alpha.cast<float>());
                     // resample/filternorm/interpolation_stage/url accepted
                     // for signature parity (interpolation selects the
                     // sampler directly).
                     // mpl imshow → set_extent → update_datalim + the
                     // autoscale flag makes viewLim track dataLim eagerly.
                     a.ax->autoscaleView();
                     auto im = py::cast(PyImage{a.owner, a.ax, &h});
                     a.owner->currentMappable_[a.ax] = im;
                     return im;
                 },
                 py::arg("values"), py::arg("cmap") = py::none(),
                 py::arg("interpolation") = "nearest",
                 py::arg("aspect") = "equal", py::arg("origin") = "upper",
                 py::arg("norm") = py::none(), py::arg("vmin") = py::none(),
                 py::arg("vmax") = py::none(), py::arg("alpha") = py::none(),
                 py::arg("extent") = py::none(),
                 py::arg("resample") = py::none(),
                 py::arg("filternorm") = py::none(),
                 py::arg("interpolation_stage") = py::none(),
                 py::arg("url") = py::none());
    cls_axes_1.def("hist",
                 [](PyAxes& a, const py::object& samples, int bins,
                    const py::object& color, const std::string& label,
                    const py::kwargs& kw) {
                     plot::HistConfig cfg;
                     cfg.bins = plot::HistBinMethod::Fixed;
                     cfg.binCount = bins;
                     cfg.label = label;
                     if (auto c = parseColor(color); c.a > 0) cfg.color = c;
                     plot::HistPlot* hp;
                     if (py::isinstance<py::sequence>(samples)
                         && py::len(samples) > 0
                         && py::isinstance<py::sequence>(samples.attr("__getitem__")(0))) {
                         // list of datasets
                         std::vector<std::vector<float>> ds;
                         for (auto item : py::reinterpret_borrow<py::sequence>(samples))
                             ds.push_back(toFloats(py::reinterpret_borrow<py::object>(item)));
                         hp = static_cast<plot::HistPlot*>(a.ax->addPlot(
                             std::make_unique<plot::HistPlot>(
                                 std::move(ds), cfg)));
                     } else {
                         hp = static_cast<plot::HistPlot*>(a.ax->addPlot(
                             std::make_unique<plot::HistPlot>(
                                 toFloats(samples), cfg)));
                     }
                     // mpl returns (n, bins, patches) — eagerly computed.
                     hp->ensureComputed();
                     if (kw) {
                         const auto& edges = hp->binEdges();
                         std::vector<std::vector<plot::Point2D>> rects;
                         for (auto& hs : hp->binHeightsAll())
                             for (size_t i = 0; i + 1 < edges.size() &&
                                            i < hs.size(); ++i)
                                 rects.push_back({{edges[i], 0.0f},
                                                  {edges[i + 1], 0.0f},
                                                  {edges[i + 1], hs[i]},
                                                  {edges[i], hs[i]}});
                         addRegionOverlay(a, std::move(rects), kw,
                                          plot::Color::black());
                     }
                     PyBarContainer bc;
                     bc.owner = a.owner;
                     bc.ax = a.ax;
                     bc.plot = hp;
                     bc.heights = hp->binHeights();
                     const auto& all = hp->binHeightsAll();
                     py::object n =
                         all.size() == 1
                             ? py::cast(all.front())
                             : py::cast(all);
                     return py::make_tuple(n, py::cast(hp->binEdges()),
                                           py::cast(bc));
                 },
                 py::arg("samples"), py::arg("bins") = 10,
                 py::arg("color") = py::none(), py::arg("label") = "");
}

} // namespace vpbind

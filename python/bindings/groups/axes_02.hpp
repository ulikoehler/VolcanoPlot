// axes bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_002(py::class_<PyAxes>& cls_axes_1) {
    cls_axes_1.def("errorbar",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& yerr, const py::object& xerr,
                    const std::string& fmt, const py::object& color,
                    const std::string& label,
                    const py::object& ecolor, const py::object& elinewidth,
                    const py::object& capsize, const py::object& capthick,
                    const py::object& marker, const py::object& markersize,
                    const py::object& linestyle,
                    const py::object& linewidth) {
                     auto xv = toFloatsUnits(x, a, true),
                          yv = toFloatsUnits(y, a, false);
                     plot::ErrorbarConfig cfg;
                     cfg.label = label;
                     // mpl defaults in points: lw=1.5, elinewidth→lw,
                     // markersize=6. The config is point-based end-to-end —
                     // no px conversion here (render time does dpi/72).
                     cfg.lineWidth = 1.5f;
                     cfg.errorbarWidth = 1.5f;
                     cfg.markerSize = 6.0f;
                     // mpl fmt='' → line + error bars, no markers;
                     // fmt='none' (case-insensitive) → error bars only.
                     // Reuse the plot() fmt parser on a temp Series2D.
                     cfg.drawMarker = false;
                     cfg.drawLine = true;
                     std::string fmtLow = fmt;
                     for (auto& ch : fmtLow) ch = char(std::tolower(ch));
                     if (fmtLow == "none") {
                         cfg.drawMarker = false;
                         cfg.drawLine = false;
                     } else if (!fmt.empty()) {
                         plot::Series2D fs;
                         applyFmt(fs, fmt);
                         cfg.drawMarker =
                             fs.marker != plot::MarkerStyle::None;
                         cfg.drawLine =
                             fs.lineStyle != plot::LineStyle::None;
                         if (fs.color.a > 0)
                             cfg.color = cfg.markerColor = fs.color;
                     }
                     // mpl forwards the Line2D kwargs onto the data line.
                     if (!marker.is_none()) {
                         auto ms = marker.cast<std::string>();
                         if (ms == "none" || ms == "None" || ms.empty())
                             cfg.drawMarker = false;
                         else
                             cfg.drawMarker = true;
                     }
                     if (!markersize.is_none())
                         cfg.markerSize = markersize.cast<float>();
                     if (!linestyle.is_none()) {
                         auto ls = plot::lineStyleFromString(
                             linestyle.cast<std::string>());
                         if (!ls)
                             throw std::invalid_argument(
                                 "unrecognized linestyle spec");
                         cfg.drawLine = *ls != plot::LineStyle::None;
                     }
                     if (!linewidth.is_none())
                         cfg.lineWidth = linewidth.cast<float>();
                     if (!yerr.is_none()) cfg.yerr = toFloats(yerr);
                     if (!xerr.is_none()) cfg.xerr = toFloats(xerr);
                     if (auto c = parseColor(color); c.a > 0) {
                         cfg.color = c;
                         cfg.markerColor = c;
                     }
                     // mpl ecolor=None falls back to the line color.
                     cfg.errorbarColor =
                         ecolor.is_none() ? cfg.color
                                          : parseColor(ecolor);
                     if (!elinewidth.is_none())
                         cfg.errorbarWidth = elinewidth.cast<float>();
                     if (!capsize.is_none()) {
                         cfg.capSize = capsize.cast<float>();
                         cfg.drawCaps = cfg.capSize > 0;
                     }
                     const bool hasXerr =
                         !cfg.xerr.empty() || !cfg.xerrLower.empty();
                     const bool hasYerr =
                         !cfg.yerr.empty() || !cfg.yerrLower.empty();
                     auto* p = static_cast<plot::ErrorbarPlot*>(
                         a.ax->addPlot(
                             std::make_unique<plot::ErrorbarPlot>(
                                 std::move(xv), std::move(yv),
                                 std::move(cfg))));
                     // mpl returns an ErrorbarContainer.
                     PyErrorbarContainer c{a.owner, a.ax, p, nullptr,
                                           hasXerr, hasYerr};
                     return py::cast(c);
                 },
                 py::arg("x"), py::arg("y"),
                 py::arg("yerr") = py::none(), py::arg("xerr") = py::none(),
                 py::arg("fmt") = "",
                 py::arg("color") = py::none(), py::arg("label") = "",
                 py::arg("ecolor") = py::none(),
                 py::arg("elinewidth") = py::none(),
                 py::arg("capsize") = py::none(),
                 py::arg("capthick") = py::none(),
                 py::arg("marker") = py::none(),
                 py::arg("markersize") = py::none(),
                 py::arg("linestyle") = py::none(),
                 py::arg("linewidth") = py::none());
    cls_axes_1.def("stem",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& color, const std::string& label,
                    const py::object& bottom) {
                     auto xv = toFloatsUnits(x, a, true),
                          yv = toFloatsUnits(y, a, false);
                     plot::StemConfig cfg;
                     cfg.label = label;
                     // mpl defaults: stemlines/baseline lw = lines.linewidth
                     // (1.5pt), markerfmt='o' at lines.markersize (6pt) —
                     // points end-to-end, converted at render time.
                     cfg.lineWidth = 1.5f;
                     cfg.baselineWidth = 1.5f;
                     cfg.markerSize = 6.0f;
                     if (!bottom.is_none())
                         cfg.baseline = bottom.cast<float>();
                     if (auto c = parseColor(color); c.a > 0) {
                         cfg.lineColor = c; cfg.markerColor = c;
                     }
                     auto* p = static_cast<plot::StemPlot*>(
                         a.ax->addPlot(
                             std::make_unique<plot::StemPlot>(
                                 std::move(xv), std::move(yv), cfg)));
                     // mpl returns a StemContainer.
                     return py::cast(
                         PyStemContainer{a.owner, a.ax, p});
                 },
                 py::arg("x"), py::arg("y"), py::arg("color") = py::none(),
                 py::arg("label") = "", py::arg("bottom") = py::none());
    cls_axes_1.def("step",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const std::string& where, const py::object& color,
                    const std::string& label) {
                     auto xv = toFloatsUnits(x, a, true),
                          yv = toFloatsUnits(y, a, false);
                     auto w = where == "post" ? plot::StepWhere::Post
                            : where == "mid"  ? plot::StepWhere::Mid
                                              : plot::StepWhere::Pre;
                     auto c = parseColor(color);
                     auto p = std::make_unique<plot::StepPlot>(
                         std::move(xv), std::move(yv), w,
                         c.a > 0 ? c : plot::Color::blue());
                     p->setLabel(label);
                     auto* raw = a.ax->addPlot(std::move(p));
                     py::list out;
                     out.append(wrapArtist(a.owner, a.ax, raw));
                     return out;
                 },
                 py::arg("x"), py::arg("y"), py::arg("where") = "pre",
                 py::arg("color") = py::none(), py::arg("label") = "");
    cls_axes_1.def("fill_between",
                 [](PyAxes& a, const py::object& x, const py::object& y1,
                    const py::object& y2, const py::object& where,
                    bool interpolate, const py::object& color,
                    const py::kwargs& kw) {
                     auto c = parseColor(color);
                     if (c.a == 0) c = plot::Color::fromRgba8(31, 119, 180, 128);
                     auto xv = toFloatsUnits(x, a, true);
                     auto y1v = toFloatList(y1);
                     if (y1v.size() == 1) y1v.assign(xv.size(), y1v[0]);
                     std::vector<float> y2v(xv.size(), 0.0f);
                     if (!y2.is_none()) {
                         y2v = toFloatList(y2);  // mpl broadcasts scalars
                         if (y2v.size() == 1) y2v.assign(xv.size(), y2v[0]);
                     }
                     // mpl collection kwargs: hatch/edge/lw overlay on the
                     // filled polygon (split into `where` runs like mpl).
                     std::vector<std::vector<plot::Point2D>> overlay;
                     if (kw) {
                         size_t n = xv.size();
                         auto polyFor = [&](size_t i0, size_t i1) {
                             std::vector<plot::Point2D> poly;
                             for (size_t i = i0; i <= i1 && i < n; ++i)
                                 poly.push_back({xv[i], y1v[i]});
                             for (size_t i = i1 + 1; i > i0 + 1; --i)
                                 poly.push_back({xv[i - 1], y2v[i - 1]});
                             return poly;
                         };
                         std::vector<bool> wv;
                         if (!where.is_none())
                             wv = where.cast<std::vector<bool>>();
                         if (wv.empty()) {
                             if (n >= 2) overlay.push_back(polyFor(0, n - 1));
                         } else {
                             size_t i = 0;
                             while (i < n && i < wv.size()) {
                                 while (i < n && i < wv.size() && !wv[i]) ++i;
                                 size_t s = i;
                                 while (i < n && i < wv.size() && wv[i]) ++i;
                                 if (i - s >= 2)
                                     overlay.push_back(polyFor(s, i - 1));
                             }
                         }
                     }
                     std::unique_ptr<plot::FillBetweenPlot> p;
                     if (y2.is_none())
                         p = std::make_unique<plot::FillBetweenPlot>(
                             std::move(xv), std::move(y1v), c);
                     else
                         p = std::make_unique<plot::FillBetweenPlot>(
                             std::move(xv), std::move(y1v), std::move(y2v), c);
                     if (!where.is_none())
                         p->setWhere(where.cast<std::vector<bool>>(),
                                     interpolate);
                     auto* raw = a.ax->addPlot(std::move(p));
                     if (!overlay.empty())
                         addRegionOverlay(a, std::move(overlay), kw, c);
                     return wrapArtist(a.owner, a.ax, raw);
                 },
                 py::arg("x"), py::arg("y1"), py::arg("y2") = py::none(),
                 py::arg("where") = py::none(), py::arg("interpolate") = false,
                 py::arg("color") = py::none());

            // mpl ax.contour([X, Y,] Z, [levels], **kwargs).
    cls_axes_1.def("contour",
                 [](PyAxes& a, const py::args& args,
                    const py::kwargs& kw) -> PyQuadContourSet {
                     plot::ContourConfig cfg;
                     cfg.cmap = &cmapByName(
                         kw && kw.contains("cmap")
                             ? kw["cmap"].cast<std::string>()
                             : "viridis");
                     cfg.clabel = kw && kw.contains("clabel") &&
                                  kw["clabel"].cast<bool>();
                     auto g = contourArgs(args, kw, cfg);
                     auto* pp = new plot::ContourPlot(std::move(g),
                                                      std::move(cfg));
                     pp->ensureLevels();  // mpl computes levels eagerly
                     auto* p = a.ax->addPlot(
                         std::shared_ptr<plot::ContourPlot>(pp));
                     return PyQuadContourSet{{a.owner, a.ax, p, {}}};
                 });
            // mpl ax.contourf([X, Y,] Z, [levels], **kwargs).
    cls_axes_1.def("contourf",
                 [](PyAxes& a, const py::args& args,
                    const py::kwargs& kw) -> PyQuadContourSet {
                     plot::ContourConfig cfg;
                     cfg.cmap = &cmapByName(
                         kw && kw.contains("cmap")
                             ? kw["cmap"].cast<std::string>()
                             : "viridis");
                     auto g = contourArgs(args, kw, cfg);
                     if (kw && kw.contains("hatches") &&
                         !kw["hatches"].is_none()) {
                         // mpl: hatches is a sequence cycled over level
                         // bands; a bare string applies to all bands.
                         py::object hatches =
                             kw["hatches"].cast<py::object>();
                         if (py::isinstance<py::str>(hatches))
                             cfg.hatches = {hatches.cast<std::string>()};
                         else
                             cfg.hatches =
                                 hatches.cast<std::vector<std::string>>();
                     }
                     auto* pp = new plot::ContourfPlot(std::move(g),
                                                       std::move(cfg));
                     pp->ensureLevels();
                     auto* p = a.ax->addPlot(
                         std::shared_ptr<plot::ContourfPlot>(pp));
                     return PyQuadContourSet{{a.owner, a.ax, p, {}}};
                 });
            // mpl ax.clabel(CS, levels=None, fontsize=None, colors=None):
            // turn on level labels for a ContourSet.
    cls_axes_1.def("clabel",
                 [](PyAxes& a, PyContourSet& cs, const py::object& levels,
                    const py::object& colors) {
                     auto* c = cs.cfg();
                     if (!c)
                         throw std::invalid_argument(
                             "clabel expects a contour/contourf result");
                     c->clabel = true;
                     if (!levels.is_none())
                         c->clabelLevels = toFloats(levels);
                     if (!colors.is_none())
                         c->clabelColor = parseColor(colors);
                     cs.touch();
                     // mpl returns the list of Text label artists; the
                     // labels are laid out lazily at draw time.
                     return py::list();
                 },
                 py::arg("CS"), py::arg("levels") = py::none(),
                 py::arg("colors") = py::none(),
                 "mpl ax.clabel(CS) — label a ContourSet's levels.");
            // mpl ax.fill(*args): x,y[,fmt] groups → closed polygons.
}

} // namespace vpbind

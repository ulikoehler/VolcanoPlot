// pyplot bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void pyplot_001(py::module_& m) {
    m.def("_figure_impl",
          [](const py::object& num, const py::object& figsize,
             const py::object& dpiObj, const py::object& facecolor,
             const py::object& edgecolor, bool frameon, bool clear,
             const py::object& layout) {
              float dpi = dpiObj.is_none() ? 100.0f : dpiObj.cast<float>();
              // mpl figure(num): int → Figure.number, str → label,
              // Figure → activate. Existing figure → activate (+clear).
              std::shared_ptr<PyFigure> found;
              int numI = -1;
              std::string label;
              if (num.is_none()) {
                  numI = gFigReg.empty() ? 1
                      : std::ranges::max(gFigReg | std::views::transform(
                            &FigRegEntry::num)) + 1;
              } else if (py::isinstance<py::int_>(num)) {
                  numI = num.cast<int>();
                  for (auto& e : gFigReg)
                      if (e.num == numI) found = e.fig;
              } else if (py::isinstance<py::str>(num)) {
                  label = num.cast<std::string>();
                  for (auto& e : gFigReg)
                      if (e.label == label) found = e.fig;
              } else {
                  // Figure/SubFigure instance → activate its root.
                  auto f = num.cast<std::shared_ptr<PyFigure>>();
                  found = f->root_ ? f->root_ : f;
                  gCurrentFig = found;
                  if (clear) found->fig().clear();
                  return found;
              }
              if (found) {
                  gCurrentFig = found;
                  if (clear) found->fig().clear();
                  return found;
              }
              if (numI < 0) {
                  numI = gFigReg.empty() ? 1
                      : std::ranges::max(gFigReg | std::views::transform(
                            &FigRegEntry::num)) + 1;
              }
              auto f = std::make_shared<PyFigure>(
                  figsize.is_none() ? 640u
                      : uint32_t(figsize.cast<std::pair<double,double>>().first * dpi + 0.5),
                  figsize.is_none() ? 480u
                      : uint32_t(figsize.cast<std::pair<double,double>>().second * dpi + 0.5),
                  dpi);
              if (!facecolor.is_none()) {
                  f->fig().style().faceColor =
                      parseColor(facecolor);
              }
              if (!edgecolor.is_none()) {
                  f->fig().style().edgeColor =
                      parseColor(edgecolor);
              }
              f->fig().style().frameOn = frameon;
              if (!layout.is_none())
                  installLayoutEngine(*f, layout, py::kwargs());
              registerFigure(f, numI, label);
              return f;
          },
          py::arg("num") = py::none(), py::arg("figsize") = py::none(),
          py::arg("dpi") = py::none(), py::arg("facecolor") = py::none(),
          py::arg("edgecolor") = py::none(), py::arg("frameon") = true,
          py::arg("clear") = false, py::arg("layout") = py::none(),
          "mpl plt.figure(num, figsize, dpi, ...) — create or activate.");
    m.def("gcf", [] { return gcf(); });
    m.def("gca", [] { return gca(); });
    m.def("subplots",
             [](uint32_t nrows, uint32_t ncols, const py::object& figsize,
                float dpi, const py::object& sharex,
                const py::object& sharey, const py::object& projection,
                const py::object& subplot_kw) -> py::object {
                 auto f = std::make_shared<PyFigure>(
                     figsize.is_none() ? 640u
                         : uint32_t(figsize.cast<std::pair<double,double>>().first * dpi + 0.5),
                     figsize.is_none() ? 480u
                         : uint32_t(figsize.cast<std::pair<double,double>>().second * dpi + 0.5),
                     dpi);
                 registerFigure(f, allocFigNum(), "");
                 // mpl: projection kwarg or subplot_kw={'projection': ...}.
                 std::string proj;
                 if (!projection.is_none())
                     proj = projNameFrom(projection);
                 else if (!subplot_kw.is_none()) {
                     auto d = subplot_kw.cast<py::dict>();
                     if (d.contains("projection"))
                         proj = projNameFrom(d["projection"]);
                 }
                 py::list axs;
                 for (uint32_t r = 0; r < nrows; ++r)
                     for (uint32_t c = 0; c < ncols; ++c) {
                         auto* ax = f->fig().subplot2grid({nrows, ncols}, {r, c});
                         if (!proj.empty()) ax->setProjection(proj);
                         axs.append(typedAxes(wrapAxes(f, ax)));
                     }
                 // mpl sharex/sharey: True → all share with the first
                 // axes; an Axes → share with it; "col"/"row" share per
                 // column/row.
                 auto applyShare = [&](const py::object& sh, bool isX) {
                     if (sh.is_none()) return;
                     if (py::isinstance<PyAxes>(sh)) {
                         auto* other = sh.cast<PyAxes>().ax;
                         for (auto item : axs) {
                             auto* ax = item.cast<PyAxes>().ax;
                             if (ax != other)
                                 isX ? ax->shareX(*other)
                                     : ax->shareY(*other);
                         }
                         return;
                     }
                     // bool or string form.
                     std::string mode;
                     if (py::isinstance<py::bool_>(sh) ||
                         py::isinstance<py::int_>(sh))
                         mode = sh.cast<bool>() ? "all" : "none";
                     else mode = sh.cast<std::string>();
                     if (mode == "none" || mode == "false") return;
                     auto getAx = [&](uint32_t r, uint32_t c) {
                         return axs[size_t(r) * ncols + c]
                             .cast<PyAxes>()
                             .ax;
                     };
                     for (uint32_t r = 0; r < nrows; ++r)
                         for (uint32_t c = 0; c < ncols; ++c) {
                             auto* ax = getAx(r, c);
                             plot::Axes* other = nullptr;
                             if (mode == "all")
                                 other = getAx(0, 0);
                             else if (mode == "col")
                                 other = getAx(0, c);
                             else if (mode == "row")
                                 other = getAx(r, 0);
                             else if (mode != "none")
                                 throw std::runtime_error(
                                     "sharex/sharey must be bool, 'all', "
                                     "'none', 'row', or 'col'");
                             if (other && other != ax)
                                 isX ? ax->shareX(*other)
                                     : ax->shareY(*other);
                         }
                 };
                 applyShare(sharex, true);
                 applyShare(sharey, false);
                 // mpl shared-axis label redundancy removal.
                 auto shareMode = [](const py::object& sh) {
                     if (sh.is_none()) return std::string("none");
                     if (py::isinstance<py::bool_>(sh) ||
                         py::isinstance<py::int_>(sh))
                         return sh.cast<bool>() ? std::string("all")
                                                : std::string("none");
                     if (py::isinstance<PyAxes>(sh))
                         return std::string("all");
                     return sh.cast<std::string>();
                 };
                 {
                     std::vector<std::vector<plot::Axes*>> grid(
                         nrows, std::vector<plot::Axes*>(ncols));
                     for (uint32_t r = 0; r < nrows; ++r)
                         for (uint32_t c = 0; c < ncols; ++c)
                             grid[r][c] = axs[size_t(r) * ncols + c]
                                 .cast<PyAxes>().ax;
                     hideSharedTickLabels(grid, shareMode(sharex),
                                          shareMode(sharey));
                 }
                 // mpl: single axes returned directly, grid as array
                 if (axs.size() == 1)
                     return py::make_tuple(f, axs[0]);
                 return py::make_tuple(f, axs);
             },
             py::arg("nrows") = 1, py::arg("ncols") = 1,
             py::arg("figsize") = py::none(), py::arg("dpi") = 100.0f,
             py::arg("sharex") = py::none(), py::arg("sharey") = py::none(),
             py::arg("projection") = py::none(),
             py::arg("subplot_kw") = py::none());
    m.def("plot",
             [](const py::object& x, const py::object& y,
                const py::object& fmt, const py::object& color,
                float linewidth, const py::object& marker,
                const py::object& linestyle, float markersize,
                float alpha, const std::string& label,
                const py::object& markevery,
                const py::object& transform,
                const py::object& pathEffects,
                const py::kwargs& kw) {
                 auto a = gca();
                 // mpl plot(y), plot(y, fmt), plot(x, y), plot(x, y, fmt).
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
                 return py::cast(ln);
             },
             py::arg("x"), py::arg("y") = py::none(),
             py::arg("fmt") = py::none(), py::arg("color") = py::none(),
             py::arg("linewidth") = 1.5f, py::arg("marker") = py::none(),
             py::arg("linestyle") = py::none(),
             py::arg("markersize") = -1.0f, py::arg("alpha") = -1.0f,
             py::arg("label") = "", py::arg("markevery") = py::none(),
             py::arg("transform") = py::none(),
             py::arg("path_effects") = py::none());
    m.def("scatter",
             [](const py::object& x, const py::object& y,
                const py::object& s, const py::object& c,
                const py::object& marker, const py::object& cmap,
                const py::object& norm, const py::object& vmin,
                const py::object& vmax, const py::object& alpha,
                const py::object& linewidths, const py::object& edgecolors,
                const py::object& color, const std::string& label,
                const py::object& transform, const py::object& pathEffects) {
                 auto a = gca();
                 return axesScatter(a, x, y, s, c, marker, cmap, norm,
                                    vmin, vmax, alpha, linewidths,
                                    edgecolors, color, label, transform,
                                    pathEffects);
             },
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
    m.def("xlabel",
             [](const std::string& s, const py::kwargs& kw) {
                 auto a = gca();
                 a.ax->style().xAxis.label = s;
                 applyFontKwargs(a.ax->style().xAxis.labelFont, kw);
             },
             py::arg("xlabel"));
    m.def("ylabel",
             [](const std::string& s, const py::kwargs& kw) {
                 auto a = gca();
                 a.ax->style().yAxis.label = s;
                 applyFontKwargs(a.ax->style().yAxis.labelFont, kw);
             },
             py::arg("ylabel"));
    m.def("title",
             [](const std::string& s, const py::kwargs& kw) {
                 auto a = gca();
                 a.ax->setTitle(s);
                 applyFontKwargs(a.ax->style().title.font, kw);
                 return PyTitle{a.owner, a.ax};
             },
             py::arg("label"));
    m.def("suptitle",
             [](const std::string& s, const py::kwargs& kw) {
                 auto f = gcf();
                 f->fig().suptitle(s);
                 applyFontKwargs(f->fig().style().title.font, kw);
                 if (kw && kw.contains("color"))
                     f->fig().style().title.color =
                         parseColor(kw["color"]);
                 return PyTitle{f, nullptr};
             },
             py::arg("t"));
        // mpl plt.xlim/ylim: zero args query, args/kwargs set.
    m.def("xlim",
             [](const py::args& args, const py::kwargs& kw) -> py::tuple {
                 auto a = gca();
                 if (args.empty() && (!kw || kw.empty())) {
                     auto v = a.ax->xlim();
                     py::tuple out(2);
                     out[0] = v.min;
                     out[1] = v.max;
                     return out;
                 }
                 return applySetLim(a, true, args, kw);
             });
    m.def("ylim",
             [](const py::args& args, const py::kwargs& kw) -> py::tuple {
                 auto a = gca();
                 if (args.empty() && (!kw || kw.empty())) {
                     auto v = a.ax->ylim();
                     py::tuple out(2);
                     out[0] = v.min;
                     out[1] = v.max;
                     return out;
                 }
                 return applySetLim(a, false, args, kw);
             });
    m.def("xscale",
             [](const py::object& v, const py::kwargs& kw) {
                 auto a = gca();
                 setAxisScale(a, true, v, kw);
             },
             py::arg("scale"));
}

} // namespace vpbind

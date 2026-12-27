// axes bindings — generated part 10
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_010(py::class_<PyAxes>& cls_axes_1) {
    cls_axes_1.def("pie",
                 [](PyAxes& a, const py::object& x, const py::object& labels,
                    const py::object& colors, const py::object& explode,
                    const py::object& autopct, float pctdistance,
                    const py::object& labeldistance, float startangle,
                    float radius, bool counterclock, const py::object& center,
                    bool normalize, bool rotatelabels, bool frame,
                    bool donut, float innerRadius,
                    const py::kwargs& kw) {
                     plot::PieData d;
                     d.values = toFloats(x);
                     if (!labels.is_none())
                         d.labels =
                             labels.cast<std::vector<std::string>>();
                     d.colors = toColors(colors, plot::Color::black());
                     if (!explode.is_none())
                         d.explode = toFloatList(explode);
                     if (py::isinstance<py::str>(autopct))
                         d.autopct = autopct.cast<std::string>();
                     else if (!autopct.is_none()) {
                         auto fn = autopct.cast<py::function>();
                         d.autopctFn = [fn](double pct) {
                             py::gil_scoped_acquire g;
                             return fn(pct).cast<std::string>();
                         };
                     }
                     d.pctDistance = pctdistance;
                     // mpl labeldistance=None → labels drawn inside wedges
                     // are suppressed entirely.
                     d.labelDistance =
                         labeldistance.is_none()
                             ? std::numeric_limits<float>::quiet_NaN()
                             : labeldistance.cast<float>();
                     d.startAngle = startangle;
                     d.radius = radius;
                     d.counterclock = counterclock;
                     if (!center.is_none()) {
                         auto c = toFloats(center);
                         if (c.size() >= 2) d.center = {c[0], c[1]};
                     }
                     d.normalize = normalize;
                     d.rotatelabels = rotatelabels;
                     d.frame = frame;
                     d.donut = donut;
                     d.innerRadius = innerRadius;
                     // mpl wedge geometry for the hatch/edge overlay
                     // (theta in circle fractions; explode offsets along
                     // the bisector).
                     std::vector<std::vector<plot::Point2D>> wedgePolys;
                     if (kw) {
                         float total = 0;
                         for (float v : d.values) total += v;
                         float denom = normalize ? total : 1.0f;
                         float dir = counterclock ? 1.0f : -1.0f;
                         float theta1 = startangle / 360.0f;
                         for (size_t i = 0; i < d.values.size(); ++i) {
                             float frac = denom != 0 ? d.values[i] / denom
                                                     : 0.0f;
                             float theta2 = theta1 + dir * frac;
                             float thetam =
                                 3.14159265f * (theta1 + theta2);
                             float expl = 0.0f;
                             if (!d.explode.empty())
                                 expl = d.explode.size() == 1
                                     ? d.explode[0]
                                     : (i < d.explode.size()
                                            ? d.explode[i] : 0.0f);
                             plot::Point2D c{
                                 d.center.x + expl * std::cos(thetam),
                                 d.center.y + expl * std::sin(thetam)};
                             std::vector<plot::Point2D> poly{c};
                             int steps = std::max(
                                 4, int(std::abs(frac) * 64));
                             float a0 = theta1 * 2.0f * 3.14159265f;
                             float a1 = theta2 * 2.0f * 3.14159265f;
                             for (int s = 0; s <= steps; ++s) {
                                 float ang = a0 + (a1 - a0) * s / steps;
                                 poly.push_back({
                                     c.x + radius * std::cos(ang),
                                     c.y + radius * std::sin(ang)});
                             }
                             poly.push_back(c);
                             wedgePolys.push_back(std::move(poly));
                             theta1 = theta2;
                         }
                     }
                     auto& p = a.ax->pie(std::move(d));
                     if (!wedgePolys.empty())
                         addRegionOverlay(a, std::move(wedgePolys), kw,
                                          plot::Color::black());
                     // mpl returns (wedges, texts [, autotexts]).
                     py::list wedges, texts;
                     wedges.append(wrapArtist(a.owner, a.ax, &p));
                     return py::make_tuple(wedges, texts);
                 },
                 py::arg("x"), py::arg("labels") = py::none(),
                 py::arg("colors") = py::none(),
                 py::arg("explode") = py::none(),
                 py::arg("autopct") = py::none(),
                 py::arg("pctdistance") = 0.6f,
                 py::arg("labeldistance") = py::float_(1.1f),
                 py::arg("startangle") = 0.0f, py::arg("radius") = 1.0f,
                 py::arg("counterclock") = true,
                 py::arg("center") = py::none(),
                 py::arg("normalize") = true,
                 py::arg("rotatelabels") = false,
                 py::arg("frame") = false,
                 py::arg("donut") = false,
                 py::arg("inner_radius") = 0.0f);
    cls_axes_1.def("stackplot",
                 [](PyAxes& a, const py::object& x, const py::args& ys,
                    const py::object& colors, const py::object& labels,
                    const std::string& baseline) {
                     // mpl stackplot(x, *y): each arg is a dataset —
                     // a flat 1-D series becomes one row, a 2-D array
                     // contributes one row per sub-array (np.row_stack).
                     std::vector<std::vector<float>> rows;
                     for (auto y : ys) {
                         auto r = toRows(py::reinterpret_borrow<py::object>(y));
                         std::move(r.begin(), r.end(), std::back_inserter(rows));
                     }
                     std::vector<std::string> labs;
                     if (!labels.is_none())
                         labs = labels.cast<std::vector<std::string>>();
                     auto p = std::make_unique<plot::StackPlot>(
                         toFloats(x), std::move(rows),
                         toColors(colors, plot::Color::black()),
                         std::move(labs));
                     p->setBaseline(baseline);
                     auto* raw = a.ax->addPlot(std::move(p));
                     py::list out;
                     out.append(wrapArtist(a.owner, a.ax, raw));
                     return out;
                 },
                 py::arg("x"), py::arg("colors") = py::none(),
                 py::arg("labels") = py::none(),
                 py::arg("baseline") = "zero");
    cls_axes_1.def("hexbin",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    int gridsize, const py::object& cmap, int mincnt) {
                     plot::HexbinConfig cfg;
                     cfg.gridsize = gridsize;
                     cfg.minCount = mincnt;
                     if (!cmap.is_none()) cfg.cmap = &cmapArg(cmap);
                     auto* p = a.ax->addPlot(
                         std::make_unique<plot::HexbinPlot>(
                             toFloats(x), toFloats(y), cfg));
                     return wrapArtist(a.owner, a.ax, p);
                 },
                 py::arg("x"), py::arg("y"), py::arg("gridsize") = 50,
                 py::arg("cmap") = py::none(), py::arg("mincnt") = 0);
    cls_axes_1.def("quiver",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& u, const py::object& v,
                    const py::object& color, float scale,
                    const std::string& pivot, const std::string& label) {
                     auto [uv, ud] = flat2d(u);
                     auto [vv, vd] = flat2d(v);
                     if (ud != vd)
                         throw std::invalid_argument("u and v shapes differ");
                     auto [nru, ncu] = ud;
                     // mpl quiver accepts 1D or 2D x/y — 2D x/y matching
                     // u/v flatten row-major; 1D x/y expand to a meshgrid.
                     auto [xf, xd] = flat2d(x);
                     auto [yf, yd] = flat2d(y);
                     std::vector<float> xv, yv;
                     if (xd == ud && yd == ud && nru > 0) {
                         xv = std::move(xf);
                         yv = std::move(yf);
                     } else {
                         xv = std::move(xf);
                         yv = std::move(yf);
                         if (nru > 1 && xv.size() == ncu &&
                             yv.size() == nru) {
                         std::vector<float> xe, ye;
                         xe.reserve(size_t(nru) * ncu);
                         ye.reserve(size_t(nru) * ncu);
                             for (uint32_t j = 0; j < nru; ++j)
                                 for (uint32_t i = 0; i < ncu; ++i) {
                                     xe.push_back(xv[i]);
                                     ye.push_back(yv[j]);
                                 }
                             xv = std::move(xe);
                             yv = std::move(ye);
                         }
                     }
                     plot::QuiverConfig cfg;
                     cfg.color = lineColor(color, plot::Color::black());
                     cfg.scale = scale;
                     cfg.label = label;
                     if (pivot == "middle" || pivot == "mid")
                         cfg.pivot = plot::QuiverConfig::Pivot::Middle;
                     else if (pivot == "tip")
                         cfg.pivot = plot::QuiverConfig::Pivot::Tip;
                     auto* q = a.ax->addPlot(
                         std::make_unique<plot::QuiverPlot>(
                             std::move(xv), std::move(yv), std::move(uv),
                             std::move(vv), cfg));
                     return PyQuiver{a.owner, a.ax,
                                     static_cast<plot::QuiverPlot*>(q)};
                 },
                 py::arg("x"), py::arg("y"), py::arg("u"), py::arg("v"),
                 py::arg("color") = py::none(), py::arg("scale") = 0.0f,
                 py::arg("pivot") = "tail", py::arg("label") = "");
    cls_axes_1.def("streamplot",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& u, const py::object& v, float density,
                    const py::object& color, float linewidth, bool arrows) {
                     auto gu = toGrid2D(u), gv = toGrid2D(v);
                     if (!x.is_none() && !y.is_none()) {
                         auto xv = toFloats(x), yv = toFloats(y);
                         if (xv.size() >= 2) {
                             gu.xRange = gv.xRange = {xv.front(), xv.back()};
                         }
                         if (yv.size() >= 2) {
                             gu.yRange = gv.yRange = {yv.front(), yv.back()};
                         }
                     }
                     plot::StreamConfig cfg;
                     cfg.density = density;
                     cfg.color = lineColor(color, plot::Color::black());
                     cfg.lineWidth = linewidth * pt2px(*a.ax);
                     cfg.arrows = arrows;
                     auto* p = a.ax->addPlot(
                         std::make_unique<plot::StreamPlot>(
                             std::move(gu), std::move(gv), cfg));
                     // mpl returns a StreamplotSet container exposing
                     // .lines (LineCollection) and .arrows (PatchCollection).
                     return PyStreamplotSet{a.owner, a.ax,
                                            static_cast<plot::StreamPlot*>(
                                                p)};
                 },
                 py::arg("x"), py::arg("y"), py::arg("u"), py::arg("v"),
                 py::arg("density") = 1.0f, py::arg("color") = py::none(),
                 py::arg("linewidth") = 1.0f, py::arg("arrows") = true);
    cls_axes_1.def("violinplot",
                 [](PyAxes& a, const py::object& data,
                    const py::object& positions, const py::object& widths,
                    bool vert, bool showmeans, bool showextrema) {
                     plot::ViolinConfig cfg;
                     cfg.vert = vert;
                     cfg.showMean = showmeans;
                     cfg.showExtrema = showextrema;
                     if (!positions.is_none())
                         cfg.positions = toFloatList(positions);
                     if (!widths.is_none())
                         cfg.widths = toFloatList(widths);
                     auto* p = a.ax->addPlot(
                         std::make_unique<plot::ViolinPlot>(
                             toRows(data), cfg));
                     auto h = wrapArtist(a.owner, a.ax, p);
                     py::dict d;
                     py::list one; one.append(h);
                     py::list empty;
                     d["bodies"] = one;
                     d["cmeans"] = empty;
                     d["cmins"] = empty;
                     d["cmaxes"] = empty;
                     d["cbars"] = empty;
                     d["cmedians"] = empty;
                     d["cquantiles"] = empty;
                     return d;
                 },
                 py::arg("dataset"), py::arg("positions") = py::none(),
                 py::arg("widths") = py::none(), py::arg("vert") = true,
                 py::arg("showmeans") = false, py::arg("showextrema") = true);
}

} // namespace vpbind

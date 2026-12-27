// axes bindings — generated part 11
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_011(py::class_<PyAxes>& cls_axes_1) {
    cls_axes_1.def("hist2d",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& bins, const py::object& cmap) {
                     plot::Hist2DConfig cfg;
                     if (bins.is_none()) {
                         cfg.bins = plot::Hist2DBinMethod::Auto;
                     } else {
                         cfg.bins = plot::Hist2DBinMethod::Fixed;
                         if (py::isinstance<py::int_>(bins)) {
                             cfg.nBinsX = cfg.nBinsY = bins.cast<int>();
                         } else {
                             auto b = bins.cast<std::vector<int>>();
                             if (b.size() != 2)
                                 throw std::invalid_argument(
                                     "bins must be int or [nx, ny]");
                             cfg.nBinsX = b[0];
                             cfg.nBinsY = b[1];
                         }
                     }
                     if (!cmap.is_none()) cfg.cmap = &cmapArg(cmap);
                     auto* hp = static_cast<plot::Hist2DPlot*>(
                         a.ax->addPlot(std::make_unique<plot::Hist2DPlot>(
                             toFloats(x), toFloats(y), cfg)));
                     hp->ensureComputed();
                     // mpl returns (h, xedges, yedges, image) — h is
                     // the 2-D counts array (nx × ny rows).
                     // counts_[j * nx + i] → h[i][j].
                     py::list rows;
                     const size_t nx = hp->xEdges().size() - 1;
                     const size_t ny = hp->yEdges().size() - 1;
                     const auto& cts = hp->counts();
                     for (size_t i = 0; i < nx; ++i) {
                         std::vector<float> row(ny);
                         for (size_t j = 0; j < ny; ++j)
                             row[j] = cts[j * nx + i];
                         rows.append(py::cast(std::move(row)));
                     }
                     return py::make_tuple(
                         py::cast<py::object>(rows), py::cast(hp->xEdges()),
                         py::cast(hp->yEdges()),
                         wrapArtist(a.owner, a.ax, hp));
                 },
                 py::arg("x"), py::arg("y"), py::arg("bins") = 10,
                 py::arg("cmap") = py::none());
    cls_axes_1.def("eventplot",
                 [](PyAxes& a, const py::object& positions,
                    std::string orientation, const py::object& colors,
                    const py::object& lineoffsets,
                    const py::object& linelengths,
                    const py::object& linewidths) {
                     auto& ep = a.ax->eventplot(toRows(positions));
                     ep.orientation = std::move(orientation);
                     ep.colors = toColors(colors, plot::Color::black());
                     if (!lineoffsets.is_none())
                         ep.lineoffsets = toFloatList(lineoffsets);
                     if (!linelengths.is_none())
                         ep.linelengths = toFloatList(linelengths);
                     if (!linewidths.is_none())
                         ep.linewidths = toFloatList(linewidths);
                     // mpl returns a list of EventCollections — one per
                     // position row.
                     py::list out;
                     for (size_t i = 0; i < ep.rowCount(); ++i)
                         out.append(py::cast(
                             PyEventCollection{a.owner, a.ax, &ep, i}));
                     return out;
                 },
                 py::arg("positions"),
                 py::arg("orientation") = "horizontal",
                 py::arg("colors") = py::none(),
                 py::arg("lineoffsets") = py::none(),
                 py::arg("linelengths") = py::none(),
                 py::arg("linewidths") = py::none());
            // ── Triangular grid plots (mpl tri*) ──
    cls_axes_1.def("triplot",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& triangles, const py::object& color) {
                     std::vector<float> xv, yv;
                     std::vector<plot::Triangle> tris;
                     py::object colorArg = color;
                     if (auto tri = asTriangulation(x)) {
                         // mpl triplot(triangulation, *args) — `y` slot
                         // carries the color/format arg.
                         xv = tri->x;
                         yv = tri->y;
                         tris = tri->maskedTris();
                         if (colorArg.is_none() && !y.is_none())
                             colorArg = y;
                     } else {
                         xv = toFloats(x);
                         yv = toFloats(y);
                         tris = toTriangles(triangles);
                     }
                     plot::TriplotConfig cfg;
                     cfg.color = lineColor(colorArg, plot::Color::black());
                     std::unique_ptr<plot::TriplotPlot> tp;
                     if (tris.empty())
                         tp = std::make_unique<plot::TriplotPlot>(
                             std::move(xv), std::move(yv), cfg);
                     else
                         tp = std::make_unique<plot::TriplotPlot>(
                             std::move(xv), std::move(yv), std::move(tris),
                             cfg);
                     auto* raw = a.ax->addPlot(std::move(tp));
                     auto h = wrapArtist(a.owner, a.ax, raw);
                     return py::make_tuple(h, h);
                 },
                 py::arg("x"), py::arg("y") = py::none(),
                 py::arg("triangles") = py::none(),
                 py::arg("color") = py::none());
    cls_axes_1.def("tripcolor",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& z, const py::object& triangles,
                    const py::object& cmap) {
                     std::vector<float> xv, yv, zv;
                     std::vector<plot::Triangle> tris;
                     if (auto tri = asTriangulation(x)) {
                         // mpl tripcolor(triangulation, z).
                         xv = tri->x;
                         yv = tri->y;
                         tris = tri->maskedTris();
                         zv = toFloats(y);
                     } else {
                         xv = toFloats(x);
                         yv = toFloats(y);
                         zv = toFloats(z);
                         tris = toTriangles(triangles);
                     }
                     plot::TripcolorConfig cfg;
                     if (!cmap.is_none())
                         cfg.cmap = &cmapByName(cmap.cast<std::string>());
                     std::unique_ptr<plot::TripcolorPlot> tp;
                     if (tris.empty()) {
                         // Per-vertex z (mpl tripcolor(x, y, z)).
                         tp = std::make_unique<plot::TripcolorPlot>(
                             std::move(xv), std::move(yv), std::move(zv),
                             cfg);
                     } else {
                         // mpl tripcolor C: per-point (len npoints → flat
                         // shading averages per-face) or per-face (len ntri).
                         if (zv.size() == xv.size()) {
                             std::vector<float> fv(tris.size());
                             for (size_t i = 0; i < tris.size(); ++i) {
                                 auto& t = tris[i];
                                 fv[i] = (zv[t.a] + zv[t.b] + zv[t.c]) /
                                         3.0f;
                             }
                             zv = std::move(fv);
                         } else if (zv.size() != tris.size()) {
                             throw std::invalid_argument(
                                 "tripcolor: length of C must match "
                                 "either the number of points or the "
                                 "number of triangles");
                         }
                         tp = std::make_unique<plot::TripcolorPlot>(
                             std::move(xv), std::move(yv),
                             std::move(tris), std::move(zv), cfg);
                     }
                     return wrapArtist(a.owner, a.ax,
                                       a.ax->addPlot(std::move(tp)));
                 },
                 py::arg("x"), py::arg("y"), py::arg("z") = py::none(),
                 py::arg("triangles") = py::none(),
                 py::arg("cmap") = py::none());
    cls_axes_1.def("tricontour",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& z, const py::object& triangles,
                    const py::object& levels, const py::object& cmap) {
                     std::vector<float> xv, yv, zv;
                     std::vector<plot::Triangle> tris;
                     py::object levelsArg = levels;
                     if (auto tri = asTriangulation(x)) {
                         // mpl tricontour(triangulation, z, *args).
                         xv = tri->x;
                         yv = tri->y;
                         tris = tri->maskedTris();
                         zv = toFloats(y);
                         if (levelsArg.is_none() && !z.is_none())
                             levelsArg = z;
                     } else {
                         xv = toFloats(x);
                         yv = toFloats(y);
                         zv = toFloats(z);
                         tris = toTriangles(triangles);
                     }
                     plot::TriContourConfig cfg;
                     if (py::isinstance<py::int_>(levelsArg))
                         cfg.numLevels = levelsArg.cast<int>();
                     else if (!levelsArg.is_none())
                         cfg.levels = toFloats(levelsArg);
                     if (!cmap.is_none())
                         cfg.cmap = &cmapByName(cmap.cast<std::string>());
                     std::unique_ptr<plot::TriContourPlot> tp;
                     if (tris.empty())
                         tp = std::make_unique<plot::TriContourPlot>(
                             std::move(xv), std::move(yv), std::move(zv),
                             cfg);
                     else
                         tp = std::make_unique<plot::TriContourPlot>(
                             std::move(xv), std::move(yv), std::move(tris),
                             std::move(zv), cfg);
                     auto* p = a.ax->addPlot(std::move(tp));
                     return wrapArtist(a.owner, a.ax, p);
                 },
                 py::arg("x"), py::arg("y"), py::arg("z") = py::none(),
                 py::arg("triangles") = py::none(),
                 py::arg("levels") = py::none(), py::arg("cmap") = py::none());
    cls_axes_1.def("tricontourf",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& z, const py::object& triangles,
                    const py::object& levels, const py::object& cmap) {
                     std::vector<float> xv, yv, zv;
                     std::vector<plot::Triangle> tris;
                     py::object levelsArg = levels;
                     if (auto tri = asTriangulation(x)) {
                         xv = tri->x;
                         yv = tri->y;
                         tris = tri->maskedTris();
                         zv = toFloats(y);
                         if (levelsArg.is_none() && !z.is_none())
                             levelsArg = z;
                     } else {
                         xv = toFloats(x);
                         yv = toFloats(y);
                         zv = toFloats(z);
                         tris = toTriangles(triangles);
                     }
                     plot::TriContourConfig cfg;
                     if (py::isinstance<py::int_>(levelsArg))
                         cfg.numLevels = levelsArg.cast<int>();
                     else if (!levelsArg.is_none())
                         cfg.levels = toFloats(levelsArg);
                     if (!cmap.is_none())
                         cfg.cmap = &cmapByName(cmap.cast<std::string>());
                     std::unique_ptr<plot::TriContourfPlot> tp;
                     if (tris.empty())
                         tp = std::make_unique<plot::TriContourfPlot>(
                             std::move(xv), std::move(yv), std::move(zv),
                             cfg);
                     else
                         tp = std::make_unique<plot::TriContourfPlot>(
                             std::move(xv), std::move(yv), std::move(tris),
                             std::move(zv), cfg);
                     auto* p = a.ax->addPlot(std::move(tp));
                     return wrapArtist(a.owner, a.ax, p);
                 },
                 py::arg("x"), py::arg("y"), py::arg("z") = py::none(),
                 py::arg("triangles") = py::none(),
                 py::arg("levels") = py::none(), py::arg("cmap") = py::none());
            // ── Spectral plots (mpl psd/csd/specgram/cohere/xcorr/acorr) ──
    cls_axes_1.def("psd",
                 [](PyAxes& a, const py::object& x, float Fs, int nfft,
                    int noverlap, const std::string& window,
                    const py::object& color, const std::string& label) {
                     plot::PsdConfig cfg;
                     cfg.sampleRate = Fs;
                     cfg.nfft = nfft > 0 ? uint32_t(nfft) : 0;
                     cfg.noverlap = noverlap > 0 ? uint32_t(noverlap) : 0;
                     cfg.window =
                         windowByName<plot::PsdConfig::Window>(window);
                     cfg.color = lineColor(
                         color, plot::Color::fromRgba8(31, 119, 180, 255));
                     cfg.label = label;
                     auto* p = static_cast<plot::PsdPlot*>(
                         a.ax->addPlot(std::make_unique<plot::PsdPlot>(
                             toFloats(x), cfg)));
                     p->ensureComputed();
                     // mpl returns (Pxx, freqs) — the line is added
                     // internally, not returned.
                     return py::make_tuple(py::cast(p->values()),
                                           py::cast(p->frequencies()));
                 },
                 py::arg("x"), py::arg("Fs") = 2.0f, py::arg("NFFT") = 0,
                 py::arg("noverlap") = 0, py::arg("window") = "hann",
                 py::arg("color") = py::none(), py::arg("label") = "");
}

} // namespace vpbind

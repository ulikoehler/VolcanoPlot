// axes bindings — generated part 15
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_015(py::class_<PyAxes>& cls_axes_1) {
    cls_axes_1.def("network",
                 [](PyAxes& a, uint32_t nodeCount, const py::object& edges,
                    const std::string& layout, const py::object& positions,
                    const py::object& labels, const py::object& node_color,
                    const py::object& edge_color, float node_size,
                    uint32_t seed, int iterations) {
                     std::vector<std::pair<uint32_t, uint32_t>> es;
                     for (auto e : edges.cast<py::sequence>())
                         es.push_back(
                             e.cast<std::pair<uint32_t, uint32_t>>());
                     auto& np = a.ax->network(nodeCount, std::move(es));
                     if (layout == "circular")
                         np.options().layout = plot::NetworkPlot::Layout::Circular;
                     else if (layout == "random")
                         np.options().layout = plot::NetworkPlot::Layout::Random;
                     else if (layout == "given")
                         np.options().layout = plot::NetworkPlot::Layout::Given;
                     if (!positions.is_none())
                         for (auto p : positions.cast<py::sequence>()) {
                             auto q = p.cast<std::pair<float, float>>();
                             np.options().positions.push_back(
                                 {q.first, q.second});
                         }
                     if (!labels.is_none())
                         np.options().labels =
                             labels.cast<std::vector<std::string>>();
                     if (auto c = parseColor(node_color); c.a > 0)
                         np.options().nodeColor = c;
                     if (auto c = parseColor(edge_color); c.a > 0)
                         np.options().edgeColor = c;
                     if (node_size > 0) np.options().nodeSize = node_size;
                     np.options().seed = seed;
                     if (iterations > 0) np.options().iterations = iterations;
                     a.ax->touch();
                 },
                 py::arg("node_count"), py::arg("edges"),
                 py::arg("layout") = "spring",
                 py::arg("positions") = py::none(),
                 py::arg("labels") = py::none(),
                 py::arg("node_color") = py::none(),
                 py::arg("edge_color") = py::none(),
                 py::arg("node_size") = 14.0f, py::arg("seed") = 42,
                 py::arg("iterations") = 60);
            // mpl ax.pcolorfast: pcolorfast(C), pcolorfast((x0,x1),(y0,y1),C)
            // or pcolorfast(x_edges, y_edges, C).
    cls_axes_1.def("pcolorfast",
                 [](PyAxes& a, const py::args& args,
                    const std::string& cmap, float alpha) {
                     if (args.size() != 1 && args.size() != 3)
                         throw std::invalid_argument(
                             "pcolorfast(C) or pcolorfast(x, y, C)");
                     py::array_t<float> cArr =
                         args[args.size() - 1].cast<py::array_t<float>>();
                     if (cArr.ndim() != 2)
                         throw std::invalid_argument("C must be 2D");
                     uint32_t rows = uint32_t(cArr.shape(0)),
                              cols = uint32_t(cArr.shape(1));
                     std::vector<float> C(cArr.data(),
                                          cArr.data() + rows * cols);
                     plot::PcolorfastConfig cfg;
                     if (!cmap.empty())
                         cfg.cmap = &plot::Colormap::byName(cmap);
                     if (args.size() == 1) {
                         a.ax->addPlot(std::make_unique<plot::PcolorfastPlot>(
                             std::move(C), cols, rows,
                             plot::Range{0.0f, float(cols)},
                             plot::Range{0.0f, float(rows)}, cfg));
                     } else {
                         auto xv = toFloats(args[0].cast<py::object>());
                         auto yv = toFloats(args[1].cast<py::object>());
                         if (xv.size() == 2 && yv.size() == 2) {
                             // mpl extent form: ((x0,x1), (y0,y1), C)
                             a.ax->addPlot(
                                 std::make_unique<plot::PcolorfastPlot>(
                                     std::move(C), cols, rows,
                                     plot::Range{xv[0], xv[1]},
                                     plot::Range{yv[0], yv[1]}, cfg));
                         } else {
                             a.ax->addPlot(
                                 std::make_unique<plot::PcolorfastPlot>(
                                     std::move(xv), std::move(yv),
                                     std::move(C), cols, rows, cfg));
                         }
                     }
                     a.ax->touch();
                 },
                 py::arg("cmap") = "viridis", py::arg("alpha") = -1.0f);
            // ── mpl scale conveniences ──
    cls_axes_1.def("loglog",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& fmt, const py::kwargs& kw) {
                     a.ax->loglog();
                     py::list out;
                     out.append(py::cast(axesPlot(a, x, y, fmt,
                                     kw.contains("color")
                                         ? kw["color"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("linewidth")
                                         ? kw["linewidth"].cast<float>()
                                         : 1.5f,
                                     kw.contains("marker")
                                         ? kw["marker"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("linestyle")
                                         ? kw["linestyle"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("markersize")
                                         ? kw["markersize"].cast<float>() : 0,
                                     kw.contains("alpha")
                                         ? kw["alpha"].cast<float>() : -1,
                                     kw.contains("label")
                                         ? kw["label"].cast<std::string>()
                                         : "",
                                     kw.contains("markevery")
                                         ? kw["markevery"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("transform")
                                         ? kw["transform"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("path_effects")
                                         ? kw["path_effects"].cast<py::object>()
                                         : py::none())));
                     return out;
                 },
                 py::arg("x"), py::arg("y"), py::arg("fmt") = py::none());
    cls_axes_1.def("semilogx",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& fmt, const py::kwargs& kw) {
                     a.ax->semilogx();
                     py::list out;
                     out.append(py::cast(axesPlot(a, x, y, fmt,
                                     kw.contains("color")
                                         ? kw["color"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("linewidth")
                                         ? kw["linewidth"].cast<float>()
                                         : 1.5f,
                                     kw.contains("marker")
                                         ? kw["marker"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("linestyle")
                                         ? kw["linestyle"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("markersize")
                                         ? kw["markersize"].cast<float>() : 0,
                                     kw.contains("alpha")
                                         ? kw["alpha"].cast<float>() : -1,
                                     kw.contains("label")
                                         ? kw["label"].cast<std::string>()
                                         : "",
                                     kw.contains("markevery")
                                         ? kw["markevery"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("transform")
                                         ? kw["transform"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("path_effects")
                                         ? kw["path_effects"].cast<py::object>()
                                         : py::none())));
                     return out;
                 },
                 py::arg("x"), py::arg("y"), py::arg("fmt") = py::none());
    cls_axes_1.def("semilogy",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& fmt, const py::kwargs& kw) {
                     a.ax->semilogy();
                     py::list out;
                     out.append(py::cast(axesPlot(a, x, y, fmt,
                                     kw.contains("color")
                                         ? kw["color"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("linewidth")
                                         ? kw["linewidth"].cast<float>()
                                         : 1.5f,
                                     kw.contains("marker")
                                         ? kw["marker"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("linestyle")
                                         ? kw["linestyle"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("markersize")
                                         ? kw["markersize"].cast<float>() : 0,
                                     kw.contains("alpha")
                                         ? kw["alpha"].cast<float>() : -1,
                                     kw.contains("label")
                                         ? kw["label"].cast<std::string>()
                                         : "",
                                     kw.contains("markevery")
                                         ? kw["markevery"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("transform")
                                         ? kw["transform"].cast<py::object>()
                                         : py::none(),
                                     kw.contains("path_effects")
                                         ? kw["path_effects"].cast<py::object>()
                                         : py::none())));
                     return out;
                 },
                 py::arg("x"), py::arg("y"), py::arg("fmt") = py::none());
            // ── mpl Axes3D extras ──
    cls_axes_1.def("errorbar3d", &axesErrorbar3D,
                 py::arg("x"), py::arg("y"), py::arg("z"),
                 py::arg("xerr") = py::none(), py::arg("yerr") = py::none(),
                 py::arg("zerr") = py::none(), py::arg("color") = py::none(),
                 py::arg("markersize") = 6.0f, py::arg("label") = "");
    cls_axes_1.def("errorbar3D", &axesErrorbar3D,
                 py::arg("x"), py::arg("y"), py::arg("z"),
                 py::arg("xerr") = py::none(), py::arg("yerr") = py::none(),
                 py::arg("zerr") = py::none(), py::arg("color") = py::none(),
                 py::arg("markersize") = 6.0f, py::arg("label") = "");
    cls_axes_1.def("text3d", &axesText3D,
                 py::arg("x"), py::arg("y"), py::arg("z"), py::arg("s"),
                 py::arg("color") = py::none(), py::arg("fontsize") = 0.0f);
    cls_axes_1.def("text3D", &axesText3D,
                 py::arg("x"), py::arg("y"), py::arg("z"), py::arg("s"),
                 py::arg("color") = py::none(), py::arg("fontsize") = 0.0f);
            // mpl-3.10-style orientation indicator: nav cube in a corner.
    cls_axes_1.def("navcube",
                 [](PyAxes& a, const std::string& corner,
                    const std::string& mode, float size) {
                     plot::NavCubeConfig cfg;
                     cfg.size = size;
                     if (corner == "upper right")
                         cfg.corner = plot::NavCubeCorner::UpperRight;
                     else if (corner == "lower left")
                         cfg.corner = plot::NavCubeCorner::LowerLeft;
                     else if (corner == "lower right")
                         cfg.corner = plot::NavCubeCorner::LowerRight;
                     if (mode == "cube")
                         cfg.mode = plot::NavCubeMode::Cube;
                     // Share the axes' 3D camera if one exists.
                     for (auto& p : a.ax->plots())
                         if (auto* cam = p->camera3D()) {
                             cfg.camera = *cam;
                             break;
                         }
                     a.ax->addPlot(
                         std::make_unique<plot::NavCubePlot>(cfg));
                     a.ax->touch();
                 },
                 py::arg("corner") = "upper left",
                 py::arg("mode") = "triad", py::arg("size") = 36.0f);
            // mpl ax.quiverkey(Q, X, Y, U, label, **kw)
    cls_axes_1.def("quiverkey",
                 [](PyAxes& a, PyQuiver& q, float x, float y, float u,
                    const std::string& label, const std::string& labelpos,
                    float angle, const py::object& color,
                    const py::object& labelcolor) {
                     auto& k = a.ax->quiverKey(*q.quiver, x, y, u, label,
                                               labelpos, angle);
                     if (auto c = parseColor(color); c.a > 0)
                         k.config().color = c;
                     if (auto c = parseColor(labelcolor); c.a > 0)
                         k.config().labelColor = c;
                     a.ax->touch();
                     return PyQuiverKey{a.owner, a.ax, &k};
                 },
                 py::arg("Q"), py::arg("X"), py::arg("Y"), py::arg("U"),
                 py::arg("label"), py::arg("labelpos") = "N",
                 py::arg("angle") = 0.0f, py::arg("color") = py::none(),
                 py::arg("labelcolor") = py::none());
            // mpl ax.stairs(values, edges=None, *, fill=False, ...)
    cls_axes_1.def("stairs",
                 [](PyAxes& a, const py::object& values,
                    const py::object& edges, bool fill,
                    const py::object& color, float linewidth,
                    const std::string& label) {
                     auto vals = toFloats(values);
                     std::vector<float> e;
                     if (edges.is_none()) {
                         // mpl: edges default to arange(len(values)+1).
                         e.resize(vals.size() + 1);
                         for (size_t i = 0; i < e.size(); ++i)
                             e[i] = float(i);
                     } else {
                         e = toFloats(edges);
                     }
                     if (e.size() != vals.size() + 1)
                         throw std::invalid_argument(
                             "stairs: edges must have len(values)+1 elements");
                     auto c = parseColor(color);
                     auto p = std::make_unique<plot::StairsPlot>(
                         std::move(vals), std::move(e),
                         c.a > 0 ? c : plot::Color::blue(),
                         (linewidth > 0.0f ? linewidth : 1.5f) *
                             pt2px(*a.ax), fill);
                     p->setLabel(label);
                     auto* raw = p.get();
                     a.ax->addPlot(std::move(p));
                     a.ax->touch();
                     return PyArtist{a.owner, a.ax, raw};
                 },
                 py::arg("values"), py::arg("edges") = py::none(),
                 py::arg("fill") = false, py::arg("color") = py::none(),
                 py::arg("linewidth") = 0.0f, py::arg("label") = "");
            // mpl ax.pcolor(*args, cmap=..., shading=...) — flat shading
            // mesh; accepts (C) or (X, Y, C).
}

} // namespace vpbind

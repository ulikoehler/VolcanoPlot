// axes bindings — generated part 13
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_013(py::class_<PyAxes>& cls_axes_1) {
    cls_axes_1.def("fill_betweenx",
                 [](PyAxes& a, const py::object& y, const py::object& x1,
                    const py::object& x2, const py::object& color,
                    const std::string& label) {
                     auto yv = toFloatsUnits(y, a, false);
                     auto x1v = toFloatList(x1);
                     auto x2v = x2.is_none()
                         ? std::vector<float>(yv.size(), 0.0f)
                         : toFloatList(x2);
                     auto broadcast = [&](std::vector<float>& v,
                                          const char* name) {
                         if (v.size() == 1 && yv.size() > 1)
                             v.assign(yv.size(), v[0]);
                         if (v.size() != yv.size())
                             throw std::invalid_argument(
                                 std::string(name) +
                                 " length must match y");
                     };
                     broadcast(x1v, "x1");
                     broadcast(x2v, "x2");
                     plot::Series2D s;
                     s.points.reserve(2 * yv.size());
                     for (size_t i = 0; i < yv.size(); ++i)
                         s.points.push_back({x1v[i], yv[i]});
                     for (size_t i = yv.size(); i-- > 0;)
                         s.points.push_back({x2v[i], yv[i]});
                     s.color = lineColor(
                         color,
                         plot::Color::fromRgba8(31, 119, 180, 128));
                     s.label = label;
                     auto* p = a.ax->addPlot(
                         std::make_unique<plot::FillPlot>(std::move(s)));
                     return wrapArtist(a.owner, a.ax, p);
                 },
                 py::arg("y"), py::arg("x1"), py::arg("x2") = py::none(),
                 py::arg("color") = py::none(), py::arg("label") = "");
            // ── 3D plot types (mpl Axes3D methods) ──
    cls_axes_1.def("plot3d",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& z, const py::object& color,
                    float linewidth, const std::string& label) {
                     auto xv = toFloats(x), yv = toFloats(y), zv = toFloats(z);
                     auto vr = range3(xv, yv, zv);
                     plot::Plot3DConfig cfg;
                     if (auto c = parseColor(color); c.a > 0) cfg.color = c;
                     cfg.lineWidth = linewidth * pt2px(*a.ax);
                     cfg.label = label;
                     auto p = std::make_unique<plot::Plot3D>(std::move(xv),
                         std::move(yv), std::move(zv), std::move(cfg));
                     p->setCamera(cameraFor3D(a, vr));
                     a.ax->addPlot(std::move(p));
                 },
                 py::arg("x"), py::arg("y"), py::arg("z"),
                 py::arg("color") = py::none(), py::arg("linewidth") = 1.5f,
                 py::arg("label") = "");
    cls_axes_1.def("stem3d",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& z, const py::object& color,
                    float linewidth, float marker_size,
                    const std::string& label) {
                     auto xv = toFloats(x), yv = toFloats(y), zv = toFloats(z);
                     auto vr = range3(xv, yv, zv);
                     plot::Stem3DConfig cfg;
                     if (auto c = parseColor(color); c.a > 0) cfg.color = c;
                     cfg.lineWidth = linewidth;
                     cfg.markerSize = marker_size;
                     cfg.label = label;
                     auto p = std::make_unique<plot::Stem3D>(
                         std::move(xv), std::move(yv), std::move(zv),
                         std::move(cfg));
                     p->setCamera(cameraFor3D(a, vr));
                     a.ax->addPlot(std::move(p));
                 },
                 py::arg("x"), py::arg("y"), py::arg("z"),
                 py::arg("color") = py::none(), py::arg("linewidth") = 1.5f,
                 py::arg("marker_size") = 6.0f, py::arg("label") = "");
    cls_axes_1.def("scatter3d",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& z, const py::object& color, float s,
                    bool depthshade, const std::string& label) {
                     auto xv = toFloats(x), yv = toFloats(y), zv = toFloats(z);
                     auto vr = range3(xv, yv, zv);
                     plot::Scatter3DConfig cfg;
                     if (auto c = parseColor(color); c.a > 0) cfg.color = c;
                     // mpl s: marker area in pt² → diameter px =
                     // sqrt(s)·dpi/72 (same conversion as 2D scatter).
                     cfg.size = std::sqrt(std::max(s, 0.0f)) * pt2px(*a.ax);
                     cfg.depthshade = depthshade;
                     cfg.label = label;
                     auto p = std::make_unique<plot::Scatter3D>(std::move(xv),
                         std::move(yv), std::move(zv), std::move(cfg));
                     p->setCamera(cameraFor3D(a, vr));
                     a.ax->addPlot(std::move(p));
                 },
                 py::arg("x"), py::arg("y"), py::arg("z"),
                 py::arg("color") = py::none(), py::arg("s") = 6.0f,
                 py::arg("depthshade") = true, py::arg("label") = "");
    cls_axes_1.def("plot_surface",
                 [](PyAxes& a, const py::object& values,
                    const py::object& x, const py::object& y,
                    bool shade) {
                     auto g = toGrid2D(values);
                     if (!x.is_none()) {
                         auto xv = toFloats(x);
                         if (!xv.empty()) g.xRange = {xv.front(), xv.back()};
                     }
                     if (!y.is_none()) {
                         auto yv = toFloats(y);
                         if (!yv.empty()) g.yRange = {yv.front(), yv.back()};
                     }
                     auto p = std::make_unique<plot::SurfacePlot>(
                         g, cameraFor3D(a, gridRange3(g)));
                     p->shade = shade;
                     a.ax->addPlot(std::move(p));
                 },
                 py::arg("z"), py::arg("x") = py::none(),
                 py::arg("y") = py::none(), py::arg("shade") = true);
    cls_axes_1.def("plot_wireframe",
                 [](PyAxes& a, const py::object& values,
                    const py::object& x, const py::object& y,
                    const py::object& color, float linewidth,
                    uint32_t rstride, uint32_t cstride) {
                     auto g = toGrid2D(values);
                     if (!x.is_none()) {
                         auto xv = toFloats(x);
                         if (!xv.empty()) g.xRange = {xv.front(), xv.back()};
                     }
                     if (!y.is_none()) {
                         auto yv = toFloats(y);
                         if (!yv.empty()) g.yRange = {yv.front(), yv.back()};
                     }
                     plot::WireframeConfig cfg;
                     if (auto c = parseColor(color); c.a > 0) cfg.color = c;
                     cfg.lineWidth = linewidth * pt2px(*a.ax);
                     cfg.rowStride = rstride; cfg.colStride = cstride;
                     auto p = std::make_unique<plot::WireframePlot>(
                         g, std::move(cfg));
                     p->setCamera(cameraFor3D(a, gridRange3(g)));
                     a.ax->addPlot(std::move(p));
                 },
                 py::arg("z"), py::arg("x") = py::none(),
                 py::arg("y") = py::none(), py::arg("color") = py::none(),
                 py::arg("linewidth") = 1.0f, py::arg("rstride") = 1,
                 py::arg("cstride") = 1);
    cls_axes_1.def("bar3d",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& z, const py::object& dx,
                    const py::object& dy, const py::object& dz,
                    const py::object& color, const std::string& label) {
                     auto xv = toFloats(x), yv = toFloats(y), zv = toFloats(z);
                     auto dxv = toFloats(dx), dyv = toFloats(dy),
                          dzv = toFloats(dz);
                     // Bars span [x, x+dx] × [y, y+dy] × [z, z+dz].
                     auto vr = range3(xv, yv, zv);
                     for (size_t i = 0; i < xv.size(); ++i) {
                         if (i < dxv.size()) {
                             vr.x.min = std::min(vr.x.min, xv[i] + dxv[i]);
                             vr.x.max = std::max(vr.x.max, xv[i] + dxv[i]);
                         }
                         if (i < dyv.size()) {
                             vr.y.min = std::min(vr.y.min, yv[i] + dyv[i]);
                             vr.y.max = std::max(vr.y.max, yv[i] + dyv[i]);
                         }
                         if (i < dzv.size()) {
                             vr.z.min = std::min(vr.z.min, zv[i] + dzv[i]);
                             vr.z.max = std::max(vr.z.max, zv[i] + dzv[i]);
                         }
                     }
                     plot::Bar3DConfig cfg;
                     if (auto c = parseColor(color); c.a > 0) cfg.color = c;
                     cfg.label = label;
                     auto p = std::make_unique<plot::Bar3D>(std::move(xv),
                         std::move(yv), std::move(zv), std::move(dxv),
                         std::move(dyv), std::move(dzv), std::move(cfg));
                     p->setCamera(cameraFor3D(a, vr));
                     a.ax->addPlot(std::move(p));
                 },
                 py::arg("x"), py::arg("y"), py::arg("z"), py::arg("dx"),
                 py::arg("dy"), py::arg("dz"), py::arg("color") = py::none(),
                 py::arg("label") = "");
    cls_axes_1.def("voxels",
                 [](PyAxes& a, const py::object& filled,
                    const py::object& color, bool edge) {
                     py::array_t<uint8_t,
                         py::array::forcecast | py::array::c_style> f =
                         py::array_t<uint8_t, py::array::forcecast |
                                             py::array::c_style>::ensure(
                             filled);
                     if (!f || f.ndim() != 3)
                         throw std::invalid_argument(
                             "voxels expects a 3D bool array");
                     auto r = f.unchecked<3>();
                     uint32_t nx = uint32_t(r.shape(0)),
                              ny = uint32_t(r.shape(1)),
                              nz = uint32_t(r.shape(2));
                     std::vector<uint8_t> flat(size_t(nx) * ny * nz);
                     for (py::ssize_t i = 0; i < r.shape(0); ++i)
                         for (py::ssize_t j = 0; j < r.shape(1); ++j)
                             for (py::ssize_t k = 0; k < r.shape(2); ++k)
                                 flat[(size_t(i) * ny + size_t(j)) * nz +
                                      size_t(k)] = r(i, j, k) ? 1 : 0;
                     plot::VoxelsConfig cfg;
                     if (auto c = parseColor(color); c.a > 0) cfg.color = c;
                     cfg.drawEdges = edge;
                     auto p = std::make_unique<plot::VoxelsPlot>(
                         std::move(flat), nx, ny, nz, std::move(cfg));
                     p->setCamera(cameraFor3D(
                         a, plot::Viewport{{0, float(nx)}, {0, float(ny)},
                                           {0, float(nz)}}));
                     a.ax->addPlot(std::move(p));
                 },
                 py::arg("filled"), py::arg("color") = py::none(),
                 py::arg("edge") = false);
    cls_axes_1.def("plot_trisurf",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& z, const py::object& triangles,
                    const std::string& cmapName) {
                     auto xv = toFloats(x), yv = toFloats(y), zv = toFloats(z);
                     auto vr = range3(xv, yv, zv);
                     plot::TrisurfConfig cfg;
                     cfg.cmap = &cmapByName(cmapName);
                     std::unique_ptr<plot::TrisurfPlot> p;
                     if (triangles.is_none())
                         p = std::make_unique<plot::TrisurfPlot>(
                             std::move(xv), std::move(yv), std::move(zv),
                             std::move(cfg));
                     else {
                         std::vector<plot::Triangle> tris;
                         for (auto t : py::cast<py::sequence>(triangles)) {
                             auto v = t.cast<std::vector<uint32_t>>();
                             if (v.size() == 3)
                                 tris.push_back({v[0], v[1], v[2]});
                         }
                         p = std::make_unique<plot::TrisurfPlot>(
                             std::move(xv), std::move(yv), std::move(zv),
                             std::move(tris), std::move(cfg));
                     }
                     p->setCamera(cameraFor3D(a, vr));
                     a.ax->addPlot(std::move(p));
                 },
                 py::arg("x"), py::arg("y"), py::arg("z"),
                 py::arg("triangles") = py::none(), py::arg("cmap") = "viridis");
    cls_axes_1.def("quiver3d",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& z, const py::object& u,
                    const py::object& v, const py::object& w,
                    const py::object& color, float scale,
                    const std::string& label) {
                     auto xv = toFloats(x), yv = toFloats(y), zv = toFloats(z);
                     auto uv = toFloats(u), vv = toFloats(v), wv = toFloats(w);
                     auto vr = range3(xv, yv, zv);
                     for (size_t i = 0; i < xv.size(); ++i) {
                         if (i < uv.size()) {
                             vr.x.min = std::min(vr.x.min, xv[i] + uv[i]);
                             vr.x.max = std::max(vr.x.max, xv[i] + uv[i]);
                         }
                         if (i < vv.size()) {
                             vr.y.min = std::min(vr.y.min, yv[i] + vv[i]);
                             vr.y.max = std::max(vr.y.max, yv[i] + vv[i]);
                         }
                         if (i < wv.size()) {
                             vr.z.min = std::min(vr.z.min, zv[i] + wv[i]);
                             vr.z.max = std::max(vr.z.max, zv[i] + wv[i]);
                         }
                     }
                     plot::Quiver3DConfig cfg;
                     if (auto c = parseColor(color); c.a > 0) cfg.color = c;
                     cfg.scale = scale; cfg.label = label;
                     auto p = std::make_unique<plot::Quiver3D>(std::move(xv),
                         std::move(yv), std::move(zv), std::move(uv),
                         std::move(vv), std::move(wv), std::move(cfg));
                     p->setCamera(cameraFor3D(a, vr));
                     a.ax->addPlot(std::move(p));
                 },
                 py::arg("x"), py::arg("y"), py::arg("z"), py::arg("u"),
                 py::arg("v"), py::arg("w"), py::arg("color") = py::none(),
                 py::arg("scale") = 1.0f, py::arg("label") = "");
            // ── Twin / shared / secondary axes (mpl ax.twinx etc.) ──
    cls_axes_1.def("twinx",
                 [](PyAxes& a) {
                     auto* t = a.ax->twinx();
                     if (!t) throw std::runtime_error("twinx failed");
                     return wrapAxes(a.owner, t);
                 });
    cls_axes_1.def("twiny",
                 [](PyAxes& a) {
                     auto* t = a.ax->twiny();
                     if (!t) throw std::runtime_error("twiny failed");
                     return wrapAxes(a.owner, t);
                 });
    cls_axes_1.def("sharex",
                 [](PyAxes& a, PyAxes& other) { a.ax->shareX(*other.ax); },
                 py::arg("other"));
    cls_axes_1.def("sharey",
                 [](PyAxes& a, PyAxes& other) { a.ax->shareY(*other.ax); },
                 py::arg("other"));
    cls_axes_1.def("secondary_xaxis",
                 [](PyAxes& a, const std::string& location,
                    py::object functions, const std::string& label) {
                     // mpl: functions=(forward, inverse) callables.
                     auto seq = functions.cast<py::sequence>();
                     if (seq.size() != 2)
                         throw std::invalid_argument(
                             "secondary_xaxis: functions=(fwd, inv)");
                     py::function forward = seq[0].cast<py::function>(),
                                  inverse = seq[1].cast<py::function>();
                     auto fwd = [forward](float v) {
                         py::gil_scoped_acquire gil;
                         return forward(v).cast<float>();
                     };
                     auto inv = [inverse](float v) {
                         py::gil_scoped_acquire gil;
                         return inverse(v).cast<float>();
                     };
                     a.ax->secondaryXaxis(fwd, inv, label);
                 },
                 py::arg("location"), py::arg("functions"),
                 py::arg("label") = "");
}

} // namespace vpbind

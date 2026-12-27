// tri bindings — generated part 03
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void tri_007(auto&& cfgFrom, auto&& mm) {
    mm.def("bivariate_normal",
             [](const py::object& X, const py::object& Y,
                float sigmax, float sigmay, float mux, float muy,
                float sigmaxy) {
                 // mpl takes meshgrid matrices; extract the axis
                 // vectors (first row of X, first column of Y).
                 std::vector<float> xs, ys;
                 auto rows = [](const py::object& M) {
                     std::vector<std::vector<float>> out;
                     for (auto r : M) {
                         std::vector<float> row;
                         for (auto v : r)
                             row.push_back(py::cast<float>(
                                 py::reinterpret_borrow<
                                     py::object>(v)));
                         out.push_back(std::move(row));
                     }
                     return out;
                 };
                 auto xr = rows(X), yr = rows(Y);
                 if (!xr.empty()) xs = xr[0];
                 for (auto& r : yr)
                     if (!r.empty()) ys.push_back(r[0]);
                 if (xs.empty() || ys.empty()) {
                     xs = toFloats(X); ys = toFloats(Y);
                 }
                 auto z = pm::bivariateNormal(
                     xs, ys, sigmax, sigmay, mux, muy, sigmaxy);
                 py::list out;
                 for (size_t j = 0; j < ys.size(); ++j)
                     out.append(py::cast(std::vector<float>(
                         z.begin() + j * xs.size(),
                         z.begin() + (j + 1) * xs.size())));
                 return out;
             },
             py::arg("X"), py::arg("Y"), py::arg("sigmax") = 1.0f,
             py::arg("sigmay") = 1.0f, py::arg("mux") = 0.0f,
             py::arg("muy") = 0.0f, py::arg("sigmaxy") = 0.0f);
    mm.def("prctile",
             [](const py::object& x, const py::object& p) {
                 auto pv = p.is_none()
                     ? std::vector<float>{0.f, 25.f, 50.f, 75.f,
                                          100.f}
                     : toFloats(p);
                 return py::cast(
                     pm::prctile(toFloats(x), pv));
             },
             py::arg("x"), py::arg("p") = py::none());
    mm.def("rk4",
             [](const py::object& derivs, const py::object& y0,
                const py::object& t) {
                 auto y0v = toFloats(y0), tv = toFloats(t);
                 auto f = [&](const std::vector<float>& y,
                              float tt) {
                     auto r = derivs(py::cast(y), tt);
                     return toFloats(
                         py::reinterpret_borrow<py::object>(r));
                 };
                 auto out = pm::rk4(
                     std::function<std::vector<float>(
                         const std::vector<float>&, float)>(f),
                     y0v, tv);
                 py::list rows;
                 for (auto& r : out) rows.append(py::cast(r));
                 return rows;
             },
             py::arg("derivs"), py::arg("y0"), py::arg("t"));
    mm.def("griddata",
             [](const py::object& x, const py::object& y,
                const py::object& z, const py::object& xi,
                const py::object& yi,
                const std::string& interp) {
                 // mpl mlab.griddata — Delaunay + linear interp
                 // over the meshgrid(xi, yi). Outside → NaN.
                 auto xs = toFloats(x), ys = toFloats(y),
                      zs = toFloats(z);
                 auto xv = toFloats(xi), yv = toFloats(yi);
                 PyTriangulation t;
                 t.x = xs; t.y = ys;
                 std::vector<plot::Point2D> pts;
                 pts.reserve(xs.size());
                 for (size_t i = 0; i < xs.size(); ++i)
                     pts.push_back({xs[i], ys[i]});
                 t.tris = plot::delaunay(pts);
                 PyLinearTriInterpolator li{
                     std::make_shared<PyTriangulation>(t), zs};
                 py::list out;
                 for (float yy : yv) {
                     py::list row;
                     for (float xx : xv) {
                         int tri = li.tri->find(xx, yy);
                         if (tri < 0) {
                             row.append(std::numeric_limits<
                                        double>::quiet_NaN());
                         } else {
                             auto [a, b, c] = li.plane(
                                 size_t(tri));
                             row.append(a * xx + b * yy + c);
                         }
                     }
                     out.append(row);
                 }
                 return out;
             },
             py::arg("x"), py::arg("y"), py::arg("z"),
             py::arg("xi"), py::arg("yi"),
             py::arg("interp") = "nn");
    mm.def("_spectral_helper",
             [cfgFrom](const py::object& x, const py::object& y,
                const py::object& nfft, const py::object& fs,
                const py::object& detrend,
                const py::object& window,
                const py::object& noverlap,
                const py::object& pad_to,
                const py::object& sides,
                const py::object& scale_by_freq,
                const py::object& mode) {
                 auto c = cfgFrom(
                     nfft.is_none() ? 0 : nfft.cast<int>(),
                     fs.is_none() ? 0.0f : fs.cast<float>(),
                     detrend, window,
                     noverlap.is_none() ? 0 : noverlap.cast<int>(),
                     pad_to.is_none() ? 0 : pad_to.cast<int>(),
                     scale_by_freq, mode);
                 auto r = pm::spectralHelper(
                     toFloats(x),
                     y.is_none() ? std::vector<float>{}
                                 : toFloats(y), c);
                 py::list rows;
                 for (uint32_t k = 0; k < r.numFreqs; ++k) {
                     py::list row;
                     for (uint32_t s = 0; s < r.numSegs; ++s) {
                         auto z = r.values[
                             size_t(k) * r.numSegs + s];
                         row.append(std::complex<double>(
                             z.real(), z.imag()));
                     }
                     rows.append(row);
                 }
                 return py::make_tuple(py::object(rows),
                                       py::cast(r.freqs),
                                       py::cast(r.t));
             },
             py::arg("x"), py::arg("y") = py::none(),
             py::arg("NFFT") = py::none(),
             py::arg("Fs") = py::none(),
             py::arg("detrend_func") = py::none(),
             py::arg("window") = py::none(),
             py::arg("noverlap") = py::none(),
             py::arg("pad_to") = py::none(),
             py::arg("sides") = py::none(),
             py::arg("scale_by_freq") = py::none(),
             py::arg("mode") = py::none());
}

inline void tri_008(py::class_<pm::Pca, std::shared_ptr<pm::Pca>>& cls_tri_6) {
    cls_tri_6.def(py::init([](const py::object& a) {
                 // a: rows of observations.
                 std::vector<std::vector<float>> rows;
                 for (auto r : a) {
                     std::vector<float> row;
                     for (auto v : r)
                         row.push_back(py::cast<float>(
                             py::reinterpret_borrow<py::object>(
                                 v)));
                     rows.push_back(std::move(row));
                 }
                 if (rows.empty())
                     throw std::invalid_argument("PCA: empty data");
                 uint32_t d = uint32_t(rows[0].size());
                 std::vector<float> flat;
                 flat.reserve(rows.size() * d);
                 for (auto& r : rows) {
                     if (r.size() != d)
                         throw std::invalid_argument(
                             "PCA pages must be rectangular");
                     flat.insert(flat.end(), r.begin(), r.end());
                 }
                 return std::make_shared<pm::Pca>(
                     pm::pca(flat, d));
             }), py::arg("a"));
    cls_tri_6.def_property_readonly("mu",
            [](const pm::Pca& p) { return p.mu; });
    cls_tri_6.def_property_readonly("sigma",
            [](const pm::Pca& p) { return p.sigma; });
    cls_tri_6.def_property_readonly("fracs",
            [](const pm::Pca& p) { return p.fracs; });
    cls_tri_6.def_property_readonly("evals",
            [](const pm::Pca& p) { return p.evals; });
    cls_tri_6.def_property_readonly("evecs",
            [](const pm::Pca& p) {
                py::list out;
                for (auto& r : p.evecs) out.append(py::cast(r));
                return out;
            });
    cls_tri_6.def_property_readonly("s",
            [](const pm::Pca& p) { return p.evals; });
    cls_tri_6.def("project",
            [](const pm::Pca& p, const py::object& a) {
                std::vector<float> flat;
                for (auto r : a)
                    for (auto v : r)
                        flat.push_back(py::cast<float>(
                            py::reinterpret_borrow<py::object>(
                                v)));
                auto out = p.project(flat);
                py::list rows;
                uint32_t d = uint32_t(p.mu.size());
                for (size_t i = 0; i * d < out.size(); ++i)
                    rows.append(py::cast(std::vector<float>(
                        out.begin() + i * d,
                        out.begin() + (i + 1) * d)));
                return rows;
            }, py::arg("x"));
    cls_tri_6.def("center",
            [](const pm::Pca& p, const py::object& x) {
                py::list out;
                for (auto r : x) {
                    py::list row;
                    size_t j = 0;
                    for (auto v : r)
                        row.append(
                            py::cast<float>(
                                py::reinterpret_borrow<
                                    py::object>(v)) -
                            p.mu[j++ % p.mu.size()]);
                    out.append(row);
                }
                return out;
            }, py::arg("x"));
}

} // namespace vpbind

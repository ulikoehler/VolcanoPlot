// tri bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void tri_001(py::class_<PyTriangulation, std::shared_ptr<PyTriangulation>>& cls_tri_1, py::module_& m) {
    cls_tri_1.def(py::init([](const py::object& x, const py::object& y,
                         const py::object& triangles,
                         const py::object& mask) {
                 auto t = std::make_shared<PyTriangulation>();
                 t->x = toFloats(x);
                 t->y = toFloats(y);
                 if (t->x.size() != t->y.size())
                     throw std::invalid_argument(
                         "x and y must be equal-length sequences");
                 if (triangles.is_none()) {
                     std::vector<plot::Point2D> pts;
                     pts.reserve(t->x.size());
                     for (size_t i = 0; i < t->x.size(); ++i)
                         pts.push_back({t->x[i], t->y[i]});
                     t->tris = plot::delaunay(pts);
                     t->isDelaunay = true;
                 } else {
                     t->tris = toTriangles(triangles);
                     for (auto& tri : t->tris)
                         if (tri.a >= t->x.size() ||
                             tri.b >= t->x.size() ||
                             tri.c >= t->x.size())
                             throw std::invalid_argument(
                                 "triangle indices out of range");
                 }
                 if (!mask.is_none()) {
                     for (auto m : mask)
                         t->mask.push_back(
                             py::cast<bool>(
                                 py::reinterpret_borrow<py::object>(m)));
                     if (t->mask.size() != t->tris.size())
                         throw std::invalid_argument(
                             "mask array must have same length as "
                             "triangles array");
                 }
                 return t;
             }),
             py::arg("x"), py::arg("y"),
             py::arg("triangles") = py::none(),
             py::arg("mask") = py::none());
    cls_tri_1.def_property_readonly(
            "x", [](const PyTriangulation& t) { return t.x; });
    cls_tri_1.def_property_readonly(
            "y", [](const PyTriangulation& t) { return t.y; });
    cls_tri_1.def_property_readonly(
            "triangles",
            [](const PyTriangulation& t) {
                std::vector<std::array<uint32_t, 3>> out;
                out.reserve(t.tris.size());
                for (auto& tri : t.tris)
                    out.push_back({tri.a, tri.b, tri.c});
                return out;
            });
    cls_tri_1.def_property_readonly(
            "mask",
            [](const PyTriangulation& t) -> py::object {
                if (t.mask.empty()) return py::none();
                std::vector<bool> m(t.mask.begin(), t.mask.end());
                return py::cast(m);
            });
    cls_tri_1.def_readonly("is_delaunay", &PyTriangulation::isDelaunay);
    cls_tri_1.def("get_masked_triangles",
             [](const PyTriangulation& t) {
                 auto ts = t.maskedTris();
                 std::vector<std::array<uint32_t, 3>> out;
                 out.reserve(ts.size());
                 for (auto& tri : ts)
                     out.push_back({tri.a, tri.b, tri.c});
                 return out;
             });
    cls_tri_1.def("set_mask",
             [](PyTriangulation& t, const py::object& mask) {
                 if (mask.is_none()) {
                     t.mask.clear();
                     return;
                 }
                 std::vector<char> m;
                 for (auto v : mask)
                     m.push_back(py::cast<bool>(
                         py::reinterpret_borrow<py::object>(v)));
                 if (m.size() != t.tris.size())
                     throw std::invalid_argument(
                         "mask array must have same length as "
                         "triangles array");
                 t.mask = std::move(m);
             },
             py::arg("mask"));
    cls_tri_1.def_property_readonly("edges", &PyTriangulation::edges);
    cls_tri_1.def_property_readonly(
            "neighbors",
            [](const PyTriangulation& t) {
                std::vector<std::array<int32_t, 3>> out;
                for (auto& n : t.neighbors())
                    out.push_back({n[0], n[1], n[2]});
                return out;
            });
    cls_tri_1.def("get_trifinder",
             [](std::shared_ptr<PyTriangulation> t) {
                 return std::make_shared<PyTrapezoidMapTriFinder>(
                     PyTrapezoidMapTriFinder{t});
             });
    cls_tri_1.def("calculate_plane_coefficients",
             [](const PyTriangulation& t, const py::object& z) {
                 auto zv = toFloats(z);
                 PyLinearTriInterpolator interp{
                     std::make_shared<PyTriangulation>(t), zv};
                 auto ts = t.maskedTris();
                 std::vector<std::array<float, 3>> out(ts.size());
                 for (size_t i = 0; i < ts.size(); ++i) {
                     auto [a, b, c] = interp.plane(i);
                     out[i] = {a, b, c};
                 }
                 return out;
             },
             py::arg("z"));
    cls_tri_1.def("__repr__",
             [](const PyTriangulation& t) {
                 return std::format(
                     "<volcanoplot.tri.Triangulation with {} points "
                     "and {} triangles>",
                     t.x.size(), t.tris.size());
             });
}

inline void tri_002(py::class_<PyTrapezoidMapTriFinder,
               std::shared_ptr<PyTrapezoidMapTriFinder>>& cls_tri_2) {
    cls_tri_2.def(py::init([](std::shared_ptr<PyTriangulation> t) {
                 return std::make_shared<PyTrapezoidMapTriFinder>(
                     PyTrapezoidMapTriFinder{t});
             }),
             py::arg("triangulation"));
    cls_tri_2.def("__call__",
             [](const PyTrapezoidMapTriFinder& f, float x, float y) {
                 return f.tri->find(x, y);
             },
             py::arg("x"), py::arg("y"));
}

inline void tri_003(py::class_<PyLinearTriInterpolator,
               std::shared_ptr<PyLinearTriInterpolator>>& cls_tri_3) {
    cls_tri_3.def(py::init([](std::shared_ptr<PyTriangulation> t,
                         const py::object& z) {
                 auto zv = toFloats(z);
                 if (zv.size() != t->x.size())
                     throw std::invalid_argument(
                         "triangulation and z arrays should be of "
                         "same length");
                 return std::make_shared<PyLinearTriInterpolator>(
                     PyLinearTriInterpolator{t, std::move(zv)});
             }),
             py::arg("triangulation"), py::arg("z"));
    cls_tri_3.def("__call__",
             [](const PyLinearTriInterpolator& i, const py::object& x,
                const py::object& y) {
                 auto xv = toFloats(x), yv = toFloats(y);
                 if (xv.size() != yv.size())
                     throw std::invalid_argument(
                         "x and y must be equal-length sequences");
                 std::vector<float> out(xv.size());
                 for (size_t k = 0; k < xv.size(); ++k) {
                     int ti = i.tri->find(xv[k], yv[k]);
                     if (ti < 0) {
                         out[k] = std::numeric_limits<float>::quiet_NaN();
                         continue;
                     }
                     auto [a, b, c] = i.plane(size_t(ti));
                     out[k] = a * xv[k] + b * yv[k] + c;
                 }
                 return out;
             },
             py::arg("x"), py::arg("y"));
    cls_tri_3.def("gradient",
             [](const PyLinearTriInterpolator& i, const py::object& x,
                const py::object& y) {
                 auto xv = toFloats(x), yv = toFloats(y);
                 std::vector<float> gx(xv.size()), gy(xv.size());
                 for (size_t k = 0; k < xv.size(); ++k) {
                     int ti = i.tri->find(xv[k], yv[k]);
                     if (ti < 0) {
                         gx[k] = gy[k] =
                             std::numeric_limits<float>::quiet_NaN();
                         continue;
                     }
                     auto [a, b, c] = i.plane(size_t(ti));
                     (void)c;
                     gx[k] = a;
                     gy[k] = b;
                 }
                 return std::make_tuple(gx, gy);
             },
             py::arg("x"), py::arg("y"));
}

inline void tri_004(py::class_<PyUniformTriRefiner,
               std::shared_ptr<PyUniformTriRefiner>>& cls_tri_4) {
    cls_tri_4.def(py::init([](std::shared_ptr<PyTriangulation> t) {
                 return std::make_shared<PyUniformTriRefiner>(
                     PyUniformTriRefiner{t});
             }),
             py::arg("triangulation"));
    cls_tri_4.def("refine_triangulation",
             [](const PyUniformTriRefiner& r, bool return_tri_index,
                int subdiv) -> py::object {
                 auto [rt, ancestors] =
                     refineTri(*r.tri, subdiv);
                 auto out = py::make_tuple(rt);
                 if (return_tri_index)
                     return py::make_tuple(rt, py::cast(ancestors));
                 return out;
             },
             py::arg("return_tri_index") = false,
             py::arg("subdiv") = 3);
    cls_tri_4.def("refine_field",
             [](const PyUniformTriRefiner& r, const py::object& z,
                const py::object& triinterpolator, int subdiv) {
                 auto zv = toFloats(z);
                 PyLinearTriInterpolator interp{r.tri, zv};
                 if (!triinterpolator.is_none())
                     interp = *triinterpolator.cast<
                         std::shared_ptr<PyLinearTriInterpolator>>();
                 auto [rt, ancestors] = refineTri(*r.tri, subdiv);
                 // Interpolate z at the refined nodes: `ancestors`
                 // gives each node's containing triangle in the
                 // original (masked) table — evaluate its plane.
                 std::vector<float> refZ(rt->x.size());
                 for (size_t k = 0; k < rt->x.size(); ++k) {
                     int ti = ancestors[k];
                     if (ti < 0) {
                         refZ[k] =
                             std::numeric_limits<float>::quiet_NaN();
                         continue;
                     }
                     auto [a, b, c] = interp.plane(size_t(ti));
                     refZ[k] = a * rt->x[k] + b * rt->y[k] + c;
                 }
                 return std::make_tuple(rt, refZ);
             },
             py::arg("z"), py::arg("triinterpolator") = py::none(),
             py::arg("subdiv") = 3);
}

inline void tri_005(py::class_<PyTriAnalyzer, std::shared_ptr<PyTriAnalyzer>>& cls_tri_5) {
    cls_tri_5.def(py::init([](std::shared_ptr<PyTriangulation> t) {
                 return std::make_shared<PyTriAnalyzer>(
                     PyTriAnalyzer{t});
             }),
             py::arg("triangulation"));
    cls_tri_5.def_property_readonly("scale_factors",
                               &PyTriAnalyzer::scaleFactors);
    cls_tri_5.def("circle_ratios", &PyTriAnalyzer::circleRatios,
             py::arg("rescale") = true);
    cls_tri_5.def("get_flat_tri_mask",
             [](const PyTriAnalyzer& a, float min_circle_ratio,
                bool rescale) {
                 auto ratios = a.circleRatios(rescale);
                 // mpl algorithm: iteratively mask flat *border*
                 // triangles until stable (border = triangle with a
                 // -1 neighbor under the current mask).
                 std::vector<char> mask =
                     a.tri->mask.empty()
                         ? std::vector<char>(a.tri->tris.size(), 0)
                         : a.tri->mask;
                 PyTriangulation work = *a.tri;
                 for (;;) {
                     work.mask = mask;
                     auto nb = work.neighbors();
                     auto ts = work.maskedTris();
                     // neighbors() returns indices into maskedTris —
                     // map back to unmasked indices for mask writes.
                     std::vector<size_t> unmasked;
                     for (size_t i = 0; i < work.tris.size(); ++i)
                         if (!mask[i]) unmasked.push_back(i);
                     bool changed = false;
                     for (size_t i = 0; i < ts.size(); ++i) {
                         bool border = nb[i][0] < 0 || nb[i][1] < 0 ||
                                       nb[i][2] < 0;
                         if (border &&
                             ratios[unmasked[i]] < min_circle_ratio) {
                             mask[unmasked[i]] = 1;
                             changed = true;
                         }
                     }
                     if (!changed) break;
                 }
                 std::vector<bool> out(mask.begin(), mask.end());
                 return out;
             },
             py::arg("min_circle_ratio") = 0.01f,
             py::arg("rescale") = true);
}

} // namespace vpbind

// path bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void path_001(py::class_<plot::Path>& cls_path_1) {
    cls_path_1.def(py::init([](const py::object& verts,
                         const py::object& codes,
                         int interpSteps, bool closed, bool readonly) {
                 std::vector<plot::Point2D> v;
                 if (py::isinstance<py::array>(verts)) {
                     auto a = py::array_t<float,
                         py::array::forcecast | py::array::c_style>::ensure(
                         verts);
                     if (!a) throw py::value_error("invalid vertices array");
                     auto r = a.unchecked<2>();
                     v.reserve(r.shape(0));
                     for (ssize_t i = 0; i < r.shape(0); ++i)
                         v.push_back({r(i, 0), r(i, 1)});
                 } else {
                     for (auto& [x, y] :
                          verts.cast<std::vector<std::pair<float,float>>>())
                         v.push_back({x, y});
                 }
                 if (!codes.is_none() && !v.empty()) {
                     auto c = codes.cast<std::vector<uint8_t>>();
                     if (c.size() != v.size())
                         throw py::value_error(
                             "'codes' must be a 1D list or array with the "
                             "same length of 'vertices'");
                     if (c[0] != plot::Path::MoveTo)
                         throw py::value_error(
                             "The first element of 'code' must be equal to "
                             "'MOVETO'");
                     std::vector<plot::Path::Code> cs;
                     cs.reserve(c.size());
                     for (auto b : c)
                         cs.push_back(static_cast<plot::Path::Code>(b));
                     return plot::Path(std::move(v), std::move(cs));
                 }
                 if (closed && !v.empty()) {
                     plot::Path p(std::move(v));
                     p.codes[0] = plot::Path::MoveTo;
                     p.codes.back() = plot::Path::ClosePoly;
                     return p;
                 }
                 return plot::Path(std::move(v));
             }),
             py::arg("vertices"), py::arg("codes") = py::none(),
             py::arg("_interpolation_steps") = 1,
             py::arg("closed") = false, py::arg("readonly") = false);
    cls_path_1.def_static("unit_circle", [] { return mplCirclePath(false); });
    cls_path_1.def_static("unit_circle_righthalf",
                    [] { return mplCirclePath(true); });
    cls_path_1.def_static("unit_rectangle",
                    [] { return plot::Path::rectangle(0.0f, 0.0f,
                                                      1.0f, 1.0f); });
    cls_path_1.def_static("unit_regular_polygon",
                    [](int n) { return mplPoly(n); },
                    py::arg("numVertices"));
        // mpl Path.unit_regular_star(n, innerCircle=0.5).
    cls_path_1.def_static("unit_regular_star",
                    [](int n, float inner) { return mplStar(n, inner); },
                    py::arg("numVertices"), py::arg("innerCircle") = 0.5f);
    cls_path_1.def_static("unit_regular_asterisk",
                    &mplAsteriskPath, py::arg("numVertices"));
        // Native spellings kept as aliases.
    cls_path_1.def_static("unit_star", &plot::Path::unitStar, py::arg("n"));
    cls_path_1.def_static("unit_asterisk", &plot::Path::unitAsterisk,
                    py::arg("n"));
    cls_path_1.def_static("unit_wedge", &plot::Path::unitWedge,
                    py::arg("theta1"), py::arg("theta2"),
                    py::arg("inner_r") = 0.0f);
    cls_path_1.def_static("rectangle", &plot::Path::rectangle,
                    py::arg("x"), py::arg("y"),
                    py::arg("w"), py::arg("h"));
        // mpl Path.ellipse(center, width, height, angle=0) — center
        // is a (x, y) pair; width/height are full extents.
    cls_path_1.def_static("ellipse",
                    [](std::pair<float,float> center, float w,
                       float h, float angle) {
                        return plot::Path::ellipse(
                            {center.first, center.second},
                            w * 0.5f, h * 0.5f, angle);
                    },
                    py::arg("center"), py::arg("width"),
                    py::arg("height"), py::arg("angle") = 0.0f);
    cls_path_1.def_static("arc",
                    [](double t1, double t2, const py::object& n) {
                        return mplArcPath(t1, t2,
                            n.is_none() ? 0 : n.cast<int>(), false);
                    },
                    py::arg("theta1"), py::arg("theta2"),
                    py::arg("n") = py::none());
    cls_path_1.def_static("wedge",
                    [](double t1, double t2, const py::object& n) {
                        return mplArcPath(t1, t2,
                            n.is_none() ? 0 : n.cast<int>(), true);
                    },
                    py::arg("theta1"), py::arg("theta2"),
                    py::arg("n") = py::none());
    cls_path_1.def_static("hatch",
                    [](const py::object& pattern, float density) {
                        if (pattern.is_none())
                            return plot::Path();
                        return hatchPathFor(
                            pattern.cast<std::string>(),
                            int(density));
                    },
                    py::arg("hatchpattern"), py::arg("density") = 6.0f);
    cls_path_1.def_static("make_compound_path",
                    [](const py::args& args) {
                        plot::Path out;
                        for (auto a : args) {
                            plot::Path p = a.cast<plot::Path>();
                            for (size_t i = 0; i < p.vertices.size(); ++i) {
                                auto code = i < p.codes.size()
                                    ? p.codes[i] : plot::Path::LineTo;
                                if (code == plot::Path::Stop) continue;
                                out.vertices.push_back(p.vertices[i]);
                                out.codes.push_back(code);
                            }
                        }
                        return out;
                    });
    cls_path_1.def("copy", [](const plot::Path& p) { return p; });
    cls_path_1.def("deepcopy",
             [](const plot::Path& p, const py::object& memo) { return p; },
             py::arg("memo") = py::none());
    cls_path_1.def("__len__", [](const plot::Path& p) {
                 return p.vertices.size(); });
    cls_path_1.def("__repr__",
             [](const plot::Path& p) {
                 return std::format("Path(array({} vertices), "
                                    "array({} codes))",
                                    p.vertices.size(), p.codes.size());
             });
    cls_path_1.def("__eq__",
             [](const plot::Path& a, const plot::Path& b) {
                 if (a.codes != b.codes ||
                     a.vertices.size() != b.vertices.size())
                     return false;
                 for (size_t i = 0; i < a.vertices.size(); ++i)
                     if (a.vertices[i].x != b.vertices[i].x ||
                         a.vertices[i].y != b.vertices[i].y)
                         return false;
                 return true;
             });
    cls_path_1.def("transformed",
             [](const plot::Path& p,
                const std::shared_ptr<plot::Transform>& t) {
                 return t ? p.transformed(*t) : p;
             },
             py::arg("transform"));
    cls_path_1.def("contains_point",
             [](const plot::Path& p, std::pair<float,float> pt,
                const std::shared_ptr<plot::Transform>& t, float radius) {
                 plot::Path q = t ? p.transformed(*t) : p;
                 plot::Point2D xy{pt.first, pt.second};
                 if (q.containsPoint(xy)) return true;
                 if (radius > 0.0f) {
                     for (auto& [a, b] : pathSegs(q)) {
                         plot::Point2D ab{b.x - a.x, b.y - a.y};
                         float len2 = ab.x * ab.x + ab.y * ab.y;
                         float u = len2 > 0 ? std::clamp(
                             ((xy.x - a.x) * ab.x + (xy.y - a.y) * ab.y) /
                                 len2, 0.0f, 1.0f) : 0.0f;
                         float dx = xy.x - (a.x + u * ab.x);
                         float dy = xy.y - (a.y + u * ab.y);
                         if (dx * dx + dy * dy <= radius * radius)
                             return true;
                     }
                 }
                 return false;
             },
             py::arg("point"), py::arg("transform") = py::none(),
             py::arg("radius") = 0.0f);
    cls_path_1.def("contains_points",
             [](const plot::Path& p, const py::object& pts,
                const std::shared_ptr<plot::Transform>& t, float radius) {
                 plot::Path q = t ? p.transformed(*t) : p;
                 auto arr = py::array_t<float,
                     py::array::forcecast | py::array::c_style>::ensure(pts);
                 if (!arr) throw py::value_error("invalid points array");
                 auto r = arr.unchecked<2>();
                 py::array_t<bool> out(r.shape(0));
                 auto w = out.mutable_unchecked<1>();
                 for (ssize_t i = 0; i < r.shape(0); ++i)
                     w(i) = q.containsPoint({r(i, 0), r(i, 1)});
                 return out;
             },
             py::arg("points"), py::arg("transform") = py::none(),
             py::arg("radius") = 0.0f);
    cls_path_1.def("contains_path",
             [](const plot::Path& p, const plot::Path& other,
                const std::shared_ptr<plot::Transform>& t) {
                 plot::Path q = t ? other.transformed(*t) : other;
                 for (auto& v : q.vertices)
                     if (!p.containsPoint(v)) return false;
                 return !q.vertices.empty();
             },
             py::arg("path"), py::arg("transform") = py::none());
    cls_path_1.def("intersects_path",
             [](const plot::Path& p, const plot::Path& other, bool filled) {
                 return pathIntersects(p, other, filled);
             },
             py::arg("other"), py::arg("filled") = true);
    cls_path_1.def("intersects_bbox",
             [](const plot::Path& p, const PyBbox& b, bool filled) {
                 auto rect = plot::Path::rectangle(
                     float(b.xMin()), float(b.yMin()),
                     float(b.xMax() - b.xMin()),
                     float(b.yMax() - b.yMin()));
                 return pathIntersects(p, rect, filled);
             },
             py::arg("bbox"), py::arg("filled") = true);
    cls_path_1.def("get_extents",
             [](const plot::Path& p,
                const std::shared_ptr<plot::Transform>& t,
                const py::kwargs& kw) {
                 plot::Path q = t ? p.transformed(*t) : p;
                 if (q.vertices.empty()) return PyBbox::null();
                 auto [mn, mx] = q.bounds();
                 return PyBbox{mn.x, mn.y, mx.x, mx.y};
             },
             py::arg("transform") = py::none());
    cls_path_1.def("to_polygons",
             [](const plot::Path& p,
                const std::shared_ptr<plot::Transform>& t,
                float width, float height, bool closedOnly) {
                 plot::Path q = t ? p.transformed(*t) : p;
                 py::list out;
                 for (auto& sub : q.toPolylines()) {
                     if (closedOnly && !sub.closed) continue;
                     if (sub.points.empty()) continue;
                     std::vector<plot::Point2D> pts = sub.points;
                     if (width > 0 && height > 0) {
                         std::vector<plot::Point2D> clip{
                             {0, 0}, {width, 0},
                             {width, height}, {0, height}};
                         auto clipped = plot::clipPolylineToPolygon(
                             pts, clip);
                         if (clipped.empty()) continue;
                         for (auto& c : clipped) {
                             plot::Path tmp(std::move(c));
                             out.append(pathVertsArray(tmp));
                         }
                         continue;
                     }
                     if (sub.closed) pts.push_back(pts.front());
                     out.append(pathVertsArray(
                         plot::Path(std::move(pts))));
                 }
                 return out;
             },
             py::arg("transform") = py::none(), py::arg("width") = 0,
             py::arg("height") = 0, py::arg("closed_only") = true);
    cls_path_1.def("iter_segments",
             [](const plot::Path& p,
                const std::shared_ptr<plot::Transform>& t,
                bool simplify, const py::object& sketch) {
                 plot::Path q = t ? p.transformed(*t) : p;
                 py::list out;
                 for (size_t i = 0; i < q.vertices.size(); ++i) {
                     py::tuple vert(2);
                     vert[0] = q.vertices[i].x;
                     vert[1] = q.vertices[i].y;
                     out.append(py::make_tuple(
                         vert,
                         i < q.codes.size()
                             ? int(q.codes[i])
                             : int(plot::Path::LineTo)));
                 }
                 return py::iter(out);
             },
             py::arg("transform") = py::none(),
             py::arg("simplify") = true, py::arg("sketch") = py::none());
}

} // namespace vpbind

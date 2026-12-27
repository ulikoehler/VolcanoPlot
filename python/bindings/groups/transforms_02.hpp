// transforms bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void transforms_015(py::class_<PyBbox>& cls_transforms_10) {
    cls_transforms_10.def(py::init([](const py::sequence& pts) {
                 if (py::len(pts) != 2)
                     throw std::invalid_argument(
                         "Bbox expects [[x0,y0],[x1,y1]]");
                 auto p0 = pts[0].cast<std::pair<double, double>>();
                 auto p1 = pts[1].cast<std::pair<double, double>>();
                 return PyBbox{p0.first, p0.second,
                               p1.first, p1.second};
             }),
             py::arg("points"));
    cls_transforms_10.def_static("from_bounds",
                    [](double x0, double y0, double w, double h) {
                        return PyBbox{x0, y0, x0 + w, y0 + h};
                    },
                    py::arg("x0"), py::arg("y0"), py::arg("width"),
                    py::arg("height"));
    cls_transforms_10.def_static("from_extents",
                    [](double x0, double y0, double x1, double y1,
                       const py::object&) {
                        return PyBbox{x0, y0, x1, y1};
                    },
                    py::arg("x0"), py::arg("y0"), py::arg("x1"),
                    py::arg("y1"), py::arg("minpos") = py::none());
    cls_transforms_10.def_static("null", [] { return PyBbox::null(); });
    cls_transforms_10.def_static("unit", [] { return PyBbox{0, 0, 1, 1}; });
    cls_transforms_10.def_static("union", [](const py::sequence& bboxes) {
            PyBbox out = PyBbox::null();
            for (auto b : bboxes) {
                auto bb = b.cast<PyBbox>();
                out.x0 = std::min(out.x0, bb.xMin());
                out.y0 = std::min(out.y0, bb.yMin());
                out.x1 = std::max(out.x1, bb.xMax());
                out.y1 = std::max(out.y1, bb.yMax());
            }
            return out;
        }, py::arg("bboxes"));
    cls_transforms_10.def_static("intersection",
                    [](const py::object& a, const py::object& b) {
                        PyBbox x = a.cast<PyBbox>(),
                               y = b.cast<PyBbox>();
                        PyBbox out{std::max(x.xMin(), y.xMin()),
                                   std::max(x.yMin(), y.yMin()),
                                   std::min(x.xMax(), y.xMax()),
                                   std::min(x.yMax(), y.yMax())};
                        if (out.isNull()) return py::object(py::none());
                        return py::object(py::cast(out));
                    },
                    py::arg("bbox1"), py::arg("bbox2"));
        // mpl Bbox.x0 etc. are plain corner accessors.
    cls_transforms_10.def_readwrite("x0", &PyBbox::x0);
    cls_transforms_10.def_readwrite("y0", &PyBbox::y0);
    cls_transforms_10.def_readwrite("x1", &PyBbox::x1);
    cls_transforms_10.def_readwrite("y1", &PyBbox::y1);
    cls_transforms_10.def_property_readonly("xmin", &PyBbox::xMin);
    cls_transforms_10.def_property_readonly("ymin", &PyBbox::yMin);
    cls_transforms_10.def_property_readonly("xmax", &PyBbox::xMax);
    cls_transforms_10.def_property_readonly("ymax", &PyBbox::yMax);
    cls_transforms_10.def_property_readonly("minposx",
                               [](const PyBbox& b) {
                                   return std::max(0.0, b.xMin());
                               });
    cls_transforms_10.def_property_readonly("minposy",
                               [](const PyBbox& b) {
                                   return std::max(0.0, b.yMin());
                               });
    cls_transforms_10.def_property_readonly("minpos",
                               [](const PyBbox& b) {
                                   return py::make_tuple(
                                       std::max(0.0, b.xMin()),
                                       std::max(0.0, b.yMin()));
                               });
    cls_transforms_10.def_property_readonly("bounds",
                               [](const PyBbox& b) {
                                   // mpl: raw corner diffs.
                                   return py::make_tuple(
                                       b.x0, b.y0, b.x1 - b.x0,
                                       b.y1 - b.y0);
                               });
    cls_transforms_10.def_property_readonly("extents",
                               [](const PyBbox& b) {
                                   return py::make_tuple(
                                       b.xMin(), b.yMin(),
                                       b.xMax(), b.yMax());
                               });
    cls_transforms_10.def_property_readonly("intervalx",
                               [](const PyBbox& b) {
                                   return py::make_tuple(b.x0, b.x1);
                               });
    cls_transforms_10.def_property_readonly("intervaly",
                               [](const PyBbox& b) {
                                   return py::make_tuple(b.y0, b.y1);
                               });
    cls_transforms_10.def_property_readonly("width",
                               [](const PyBbox& b) {
                                   return b.x1 - b.x0;
                               });
    cls_transforms_10.def_property_readonly("height",
                               [](const PyBbox& b) {
                                   return b.y1 - b.y0;
                               });
    cls_transforms_10.def_property_readonly("size",
                               [](const PyBbox& b) {
                                   return py::make_tuple(
                                       b.x1 - b.x0, b.y1 - b.y0);
                               });
    cls_transforms_10.def_property_readonly("p0",
                               [](const PyBbox& b) {
                                   return py::make_tuple(b.x0, b.y0);
                               });
    cls_transforms_10.def_property_readonly("p1",
                               [](const PyBbox& b) {
                                   return py::make_tuple(b.x1, b.y1);
                               });
    cls_transforms_10.def("get_points",
             [](const PyBbox& b) {
                 return py::make_tuple(
                     py::make_tuple(b.x0, b.y0),
                     py::make_tuple(b.x1, b.y1));
             });
    cls_transforms_10.def("corners",
             [](const PyBbox& b) {
                 py::list out;
                 out.append(py::make_tuple(b.x0, b.y0));
                 out.append(py::make_tuple(b.x0, b.y1));
                 out.append(py::make_tuple(b.x1, b.y0));
                 out.append(py::make_tuple(b.x1, b.y1));
                 return out;
             });
    cls_transforms_10.def("frozen", [](const PyBbox& b) { return b; });
    cls_transforms_10.def("is_unit",
             [](const PyBbox& b) {
                 return b.x0 == 0 && b.y0 == 0 && b.x1 == 1 &&
                        b.y1 == 1;
             });
    cls_transforms_10.def("contains",
             [](const PyBbox& b, double x, double y) {
                 return x >= b.xMin() && x <= b.xMax() &&
                        y >= b.yMin() && y <= b.yMax();
             },
             py::arg("x"), py::arg("y"));
    cls_transforms_10.def("containsx",
             [](const PyBbox& b, double x) {
                 return x >= b.xMin() && x <= b.xMax();
             },
             py::arg("x"));
    cls_transforms_10.def("containsy",
             [](const PyBbox& b, double y) {
                 return y >= b.yMin() && y <= b.yMax();
             },
             py::arg("y"));
    cls_transforms_10.def("fully_contains",
             [](const PyBbox& b, double x, double y) {
                 return x > b.xMin() && x < b.xMax() &&
                        y > b.yMin() && y < b.yMax();
             },
             py::arg("x"), py::arg("y"));
    cls_transforms_10.def("fully_containsx",
             [](const PyBbox& b, double x) {
                 return x > b.xMin() && x < b.xMax();
             },
             py::arg("x"));
    cls_transforms_10.def("fully_containsy",
             [](const PyBbox& b, double y) {
                 return y > b.yMin() && y < b.yMax();
             },
             py::arg("y"));
    cls_transforms_10.def("overlaps",
             [](const PyBbox& a, const PyBbox& o) {
                 return a.xMin() <= o.xMax() && a.xMax() >= o.xMin() &&
                        a.yMin() <= o.yMax() && a.yMax() >= o.yMin();
             },
             py::arg("other"));
    cls_transforms_10.def("fully_overlaps",
             [](const PyBbox& a, const PyBbox& o) {
                 return a.xMin() < o.xMax() && a.xMax() > o.xMin() &&
                        a.yMin() < o.yMax() && a.yMax() > o.yMin();
             },
             py::arg("other"));
    cls_transforms_10.def("count_contains",
             [](const PyBbox& b, const py::object& xs,
                const py::object& ys) {
                 auto xv = xs.cast<std::vector<double>>();
                 auto yv = ys.cast<std::vector<double>>();
                 size_t n = 0;
                 for (size_t i = 0; i < xv.size(); ++i)
                     n += xv[i] >= b.xMin() && xv[i] <= b.xMax() &&
                          yv[i] >= b.yMin() && yv[i] <= b.yMax();
                 return n;
             },
             py::arg("x"), py::arg("y"));
    cls_transforms_10.def("count_contains_indices",
             [](const PyBbox& b, const py::object& xs,
                const py::object& ys) {
                 auto xv = xs.cast<std::vector<double>>();
                 auto yv = ys.cast<std::vector<double>>();
                 py::list out;
                 for (size_t i = 0; i < xv.size(); ++i)
                     if (xv[i] >= b.xMin() && xv[i] <= b.xMax() &&
                         yv[i] >= b.yMin() && yv[i] <= b.yMax())
                         out.append(i);
                 return out;
             },
             py::arg("x"), py::arg("y"));
    cls_transforms_10.def("expanded",
             [](const PyBbox& b, double sw, double sh) {
                 double w = (b.x1 - b.x0) * sw / 2.0;
                 double h = (b.y1 - b.y0) * sh / 2.0;
                 return PyBbox{b.x0 - w, b.y0 - h,
                               b.x1 + w, b.y1 + h};
             },
             py::arg("sw"), py::arg("sh"));
    cls_transforms_10.def("padded",
             [](const PyBbox& b, double p) {
                 return PyBbox{b.x0 - p, b.y0 - p,
                               b.x1 + p, b.y1 + p};
             },
             py::arg("p"));
    cls_transforms_10.def("shrunk",
             [](const PyBbox& b, double mx, double my) {
                 return PyBbox{b.x0 * mx, b.y0 * my,
                               b.x1 * mx, b.y1 * my};
             },
             py::arg("mx"), py::arg("my"));
    cls_transforms_10.def("shrunk_to_aspect",
             [](const PyBbox& b, double boxAspect,
                const py::object& container, bool figAspect) {
                 PyBbox cont = container.is_none()
                                   ? PyBbox{0, 0, 1, 1}
                                   : container.cast<PyBbox>();
                 if (figAspect)
                     boxAspect *= (cont.xMax() - cont.xMin()) /
                                  (cont.yMax() - cont.yMin());
                 double bw = b.xMax() - b.xMin(),
                        bh = b.yMax() - b.yMin();
                 double cur = bw / bh;
                 double x0 = b.xMin(), y0 = b.yMin();
                 if (cur > boxAspect)
                     bw = bh * boxAspect;
                 else
                     bh = bw / boxAspect;
                 return PyBbox{x0, y0, x0 + bw, y0 + bh};
             },
             py::arg("box_aspect"),
             py::arg("container") = py::none(),
             py::arg("fig_aspect") = true);
    cls_transforms_10.def("translated",
             [](const PyBbox& b, double tx, double ty) {
                 return PyBbox{b.x0 + tx, b.y0 + ty,
                               b.x1 + tx, b.y1 + ty};
             },
             py::arg("tx"), py::arg("ty"));
    cls_transforms_10.def("transformed",
             [](const PyBbox& b, plot::TransformPtr t) {
                 // mpl returns a lazy TransformedBbox.
                 return PyTransformedBbox{b, std::move(t)};
             },
             py::arg("transform"));
    cls_transforms_10.def("inverse_transformed",
             [](const PyBbox& b, const plot::Transform& t) {
                 auto inv = t.inverted();
                 if (!inv)
                     throw std::runtime_error(
                         "transform is not invertible");
                 double xs[] = {b.x0, b.x1}, ys[] = {b.y0, b.y1};
                 PyBbox out = PyBbox::null();
                 for (double x : xs)
                     for (double y : ys) {
                         auto q = inv->apply({float(x), float(y)});
                         out.x0 = std::min(out.x0, double(q.x));
                         out.x1 = std::max(out.x1, double(q.x));
                         out.y0 = std::min(out.y0, double(q.y));
                         out.y1 = std::max(out.y1, double(q.y));
                     }
                 return out;
             },
             py::arg("transform"));
}

inline void transforms_016(py::class_<PyBbox>& cls_transforms_10, py::module_& m) {
    cls_transforms_10.def("anchored",
             [](const PyBbox& b, const py::object& anchor,
                const py::object& container) {
                 // mpl Bbox.anchored: slide b inside container so
                 // that the named point of b coincides with the same
                 // named point of the container.
                 PyBbox c = container.is_none()
                                ? PyBbox{0, 0, 1, 1}
                                : container.cast<PyBbox>();
                 double ax = 0.5, ay = 0.5;
                 if (py::isinstance<py::str>(anchor)) {
                     static const std::unordered_map<
                         std::string, std::pair<double, double>> m = {
                         {"C", {0.5, 0.5}}, {"SW", {0, 0}},
                         {"S", {0.5, 0}}, {"SE", {1, 0}},
                         {"E", {1, 0.5}}, {"NE", {1, 1}},
                         {"N", {0.5, 1}}, {"NW", {0, 1}},
                         {"W", {0, 0.5}}};
                     auto s = anchor.cast<std::string>();
                     auto it = m.find(s);
                     if (it == m.end())
                         throw std::invalid_argument(
                             "Bad anchor " + s);
                     ax = it->second.first;
                     ay = it->second.second;
                 } else {
                     auto p = anchor.cast<std::pair<double, double>>();
                     ax = p.first; ay = p.second;
                 }
                 double dx = (c.xMin() + ax * (c.xMax() - c.xMin())) -
                             (b.xMin() + ax * (b.xMax() - b.xMin()));
                 double dy = (c.yMin() + ay * (c.yMax() - c.yMin())) -
                             (b.yMin() + ay * (b.yMax() - b.yMin()));
                 return PyBbox{b.x0 + dx, b.y0 + dy,
                               b.x1 + dx, b.y1 + dy};
             },
             py::arg("anchor"), py::arg("container") = py::none());
        // mpl splitx(*args): split at the given x-coordinates.
    cls_transforms_10.def("splitx",
             [](const PyBbox& b, const py::args& args) {
                 std::vector<double> xs{b.x0};
                 for (auto a : args) xs.push_back(a.cast<double>());
                 xs.push_back(b.x1);
                 py::list out;
                 for (size_t i = 0; i + 1 < xs.size(); ++i)
                     out.append(PyBbox{xs[i], b.y0,
                                       xs[i + 1], b.y1});
                 return out;
             });
    cls_transforms_10.def("splity",
             [](const PyBbox& b, const py::args& args) {
                 std::vector<double> ys{b.y0};
                 for (auto a : args) ys.push_back(a.cast<double>());
                 ys.push_back(b.y1);
                 py::list out;
                 for (size_t i = 0; i + 1 < ys.size(); ++i)
                     out.append(PyBbox{b.x0, ys[i],
                                       b.x1, ys[i + 1]});
                 return out;
             });
    cls_transforms_10.def("__eq__",
             [](const PyBbox& a, const py::object& o) {
                 if (!py::isinstance<PyBbox>(o)) return false;
                 auto& b = o.cast<const PyBbox&>();
                 return a.x0 == b.x0 && a.y0 == b.y0 &&
                        a.x1 == b.x1 && a.y1 == b.y1;
             },
             py::arg("other"));
    cls_transforms_10.def("__array__",
             [](const PyBbox& b) {
                 py::module_ np = py::module_::import("numpy");
                 return np.attr("array")(py::make_tuple(
                     py::make_tuple(b.x0, b.y0),
                     py::make_tuple(b.x1, b.y1)));
             });
    cls_transforms_10.def("__repr__", [](const PyBbox& b) {
            return std::format("Bbox(x0={0}, y0={1}, x1={2}, y1={3})",
                               b.x0, b.y0, b.x1, b.y1);
        });
}

} // namespace vpbind

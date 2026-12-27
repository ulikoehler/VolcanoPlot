// path bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void path_002(py::class_<plot::Path>& cls_path_1) {
    cls_path_1.def("cleaned",
             [](const plot::Path& p,
                const std::shared_ptr<plot::Transform>& t,
                bool removeNans, const py::object& clip,
                bool simplify, bool curves, float strokeWidth,
                bool snap, const py::object& sketch) {
                 plot::Path q = t ? p.transformed(*t) : p;
                 if (removeNans) {
                     plot::Path c;
                     for (size_t i = 0; i < q.vertices.size(); ++i) {
                         auto& v = q.vertices[i];
                         auto code = i < q.codes.size()
                             ? q.codes[i] : plot::Path::LineTo;
                         if (!std::isfinite(v.x) || !std::isfinite(v.y)) {
                             if (!c.vertices.empty() &&
                                 code != plot::Path::MoveTo)
                                 c.vertices.push_back({0, 0}),
                                 c.codes.push_back(plot::Path::Stop);
                             continue;
                         }
                         if (!c.vertices.empty() &&
                             c.codes.back() == plot::Path::Stop &&
                             code != plot::Path::MoveTo)
                             code = plot::Path::MoveTo;
                         c.vertices.push_back(v);
                         c.codes.push_back(code);
                     }
                     q = std::move(c);
                 }
                 if (!curves) {
                     // Flatten curves to line segments.
                     plot::Path f;
                     for (auto& sub : q.toPolylines()) {
                         if (sub.points.empty()) continue;
                         f.moveTo(sub.points.front());
                         for (size_t i = 1; i < sub.points.size(); ++i)
                             f.lineTo(sub.points[i]);
                         if (sub.closed) {
                             f.vertices.push_back(sub.points.front());
                             f.codes.push_back(plot::Path::ClosePoly);
                         }
                     }
                     q = std::move(f);
                 }
                 return q;
             },
             py::arg("transform") = py::none(),
             py::arg("remove_nans") = false,
             py::arg("clip") = py::none(), py::arg("simplify") = false,
             py::arg("curves") = false, py::arg("stroke_width") = 1.0f,
             py::arg("snap") = false, py::arg("sketch") = py::none());
    cls_path_1.def("interpolated",
             [](const plot::Path& p, int steps) {
                 if (steps <= 1) return p;
                 plot::Path out;
                 for (size_t i = 0; i < p.vertices.size(); ++i) {
                     auto code = i < p.codes.size()
                         ? p.codes[i] : plot::Path::LineTo;
                     if (code == plot::Path::LineTo && i > 0) {
                         auto a = p.vertices[i - 1], b = p.vertices[i];
                         for (int s = 1; s <= steps; ++s) {
                             float u = float(s) / steps;
                             out.lineTo({a.x + u * (b.x - a.x),
                                         a.y + u * (b.y - a.y)});
                         }
                         continue;
                     }
                     out.vertices.push_back(p.vertices[i]);
                     out.codes.push_back(code);
                 }
                 return out;
             },
             py::arg("steps"));
    cls_path_1.def("reversed",
             [](const plot::Path& p) {
                 plot::Path out;
                 auto subs = p.toPolylines();
                 for (auto& sub : subs) {
                     std::reverse(sub.points.begin(), sub.points.end());
                     if (sub.points.empty()) continue;
                     out.moveTo(sub.points.front());
                     for (size_t i = 1; i < sub.points.size(); ++i)
                         out.lineTo(sub.points[i]);
                     if (sub.closed) {
                         out.vertices.push_back(sub.points.front());
                         out.codes.push_back(plot::Path::ClosePoly);
                     }
                 }
                 return out;
             });
    cls_path_1.def("clip_to_bbox",
             [](const plot::Path& p, const PyBbox& b, bool inside) {
                 std::vector<plot::Point2D> clip{
                     {float(b.xMin()), float(b.yMin())},
                     {float(b.xMax()), float(b.yMin())},
                     {float(b.xMax()), float(b.yMax())},
                     {float(b.xMin()), float(b.yMax())}};
                 plot::Path out;
                 for (auto& sub : p.toPolylines()) {
                     for (auto& c :
                          plot::clipPolylineToPolygon(sub.points, clip)) {
                         if (c.empty()) continue;
                         out.moveTo(c.front());
                         for (size_t i = 1; i < c.size(); ++i)
                             out.lineTo(c[i]);
                         if (sub.closed) {
                             out.vertices.push_back(c.front());
                             out.codes.push_back(plot::Path::ClosePoly);
                         }
                     }
                 }
                 return out;
             },
             py::arg("bbox"), py::arg("inside") = true);
    cls_path_1.def_property("vertices",
             [](const plot::Path& p) { return pathVertsArray(p); },
             [](plot::Path& p, const py::object& v) {
                 auto arr = py::array_t<float,
                     py::array::forcecast | py::array::c_style>::ensure(v);
                 if (!arr) throw py::value_error("invalid vertices");
                 auto r = arr.unchecked<2>();
                 p.vertices.clear();
                 for (ssize_t i = 0; i < r.shape(0); ++i)
                     p.vertices.push_back({r(i, 0), r(i, 1)});
                 if (p.codes.size() != p.vertices.size()) {
                     p.codes.assign(p.vertices.size(), plot::Path::LineTo);
                     if (!p.codes.empty())
                         p.codes[0] = plot::Path::MoveTo;
                 }
             });
    cls_path_1.def_property("codes",
             [](const plot::Path& p) { return pathCodesArray(p); },
             [](plot::Path& p, const py::object& c) {
                 auto v = c.cast<std::vector<uint8_t>>();
                 if (v.size() != p.vertices.size())
                     throw py::value_error(
                         "'codes' must match 'vertices' length");
                 p.codes.clear();
                 for (auto b : v)
                     p.codes.push_back(
                         static_cast<plot::Path::Code>(b));
             });
    cls_path_1.def_property_readonly("simplify_threshold",
             [] { return 1.0 / 9.0; });
    cls_path_1.def_property_readonly("should_simplify",
             [](const plot::Path& p) {
                 return !p.codes.empty() &&
                        std::ranges::all_of(p.codes, [](auto c) {
                            return c <= plot::Path::LineTo;
                        });
             });
    cls_path_1.def_property_readonly("has_nonfinite",
             [](const plot::Path& p) {
                 return std::ranges::any_of(p.vertices, [](auto& v) {
                     return !std::isfinite(v.x) || !std::isfinite(v.y);
                 });
             });
    cls_path_1.def_property_readonly("readonly", [] { return false; });
    cls_path_1.def_property_readonly("dimensions",
             [](const plot::Path& p) {
                 return p.vertices.empty() ? 0 : 2;
             });
}

inline void path_003(py::module_& m) {
    // mpl Path code constants (Path.MOVETO etc.).
    {
        py::object pc = m.attr("Path");
        pc.attr("STOP")     = py::int_((int)plot::Path::Stop);
        pc.attr("MOVETO")   = py::int_((int)plot::Path::MoveTo);
        pc.attr("LINETO")   = py::int_((int)plot::Path::LineTo);
        pc.attr("CURVE3")   = py::int_((int)plot::Path::Curve3);
        pc.attr("CURVE4")   = py::int_((int)plot::Path::Curve4);
        pc.attr("CLOSEPOLY") = py::int_((int)plot::Path::ClosePoly);
        {
            py::dict nvc;
            nvc[py::int_(0)] = 1;  // STOP
            nvc[py::int_(1)] = 1;  // MOVETO
            nvc[py::int_(2)] = 1;  // LINETO
            nvc[py::int_(3)] = 2;  // CURVE3
            nvc[py::int_(4)] = 3;  // CURVE4
            nvc[py::int_(79)] = 1; // CLOSEPOLY
            pc.attr("NUM_VERTICES_FOR_CODE") = nvc;
        }
        pc.attr("simplify_threshold") = 1.0 / 9.0;
        try {
            pc.attr("code_type") =
                py::module_::import("numpy").attr("uint8");
        } catch (...) {}
    }
}

inline void path_004(py::module_& m) {
    // mpl matplotlib.path submodule.
    {
        auto pathMod = m.def_submodule("path");
        pathMod.attr("Path") = m.attr("Path");
    }
}

inline void path_005(py::module_& m) {
    // mpl matplotlib.hatch submodule.
    {
        auto hm = m.def_submodule("hatch");
        hm.attr("Path") = m.attr("Path");
        py::class_<PyHatchPattern>(hm, "HatchPatternBase")
            .def(py::init<>())
            .def_readonly("num_vertices", &PyHatchPattern::numVertices)
            .def("set_vertices_and_codes",
                 &PyHatchPattern::setVerticesAndCodes,
                 py::arg("vertices"), py::arg("codes"));
        py::class_<PyHatchHorizontal, PyHatchPattern>
            hH(hm, "HorizontalHatch");
        hH.def(py::init<std::string, int>(),
               py::arg("hatch"), py::arg("density"))
          .def_readonly("num_lines", &PyHatchHorizontal::numLines);
        py::class_<PyHatchVertical, PyHatchPattern>
            hV(hm, "VerticalHatch");
        hV.def(py::init<std::string, int>(),
               py::arg("hatch"), py::arg("density"))
          .def_readonly("num_lines", &PyHatchVertical::numLines);
        py::class_<PyHatchNorthEast, PyHatchPattern>
            hNE(hm, "NorthEastHatch");
        hNE.def(py::init<std::string, int>(),
                py::arg("hatch"), py::arg("density"))
           .def_readonly("num_lines", &PyHatchNorthEast::numLines);
        py::class_<PyHatchSouthEast, PyHatchPattern>
            hSE(hm, "SouthEastHatch");
        hSE.def(py::init<std::string, int>(),
                py::arg("hatch"), py::arg("density"))
           .def_readonly("num_lines", &PyHatchSouthEast::numLines);
        py::class_<PyHatchShapes, PyHatchPattern>
            hSh(hm, "Shapes");
        hSh.def_readonly("num_rows", &PyHatchShapes::numRows)
           .def_readonly("num_shapes", &PyHatchShapes::numShapes)
           .def_readonly("size", &PyHatchShapes::size)
           .def_readonly("filled", &PyHatchShapes::filled);
        py::class_<PyHatchCircles, PyHatchShapes>
            hCi(hm, "Circles");
        hCi.def(py::init<std::string, int>(),
                py::arg("hatch"), py::arg("density"));
        py::class_<PyHatchSmallCircles, PyHatchCircles>
            hSC(hm, "SmallCircles");
        hSC.def(py::init<std::string, int>(),
                py::arg("hatch"), py::arg("density"))
           .attr("size") = 0.2f;
        py::class_<PyHatchLargeCircles, PyHatchCircles>
            hLC(hm, "LargeCircles");
        hLC.def(py::init<std::string, int>(),
                py::arg("hatch"), py::arg("density"))
           .attr("size") = 0.35f;
        py::class_<PyHatchSmallFilledCircles, PyHatchCircles>
            hSF(hm, "SmallFilledCircles");
        hSF.def(py::init<std::string, int>(),
                py::arg("hatch"), py::arg("density"))
           .attr("size") = 0.1f;
        hSF.attr("filled") = true;
        py::class_<PyHatchStars, PyHatchShapes>
            hSt(hm, "Stars");
        hSt.def(py::init<std::string, int>(),
                py::arg("hatch"), py::arg("density"))
           .attr("size") = 1.0f / 3.0f;
        hSt.attr("filled") = true;
        hm.attr("_hatch_types") = py::make_tuple(
            hH, hV, hNE, hSE, hSC, hLC, hSF, hSt);
        hm.def("get_path",
               [](const std::string& pattern, int density) {
                   return hatchPathFor(pattern, density);
               },
               py::arg("hatchpattern"), py::arg("density") = 6);
    }
}

} // namespace vpbind

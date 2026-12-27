// patches_mod bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void patches_mod_001(py::class_<plot::Cycler>& cls_patches_mod_1) {
    cls_patches_mod_1.def("__len__", &plot::Cycler::length);
    cls_patches_mod_1.def("reset", &plot::Cycler::reset);
    cls_patches_mod_1.def("__add__",
             [](const plot::Cycler& a, const plot::Cycler& b) {
                 return a + b;
             });
    cls_patches_mod_1.def("__mul__",
             [](const plot::Cycler& a, const plot::Cycler& b) {
                 return a * b;
             });
}

inline void patches_mod_002(py::module_& m) {
    m.def("cycler",
          [](const py::args& args, const py::kwargs& kw) {
              return makeCycler(args, kw);
          },
          "mpl cycler(): cycler(color=[...]) or cycler('color', [...]) — "
          "multi-key form takes the outer product.");
}

inline void patches_mod_003(auto&& patches) {
    patches.def("Rectangle",
        [](std::pair<float,float> xy, float w, float h, float angle,
           const py::kwargs& kw) {
            auto p = plot::patch::Rectangle(xy.first, xy.second, w, h);
            if (angle != 0.0f)
                p.path = p.path.transformed(plot::Affine2D::rotateAround(
                    xy.first, xy.second, angle));
            applyPatchStyle(p, kw);
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("xy"), py::arg("width"), py::arg("height"),
        py::arg("angle") = 0.0f);
}

inline void patches_mod_004(auto&& patches) {
    patches.def("Circle",
        [](std::pair<float,float> xy, float radius,
           const py::kwargs& kw) {
            auto p = plot::patch::Circle({xy.first, xy.second}, radius);
            applyPatchStyle(p, kw);
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("xy"), py::arg("radius") = 0.5f);
}

inline void patches_mod_005(auto&& patches) {
    patches.def("Ellipse",
        [](std::pair<float,float> xy, float w, float h, float angle,
           const py::kwargs& kw) {
            auto p = plot::patch::Ellipse({xy.first, xy.second}, w, h,
                                          angle);
            applyPatchStyle(p, kw);
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("xy"), py::arg("width"), py::arg("height"),
        py::arg("angle") = 0.0f);
}

inline void patches_mod_006(auto&& patches) {
    patches.def("Polygon",
        [](const std::vector<std::pair<float,float>>& xy, bool closed,
           const py::kwargs& kw) {
            std::vector<plot::Point2D> v;
            v.reserve(xy.size());
            for (auto& [x, y] : xy) v.push_back({x, y});
            auto p = plot::patch::Polygon(std::move(v), closed);
            applyPatchStyle(p, kw);
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("xy"), py::arg("closed") = true);
}

inline void patches_mod_007(auto&& patches) {
    patches.def("Wedge",
        [](std::pair<float,float> center, float r, float t1, float t2,
           const py::kwargs& kw) {
            auto p = plot::patch::Wedge({center.first, center.second},
                                        r, t1, t2);
            applyPatchStyle(p, kw);
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("center"), py::arg("r"),
        py::arg("theta1"), py::arg("theta2"));
}

inline void patches_mod_008(auto&& patches) {
    patches.def("FancyBboxPatch",
        [](std::pair<float,float> xy, float w, float h,
           const py::object& boxstyle, float mutation_scale,
           const py::kwargs& kw) {
            plot::Patch p;
            std::optional<plot::BoxStyleSpec> spec;
            if (py::isinstance<PyBoxStyle>(boxstyle))
                spec = boxstyle.cast<PyBoxStyle>().spec;
            else if (auto s = plot::parseBoxStyle(
                         boxstyle.cast<std::string>()))
                spec = *s;
            if (spec) {
                auto s = *spec;
                s.mutationSize *= mutation_scale;
                p = plot::patch::FancyBboxPatch(xy.first, xy.second,
                                              w, h, s);
            } else {
                p = plot::patch::FancyBboxPatch(xy.first, xy.second,
                                              w, h);
            }
            applyPatchStyle(p, kw);
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("xy"), py::arg("width"), py::arg("height"),
        py::arg("boxstyle") = "round", py::arg("mutation_scale") = 1.0f);
}

inline void patches_mod_009(auto&& patches) {
    patches.def("FancyArrowPatch",
        [](const py::object& posA, const py::object& posB,
           const py::object& path, const py::object& arrowstyle,
           const py::object& connectionstyle, const py::object& patchA,
           const py::object& patchB, float shrinkA, float shrinkB,
           float mutation_scale, const py::object& mutation_aspect,
           float dpi_cor, const py::kwargs& kw) {
            auto pt = [](const py::object& o) {
                auto v = o.cast<std::pair<float,float>>();
                return plot::Point2D{v.first, v.second};
            };
            plot::Point2D a{0, 0}, b{0, 0};
            bool hasAB = false;
            if (!posA.is_none() && !posB.is_none()) {
                a = pt(posA); b = pt(posB); hasAB = true;
            } else if (!path.is_none()) {
                auto pathObj = path.cast<plot::Path>();
                if (pathObj.vertices.size() >= 2) {
                    a = pathObj.vertices.front();
                    b = pathObj.vertices.back();
                    hasAB = true;
                }
            }
            if (!hasAB)
                throw py::value_error(
                    "FancyArrowPatch requires posA/posB or path");
            // shrinkA/B are in points → data approx via mutation scale.
            float shrink = (shrinkA + shrinkB) * 0.5f;
            float len = std::hypot(b.x - a.x, b.y - a.y);
            if (len > 0 && shrink != 0) {
                float ux = (b.x - a.x) / len, uy = (b.y - a.y) / len;
                a.x += ux * shrinkA * mutation_scale * 0.02f;
                a.y += uy * shrinkA * mutation_scale * 0.02f;
                b.x -= ux * shrinkB * mutation_scale * 0.02f;
                b.y -= uy * shrinkB * mutation_scale * 0.02f;
            }
            // arrowstyle: '-|>' (filled head), '-[' (bracket), '-'
            // (line only), '<|-|>' etc. — bracket styles draw a thin
            // head; ArrowStyle objects resolve to their name.
            std::string as = "-|>";
            if (!arrowstyle.is_none()) {
                if (py::isinstance<PyArrowStyle>(arrowstyle))
                    as = arrowstyle.cast<PyArrowStyle>().name;
                else
                    as = arrowstyle.cast<std::string>();
            }
            bool headless = as == "-" || as == "Curve";
            auto p = plot::patch::FancyArrowPatch(
                a, b, headless ? 0.0f : 0.2f * mutation_scale,
                headless ? 0.0f : 0.4f * mutation_scale);
            applyPatchStyle(p, kw);
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("posA"), py::arg("posB"), py::arg("path") = py::none(),
        py::arg("arrowstyle") = py::str("simple"),
        py::arg("connectionstyle") = py::str("arc3"),
        py::arg("patchA") = py::none(), py::arg("patchB") = py::none(),
        py::arg("shrinkA") = 2.0f, py::arg("shrinkB") = 2.0f,
        py::arg("mutation_scale") = 1.0f,
        py::arg("mutation_aspect") = py::none(),
        py::arg("dpi_cor") = 1.0f);
}

inline void patches_mod_010(auto&& patches) {
    patches.def("PathPatch",
        [](const plot::Path& path, const py::kwargs& kw) {
            auto p = plot::patch::PathPatch(path);
            applyPatchStyle(p, kw);
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("path"));
}

inline void patches_mod_011(auto&& patches) {
    patches.def("Arrow",
        [](float x, float y, float dx, float dy, float width,
           const py::kwargs& kw) {
            auto p = plot::patch::FancyArrowPatch({x, y}, {x + dx, y + dy},
                                                  width, width * 2.0f);
            applyPatchStyle(p, kw);
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("x"), py::arg("y"), py::arg("dx"), py::arg("dy"),
        py::arg("width") = 0.1f);
}

inline void patches_mod_012(auto&& patches) {
    patches.def("RegularPolygon",
        [](std::pair<float,float> xy, int n, float radius,
           float orientation, const py::kwargs& kw) {
            // mpl orientation is in radians from the x axis.
            auto p = plot::patch::PathPatch(
                plot::Path::unitRegularPolygon(n).transformed(
                    plot::Affine2D::translate(xy.first, xy.second)
                        .concat(plot::Affine2D::scale(radius))
                        .concat(plot::Affine2D::rotate(orientation))));
            applyPatchStyle(p, kw);
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("xy"), py::arg("numVertices"), py::arg("radius") = 5.0f,
        py::arg("orientation") = 0.0f);
}

inline void patches_mod_013(auto&& patches) {
    patches.def("CirclePolygon",
        [](std::pair<float,float> xy, float radius, int resolution,
           const py::kwargs& kw) {
            auto p = plot::patch::PathPatch(
                plot::Path::unitRegularPolygon(std::max(resolution, 3))
                    .transformed(
                        plot::Affine2D::translate(xy.first, xy.second)
                            .concat(plot::Affine2D::scale(radius))));
            applyPatchStyle(p, kw);
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("xy"), py::arg("radius") = 5.0f,
        py::arg("resolution") = 20);
}

inline void patches_mod_014(auto&& patches) {
    patches.def("Arc",
        [](std::pair<float,float> xy, float w, float h, float angle,
           float t1, float t2, const py::kwargs& kw) {
            plot::Path path;
            constexpr float kRad = 0.017453292519943295f;
            float rot = angle * kRad, cr = std::cos(rot), sr = std::sin(rot);
            int n = std::max(16, int(std::abs(t2 - t1) / 4.0f));
            for (int i = 0; i <= n; ++i) {
                float t = (t1 + (t2 - t1) * float(i) / n) * kRad;
                float x = w * 0.5f * std::cos(t), y = h * 0.5f * std::sin(t);
                plot::Point2D q{xy.first + x * cr - y * sr,
                                xy.second + x * sr + y * cr};
                if (i) path.lineTo(q); else path.moveTo(q);
            }
            auto p = plot::patch::PathPatch(std::move(path));
            p.style.face.a = 0;  // mpl Arc is always unfilled
            applyPatchStyle(p, kw);
            p.style.face.a = 0;
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("xy"), py::arg("width"), py::arg("height"),
        py::arg("angle") = 0.0f, py::arg("theta1") = 0.0f,
        py::arg("theta2") = 360.0f);
}

inline void patches_mod_015(auto&& patches) {
    patches.def("Annulus",
        [](std::pair<float,float> xy, float r, float width,
           float angle, const py::kwargs& kw) {
            (void)angle;  // circular ring — rotation is invisible
            float ro = r + width * 0.5f, ri = r - width * 0.5f;
            if (ri < 0) ri = 0;
            plot::Path path;
            constexpr int N = 96;
            constexpr float kPi = 3.14159265358979323846f;
            for (int i = 0; i <= N; ++i) {
                float t = 2 * kPi * float(i) / N;
                plot::Point2D q{xy.first + ro * std::cos(t),
                                xy.second + ro * std::sin(t)};
                if (i) path.lineTo(q); else path.moveTo(q);
            }
            for (int i = N; i >= 0; --i) {
                float t = 2 * kPi * float(i) / N;
                path.lineTo({xy.first + ri * std::cos(t),
                             xy.second + ri * std::sin(t)});
            }
            path.close();
            auto p = plot::patch::PathPatch(std::move(path));
            applyPatchStyle(p, kw);
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("xy"), py::arg("r"), py::arg("width"),
        py::arg("angle") = 0.0f);
}

inline void patches_mod_016(auto&& patches) {
    patches.def("StepPatch",
        [](std::vector<float> values, std::vector<float> edges,
           const std::string& orientation, const py::object& baseline,
           const py::kwargs& kw) {
            if (edges.size() != values.size() + 1)
                throw py::value_error(std::format(
                    "Size mismatch between \"values\" and \"edges\". "
                    "Expected len(values) + 1 == len(edges), but "
                    "len(values) = {} and len(edges) = {}",
                    values.size(), edges.size()));
            plot::Path path;
            bool horiz = orientation == "horizontal";
            auto vert = [&](float a, float b, bool move) {
                if (move) path.moveTo(horiz ? plot::Point2D{b, a}
                                            : plot::Point2D{a, b});
                else     path.lineTo(horiz ? plot::Point2D{b, a}
                                           : plot::Point2D{a, b});
            };
            const size_t n = values.size();
            if (n) {
                // mpl _update_path: x = repeat(edges, 2),
                // y = repeat(values, 2) with baseline padding.
                bool arrBase = !baseline.is_none() &&
                               PySequence_Check(baseline.ptr());
                std::vector<float> base;
                if (arrBase) base = toFloats(baseline);
                float sb = (!baseline.is_none() && !arrBase)
                               ? baseline.cast<float>() : 0.0f;
                bool first = true;
                for (size_t i = 0; i < n; ++i) {
                    if (first) {
                        if (baseline.is_none())
                            vert(edges[i], values[i], true);
                        else if (arrBase)
                            vert(edges[i], base[i], true);
                        else
                            vert(edges[i], sb, true);
                        vert(edges[i], values[i], false);
                        first = false;
                    }
                    vert(edges[i + 1], values[i], false);
                    if (i + 1 < n) vert(edges[i + 1], values[i + 1], false);
                }
                if (baseline.is_none())
                    vert(edges[n], values[n - 1], false);
                else if (!arrBase)
                    vert(edges[n], sb, false);
                else {
                    // baseline array: walk back along the base edge.
                    for (size_t i = n; i-- > 0;) {
                        vert(edges[i + 1], base[i], false);
                        vert(edges[i], base[i], false);
                    }
                    path.close();
                }
            }
            auto p = plot::patch::PathPatch(std::move(path));
            applyPatchStyle(p, kw);
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("values"), py::arg("edges"),
        py::arg("orientation") = "vertical",
        py::arg("baseline") = py::float_(0.0));
}

} // namespace vpbind

// patches_mod bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void patches_mod_017(auto&& patches) {
    patches.def("FancyArrow",
        [](float x, float y, float dx, float dy, float width,
           bool length_includes_head, const py::object& head_width,
           const py::object& head_length, const std::string& shape,
           float overhang, bool head_starts_at_zero,
           const py::kwargs& kw) {
            // mpl FancyArrow: shaft rect + head triangle in data coords.
            float len = std::hypot(dx, dy);
            plot::Path path;
            if (len > 0) {
                float ux = dx / len, uy = dy / len;
                float px = -uy, py = ux;  // perpendicular
                float hw = head_width.is_none()
                               ? 3.0f * width : head_width.cast<float>();
                float hl = !head_length.is_none()
                               ? head_length.cast<float>()
                               : 1.5f * (length_includes_head
                                             ? hw : hw + width);
                float sl = length_includes_head ? len : len - hl;
                // head_starts_at_zero: head's tail sits at the origin.
                float hx = head_starts_at_zero ? -hl : 0.0f;
                float hwL = shape == "left"  ? hw / 2 :
                            shape == "right" ? 0.0f    : hw / 2;
                float hwR = shape == "right" ? hw / 2 :
                            shape == "left"  ? 0.0f    : hw / 2;
                auto P = [&](float s, float t) {
                    return plot::Point2D{x + ux * s + px * t,
                                         y + uy * s + py * t};
                };
                path.moveTo(P(0, -width / 2));
                path.lineTo(P(sl, -width / 2));
                path.lineTo(P(sl + hx - overhang * hl, -hwL));
                path.lineTo(P(length_includes_head ? len + hx
                                                   : len, 0));
                path.lineTo(P(sl + hx - overhang * hl, hwR));
                path.lineTo(P(sl, width / 2));
                path.lineTo(P(0, width / 2));
                path.close();
            }
            auto p = plot::patch::PathPatch(std::move(path));
            applyPatchStyle(p, kw);
            PyPatch pp; pp.spec = std::move(p);
            return pp;
        },
        py::arg("x"), py::arg("y"), py::arg("dx"), py::arg("dy"),
        py::arg("width") = 0.001f,
        py::arg("length_includes_head") = false,
        py::arg("head_width") = py::none(),
        py::arg("head_length") = py::none(),
        py::arg("shape") = "full", py::arg("overhang") = 0.0f,
        py::arg("head_starts_at_zero") = false);
}

inline void patches_mod_018(auto&& patches) {
    patches.def("Shadow",
        [](PyPatch& src, float ox, float oy, float shade,
           const py::kwargs& kw) {
            if (shade < 0.0f || shade > 1.0f)
                throw py::value_error(
                    "shade must be between 0 and 1.");
            PyPatch pp;
            pp.spec = src.spec;
            // mpl: face color darkened toward black by `shade`.
            pp.spec.style.face.r *= 1.0f - shade;
            pp.spec.style.face.g *= 1.0f - shade;
            pp.spec.style.face.b *= 1.0f - shade;
            pp.ptOffset = std::pair{ox, oy};
            applyPatchStyle(pp.spec, kw);
            return pp;
        },
        py::arg("patch"), py::arg("ox"), py::arg("oy"),
        py::arg("shade") = 0.7f);
}

inline void patches_mod_019(auto&& patches) {
    patches.def("ConnectionPatch",
        [](std::pair<float,float> xyA, std::pair<float,float> xyB,
           const std::string& coordsA, const py::object& coordsB,
           const py::object& axesA, const py::object& axesB,
           const py::object& arrowstyle, const py::object& connectionstyle,
           const py::object& patchA, const py::object& patchB,
           float shrinkA, float shrinkB, float mutation_scale,
           const py::object& mutation_aspect, bool clip_on,
           const py::kwargs& kw) {
            PyPatch pp;
            auto& c = pp.conn.emplace();
            c.a = {xyA.first, xyA.second};
            c.b = {xyB.first, xyB.second};
            c.coordsA = coordsA;
            c.coordsB = coordsB.is_none() ? coordsA
                                        : coordsB.cast<std::string>();
            c.shrinkA = shrinkA; c.shrinkB = shrinkB;
            c.mutationScale = mutation_scale;
            applyPatchStyle(pp.spec, kw);
            return pp;
        },
        py::arg("xyA"), py::arg("xyB"), py::arg("coordsA"),
        py::arg("coordsB") = py::none(),
        py::arg("axesA") = py::none(), py::arg("axesB") = py::none(),
        py::arg("arrowstyle") = py::str("-"),
        py::arg("connectionstyle") = py::str("arc3"),
        py::arg("patchA") = py::none(), py::arg("patchB") = py::none(),
        py::arg("shrinkA") = 0.0f, py::arg("shrinkB") = 0.0f,
        py::arg("mutation_scale") = 10.0f,
        py::arg("mutation_aspect") = py::none(),
        py::arg("clip_on") = false);
}

inline void patches_mod_020(auto&& patches) {
    patches.def("get_cos_sin",
        [](float x0, float y0, float x1, float y1) {
            float dx = x1 - x0, dy = y1 - y0;
            float d = std::hypot(dx, dy);
            if (d == 0) return std::make_tuple(0.0f, 0.0f, dx, dy);
            return std::make_tuple(dx / d, dy / d, dx, dy);
        },
        py::arg("x0"), py::arg("y0"), py::arg("x1"), py::arg("y1"));
}

inline void patches_mod_021(auto&& patches) {
    patches.def("inside_circle",
        [](float x, float y, float r) {
            float cx = 0.0f, cy = 0.0f;
            if (x * x + y * y < r * r) { cx = x; cy = y; }
            else {
                float d = std::hypot(x, y);
                cx = r * x / d; cy = r * y / d;
            }
            return std::pair{cx, cy};
        },
        py::arg("x"), py::arg("y"), py::arg("r"));
}

inline void patches_mod_022(auto&& patches) {
    patches.def("get_intersection",
        [](float x1, float y1, float x2, float y2,
           float x3, float y3, float x4, float y4) -> py::object {
            float den = (y4 - y3) * (x2 - x1) - (x4 - x3) * (y2 - y1);
            if (den == 0) return py::none();
            float nx = ((x4 - x3) * (y1 - y3) - (y4 - y3) * (x1 - x3)) / den;
            return py::cast(std::pair{x1 + nx * (x2 - x1),
                                      y1 + nx * (y2 - y1)});
        },
        py::arg("x1"), py::arg("y1"), py::arg("x2"), py::arg("y2"),
        py::arg("x3"), py::arg("y3"), py::arg("x4"), py::arg("y4"));
}

inline void patches_mod_023(auto&& patches) {
    patches.def("get_parallels",
        [](float x0, float y0, float x1, float y1, float width) {
            float dx = x1 - x0, dy = y1 - y0;
            float d = std::hypot(dx, dy);
            float nx = d ? -dy / d * width / 2 : 0.0f;
            float ny = d ?  dx / d * width / 2 : 0.0f;
            return std::make_tuple(x0 + nx, y0 + ny, x1 + nx, y1 + ny,
                                   x1 - nx, y1 - ny, x0 - nx, y0 - ny);
        },
        py::arg("x0"), py::arg("y0"), py::arg("x1"), py::arg("y1"),
        py::arg("width"));
}

inline void patches_mod_024(auto&& patches) {
    patches.def("split_path_inout",
        [](const plot::Path& path,
           const std::vector<std::pair<float,float>>& polygon) {
            // mpl splits a path into inside/outside segments against a
            // closed polygon — return (inside_vertices, outside_vertices)
            // as flattened polylines.
            std::vector<plot::Point2D> ringVerts;
            ringVerts.reserve(polygon.size());
            for (auto& [x, y] : polygon) ringVerts.push_back({x, y});
            plot::Path ring(std::move(ringVerts));
            py::list in, out;
            for (auto& sub : path.toPolylines()) {
                std::vector<plot::Point2D> cur;
                bool curIn = false;
                bool started = false;
                for (auto& q : sub.points) {
                    bool inside = ring.containsPoint(q);
                    if (!started) { curIn = inside; started = true; }
                    if (inside != curIn) {
                        (curIn ? in : out).append(py::cast(cur));
                        cur.clear(); curIn = inside;
                    }
                    cur.push_back(q);
                }
                (curIn ? in : out).append(py::cast(cur));
            }
            return std::pair{in, out};
        },
        py::arg("path"), py::arg("polygon"));
}

inline void patches_mod_025(auto&& patches) {
    patches.def("bbox_artist",
        [](const py::object& artist, const py::object& renderer,
           const py::kwargs& props) {
            // mpl draws a FancyBboxPatch behind the artist's extent —
            // headless: no-op (the artist itself renders the bbox).
        },
        py::arg("artist"), py::arg("renderer"));
}

inline void patches_mod_026(auto&& patches) {
    patches.def("draw_bbox",
        [](const py::object& bbox, const py::object& renderer,
           const std::string& boxstyle, const py::kwargs& kwargs) {
            // Debug aid in mpl — headless no-op.
        },
        py::arg("bbox"), py::arg("renderer"),
        py::arg("boxstyle") = "round");
}

inline void patches_mod_027(py::module_& m, auto&& patches) {
    // mpl BoxStyle family — nested classes under patches.BoxStyle,
    // each instance carrying a parsed BoxStyleSpec usable anywhere a
    // boxstyle string is accepted.
    {
        using K = plot::BoxStyleSpec::Kind;
        py::class_<PyBoxStyle> bs(patches, "BoxStyle");
        // mpl BoxStyle('round', pad=0.3) — factory dispatching on the
        // style name via _style_list; kwargs become ctor params.
        bs.def(py::init([](const std::string& stylename,
                           const py::kwargs& kw) {
            PyBoxStyle b;
            std::string spec = stylename;
            if (kw) {
                for (auto kv : kw) {
                    std::string k =
                        py::str(kv.first).cast<std::string>();
                    spec += std::format(",{}={}", k,
                        py::str(py::reinterpret_borrow<py::object>(
                            kv.second)).cast<std::string>());
                }
            }
            if (auto s = plot::parseBoxStyle(spec)) b.spec = *s;
            else throw py::value_error(
                "Unknown boxstyle: " + stylename);
            return b;
        }), py::arg("stylename"));
        // Registered under private module names (patches.Circle is
        // already the patch ctor) then aliased as BoxStyle attributes.
        auto mk = [&](auto* tag, const char* name,
                      const char* arg2, float arg2def) {
            using T = std::remove_pointer_t<decltype(tag)>;
            py::class_<T, PyBoxStyle> sub(
                m, ("_BoxStyle" + std::string(name)).c_str());
            sub.def(py::init([](float pad, float p2) {
                    T b; b.spec.pad = pad;
                    if (p2 >= 0) {
                        if (b.spec.kind == K::Round ||
                            b.spec.kind == K::Round4)
                            b.spec.roundingSize = p2;
                        else if (b.spec.kind == K::Sawtooth)
                            b.spec.toothSize = p2;
                    }
                    return b;
                }),
                py::arg("pad") = 0.3f, py::arg(arg2) = arg2def);
            return sub;
        };
        bs.attr("Square") = mk((PyBoxStyleT<K::Square>*)nullptr, "Square",
                               "pad", 0.3f);
        bs.attr("Circle") = mk((PyBoxStyleT<K::Circle>*)nullptr, "Circle",
                               "pad", 0.3f);
        bs.attr("Ellipse") = mk((PyBoxStyleT<K::Ellipse>*)nullptr, "Ellipse",
                                "pad", 0.3f);
        bs.attr("LArrow") = mk((PyBoxStyleT<K::LArrow>*)nullptr, "LArrow",
                               "pad", 0.3f);
        bs.attr("RArrow") = mk((PyBoxStyleT<K::RArrow>*)nullptr, "RArrow",
                               "pad", 0.3f);
        bs.attr("DArrow") = mk((PyBoxStyleT<K::DArrow>*)nullptr, "DArrow",
                               "pad", 0.3f);
        bs.attr("Round") = mk((PyBoxStyleT<K::Round>*)nullptr, "Round",
                              "rounding_size", -1.0f);
        bs.attr("Round4") = mk((PyBoxStyleT<K::Round4>*)nullptr, "Round4",
                               "rounding_size", -1.0f);
        bs.attr("Sawtooth") = mk((PyBoxStyleT<K::Sawtooth>*)nullptr,
                                 "Sawtooth", "tooth_size", -1.0f);
        bs.attr("Roundtooth") = mk((PyBoxStyleT<K::Roundtooth>*)nullptr,
                                   "Roundtooth", "tooth_size", -1.0f);
        // mpl: BoxStyle objects render via mutate_size/mutation_aspect
        // — expose the parsed spec for introspection.
        bs.def_property_readonly("pad",
                                 [](const PyBoxStyle& b) {
                                     return b.spec.pad;
                                 });
    }
}

inline void patches_mod_028(py::module_& m, auto&& patches) {
    // mpl ArrowStyle — nested classes; instances carry the style name
    // + params accepted as arrowstyle=.
    {
        py::class_<PyArrowStyle> as(patches, "ArrowStyle");
        // mpl ArrowStyle('-|>', head_length=...) — factory on the
        // stylename via _style_list.
        as.def(py::init([](const std::string& stylename,
                           const py::kwargs& kw) {
            static const std::set<std::string> valid = {
                "-", "<-", "->", "<->", "<|-", "-|>", "<|-|>",
                "]-", "-[", "]-[", "|-|", "]->", "<-[",
                "simple", "fancy", "wedge"};
            if (!valid.contains(stylename))
                throw py::value_error(
                    "Unknown arrowstyle: " + stylename);
            PyArrowStyle s; s.name = stylename;
            if (kw) s.params = kw;
            return s;
        }), py::arg("stylename"));
        static constexpr const char* names[] = {
            "Curve", "CurveA", "CurveB", "CurveAB", "CurveFilledA",
            "CurveFilledB", "CurveFilledAB", "BracketA", "BracketB",
            "BracketAB", "BarAB", "BracketCurve", "CurveBracket",
            "Simple", "Fancy", "Wedge"};
        auto mk = [&](auto* tag, const char* name) {
            using T = std::remove_pointer_t<decltype(tag)>;
            py::class_<T, PyArrowStyle> sub(
                m, ("_ArrowStyle" + std::string(name)).c_str());
            sub.def(py::init([name](const py::kwargs& kw) {
                    T s; s.name = name;
                    if (kw) s.params = kw;
                    return s;
                }));
            return sub;
        };
        as.attr("Curve")   = mk((PyArrowStyleT<0>*)nullptr, names[0]);
        as.attr("CurveA")  = mk((PyArrowStyleT<1>*)nullptr, names[1]);
        as.attr("CurveB")  = mk((PyArrowStyleT<2>*)nullptr, names[2]);
        as.attr("CurveAB") = mk((PyArrowStyleT<3>*)nullptr, names[3]);
        as.attr("CurveFilledA")  = mk((PyArrowStyleT<4>*)nullptr, names[4]);
        as.attr("CurveFilledB")  = mk((PyArrowStyleT<5>*)nullptr, names[5]);
        as.attr("CurveFilledAB") = mk((PyArrowStyleT<6>*)nullptr, names[6]);
        as.attr("BracketA")  = mk((PyArrowStyleT<7>*)nullptr, names[7]);
        as.attr("BracketB")  = mk((PyArrowStyleT<8>*)nullptr, names[8]);
        as.attr("BracketAB") = mk((PyArrowStyleT<9>*)nullptr, names[9]);
        as.attr("BarAB") = mk((PyArrowStyleT<10>*)nullptr, names[10]);
        as.attr("BracketCurve") = mk((PyArrowStyleT<11>*)nullptr, names[11]);
        as.attr("CurveBracket") = mk((PyArrowStyleT<12>*)nullptr, names[12]);
        as.attr("Simple") = mk((PyArrowStyleT<13>*)nullptr, names[13]);
        as.attr("Fancy")  = mk((PyArrowStyleT<14>*)nullptr, names[14]);
        as.attr("Wedge")  = mk((PyArrowStyleT<15>*)nullptr, names[15]);
    }
}

} // namespace vpbind

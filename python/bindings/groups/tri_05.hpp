// tri bindings — generated part 05
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void tri_011(py::module_& m) {
    // ── mpl matplotlib.markers — MarkerStyle + constants ────────────
    {
        auto mk = m.def_submodule("markers");
        py::class_<PyMarkerStyle, std::shared_ptr<PyMarkerStyle>>
            msCls(mk, "MarkerStyle");
        msCls.def(py::init([](const py::object& marker,
                              const py::object& fillstyle,
                              const py::object& transform,
                              const py::object& capstyle,
                              const py::object& joinstyle) {
                 auto ms = std::make_shared<PyMarkerStyle>();
                 markerStyleSet(*ms, marker);
                 if (!fillstyle.is_none()) {
                     auto f = plot::markerFillFromString(
                         fillstyle.cast<std::string>());
                     if (!f)
                         throw std::invalid_argument(std::format(
                             "Unrecognized fillstyle '{}'",
                             fillstyle.cast<std::string>()));
                     ms->fill = *f;
                 }
                 if (!transform.is_none())
                     ms->transform =
                         transform.cast<
                             std::shared_ptr<plot::Affine2D>>();
                 if (!capstyle.is_none())
                     ms->capstyle = capstyle.cast<std::string>();
                 if (!joinstyle.is_none())
                     ms->joinstyle = joinstyle.cast<std::string>();
                 return ms;
             }),
             py::arg("marker"), py::arg("fillstyle") = py::none(),
             py::arg("transform") = py::none(),
             py::arg("capstyle") = py::none(),
             py::arg("joinstyle") = py::none())
            .def("get_marker",
                [](const PyMarkerStyle& ms) { return ms.spec; })
            .def("_set_marker",
                [](PyMarkerStyle& ms, const py::object& marker) {
                    markerStyleSet(ms, marker);
                }, py::arg("marker"))
            .def("set_marker",
                [](PyMarkerStyle& ms, const py::object& marker) {
                    markerStyleSet(ms, marker);
                }, py::arg("marker"))
            .def("get_fillstyle",
                [](const PyMarkerStyle& ms) {
                    switch (ms.fill) {
                    case plot::MarkerFill::Left: return "left";
                    case plot::MarkerFill::Right: return "right";
                    case plot::MarkerFill::Bottom: return "bottom";
                    case plot::MarkerFill::Top: return "top";
                    case plot::MarkerFill::None: return "none";
                    default: return "full";
                    }
                })
            .def("set_fillstyle",
                [](PyMarkerStyle& ms, const std::string& fs) {
                    auto f = plot::markerFillFromString(fs);
                    if (!f)
                        throw std::invalid_argument(std::format(
                            "Unrecognized fillstyle '{}'", fs));
                    ms.fill = *f;
                }, py::arg("fillstyle"))
            .def("is_filled",
                [](const PyMarkerStyle& ms) {
                    // mpl is_filled: _filled && fillstyle != 'none'.
                    return mplMarkerSpec(ms).filled &&
                           ms.fill != plot::MarkerFill::None;
                })
            .def("get_path",
                [](const PyMarkerStyle& ms) {
                    // mpl get_path returns _path untransformed.
                    return mplMarkerSpec(ms).path;
                })
            .def("get_alt_path",
                [](const PyMarkerStyle& ms) {
                    // mpl: _alt_path set for half/unfilled variants of
                    // filled markers; None otherwise.
                    auto spec = mplMarkerSpec(ms);
                    if (spec.altPath)
                        return py::object(py::cast(*spec.altPath));
                    return py::object(py::none());
                })
            .def("get_transform",
                [](const PyMarkerStyle& ms) {
                    auto spec = mplMarkerSpec(ms);
                    return std::make_shared<plot::Affine2D>(
                        spec.transform.concat(*ms.transform));
                })
            .def("get_alt_transform",
                [](const PyMarkerStyle& ms) {
                    // mpl _alt_transform is None for most markers —
                    // get_alt_transform() then raises AttributeError.
                    auto spec = mplMarkerSpec(ms);
                    if (!spec.altTransform)
                        throw py::attribute_error(
                            "'NoneType' object has no attribute "
                            "'frozen'");
                    return std::make_shared<plot::Affine2D>(
                        spec.altTransform->concat(*ms.transform));
                })
            .def("get_user_transform",
                [](const PyMarkerStyle& ms) { return ms.transform; })
            .def("set_user_transform",
                [](PyMarkerStyle& ms,
                   std::shared_ptr<plot::Affine2D> t) {
                    ms.transform = std::move(t);
                }, py::arg("transform"))
            .def("get_capstyle",
                [](const PyMarkerStyle& ms) { return ms.capstyle; })
            .def("set_capstyle",
                [](PyMarkerStyle& ms, const std::string& cs) {
                    static const char* kOk[] = {"butt", "round",
                                                "projecting"};
                    bool ok = std::ranges::any_of(kOk, [&](auto s) {
                        return cs == s;
                    });
                    if (!ok)
                        throw std::invalid_argument(
                            "capstyle must be 'butt', 'round' or "
                            "'projecting'");
                    ms.capstyle = cs;
                }, py::arg("capstyle"))
            .def("get_joinstyle",
                [](const PyMarkerStyle& ms) { return ms.joinstyle; })
            .def("set_joinstyle",
                [](PyMarkerStyle& ms, const std::string& js) {
                    static const char* kOk[] = {"miter", "round",
                                                "bevel"};
                    bool ok = std::ranges::any_of(kOk, [&](auto s) {
                        return js == s;
                    });
                    if (!ok)
                        throw std::invalid_argument(
                            "joinstyle must be 'miter', 'round' or "
                            "'bevel'");
                    ms.joinstyle = js;
                }, py::arg("joinstyle"))
            .def("filled",
                [](const PyMarkerStyle& ms) {
                    auto out = std::make_shared<PyMarkerStyle>(ms);
                    out->fill = plot::MarkerFill::Full;
                    return out;
                })
            .def("rotated",
                [](const PyMarkerStyle& ms,
                   const py::object& deg, const py::object& rad) {
                    auto out = std::make_shared<PyMarkerStyle>(ms);
                    float angle = !deg.is_none()
                        ? deg.cast<float>()
                        : (!rad.is_none()
                               ? rad.cast<float>() *
                                     (180.0f / 3.14159265358979f)
                               : 0.0f);
                    out->transform = std::make_shared<plot::Affine2D>(
                        ms.transform->concat(
                            plot::Affine2D::rotateDeg(angle)));
                    return out;
                },
                py::kw_only(), py::arg("deg") = py::none(),
                py::arg("rad") = py::none())
            .def("scaled",
                [](const PyMarkerStyle& ms, float sx,
                   const py::object& sy) {
                    auto out = std::make_shared<PyMarkerStyle>(ms);
                    float y = sy.is_none() ? sx : sy.cast<float>();
                    out->transform = std::make_shared<plot::Affine2D>(
                        ms.transform->concat(
                            plot::Affine2D::scale(sx, y)));
                    return out;
                },
                py::arg("sx"), py::arg("sy") = py::none())
            .def("transformed",
                [](const PyMarkerStyle& ms,
                   std::shared_ptr<plot::Affine2D> t) {
                    auto out = std::make_shared<PyMarkerStyle>(ms);
                    out->transform = std::make_shared<plot::Affine2D>(
                        t->concat(*ms.transform));
                    return out;
                }, py::arg("transform"))
            .def("get_snap_threshold",
                [](const PyMarkerStyle& ms) {
                    if (std::isnan(ms.snap))
                        return py::object(py::none());
                    return py::object(py::float_(ms.snap));
                });
        // mpl class-level tables.
        {
            py::dict marks;
            static const std::pair<const char*, const char*> k[] = {
                {".", "point"}, {",", "pixel"}, {"o", "circle"},
                {"v", "triangle_down"}, {"^", "triangle_up"},
                {"<", "triangle_left"}, {">", "triangle_right"},
                {"1", "tri_down"}, {"2", "tri_up"}, {"3", "tri_left"},
                {"4", "tri_right"}, {"8", "octagon"}, {"s", "square"},
                {"p", "pentagon"}, {"*", "star"}, {"h", "hexagon1"},
                {"H", "hexagon2"}, {"+", "plus"}, {"x", "x"},
                {"D", "diamond"}, {"d", "thin_diamond"},
                {"|", "vline"}, {"_", "hline"}, {"P", "plus_filled"},
                {"X", "x_filled"},
                {"None", "nothing"}, {"none", "nothing"},
                {" ", "nothing"}, {"", "nothing"},
            };
            for (auto& [key, name] : k)
                marks[py::str(key)] = py::str(name);
            for (int i = 0; i < 12; ++i) {
                static const char* names[] = {
                    "tickleft", "tickright", "tickup", "tickdown",
                    "caretleft", "caretright", "caretup", "caretdown",
                    "caretleftbase", "caretrightbase",
                    "caretupbase", "caretdownbase"};
                marks[py::int_(i)] = py::str(names[i]);
            }
            msCls.attr("markers") = marks;
            msCls.attr("filled_markers") = py::make_tuple(
                ".", "o", "v", "^", "<", ">", "8", "s", "p", "*",
                "h", "H", "D", "d", "P", "X");
            msCls.attr("fillstyles") = py::make_tuple(
                "full", "left", "right", "bottom", "top", "none");
        }
        // mpl module constants (int marker ids for tick/caret types).
        static const std::pair<const char*, int> kConsts[] = {
            {"TICKLEFT", 0}, {"TICKRIGHT", 1}, {"TICKUP", 2},
            {"TICKDOWN", 3}, {"CARETLEFT", 4}, {"CARETRIGHT", 5},
            {"CARETUP", 6}, {"CARETDOWN", 7}, {"CARETLEFTBASE", 8},
            {"CARETRIGHTBASE", 9}, {"CARETUPBASE", 10},
            {"CARETDOWNBASE", 11},
        };
        for (auto& [name, v] : kConsts) mk.attr(name) = v;
    }
}

} // namespace vpbind

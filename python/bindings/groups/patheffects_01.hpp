// patheffects bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void patheffects_001(py::module_& m) {
    // ── mpl patheffects submodule ────────────────────────────────
    {
        auto pe = m.def_submodule("patheffects");
        py::class_<plot::PathEffect> pefx(pe, "AbstractPathEffect");
        pefx.def(py::init<>());
        // mpl offset arg: None → default (0,0) for Stroke, (2,-2) for
        // shadows; a (x, y) pair in points.
        auto parseOffset = [](const py::object& off,
                              plot::Point2D def) -> plot::Point2D {
            if (off.is_none()) return def;
            auto t = off.cast<py::sequence>();
            if (t.size() != 2)
                throw std::invalid_argument("offset must be (x, y)");
            return {t[0].cast<float>(), t[1].cast<float>()};
        };
        // mpl gc kwargs shared by the effects: linewidth, foreground
        // (alias edgecolor/color), alpha.
        auto gcKw = [&parseOffset](plot::PathEffect& e,
                                   const py::kwargs& kw,
                                   plot::Point2D defOff) {
            for (auto item : kw) {
                std::string k = item.first.cast<std::string>();
                py::object v = py::reinterpret_borrow<py::object>(item.second);
                if (k == "linewidth" || k == "lw")
                    e.lineWidth = v.cast<float>();
                else if (k == "foreground" || k == "edgecolor" ||
                         k == "color")
                    e.foreground = parseColor(v);
                else if (k == "alpha")
                    e.alpha = v.cast<float>();
                else if (k == "offset")
                    e.offset = parseOffset(v, defOff);
                else
                    throw py::type_error(std::format(
                        "unexpected path effect keyword '{}'", k));
            }
        };
        pe.def("Normal", [] {
            plot::PathEffect e;
            e.kind = plot::PathEffect::Kind::Normal;
            return e;
        });
        auto strokeFn = [&parseOffset, &gcKw](const py::object& offset,
                                            const py::kwargs& kw,
                                            bool thenNormal) {
            plot::PathEffect e;
            e.kind = plot::PathEffect::Kind::Stroke;
            e.offset = parseOffset(offset, {0.0f, 0.0f});
            e.thenNormal = thenNormal;
            gcKw(e, kw, {0.0f, 0.0f});
            return e;
        };
        pe.def("Stroke",
                [strokeFn](const py::object& offset, const py::kwargs& kw) {
                    return strokeFn(offset, kw, false);
                },
                py::arg("offset") = py::none());
        pe.def("withStroke",
                [strokeFn](const py::object& offset, const py::kwargs& kw) {
                    return strokeFn(offset, kw, true);
                },
                py::arg("offset") = py::none());
        auto patchShadowFn = [&parseOffset](const py::object& offset,
                                            const py::object& shadow_rgbface,
                                            const py::object& alpha,
                                            float rho,
                                            bool thenNormal) {
            plot::PathEffect e;
            e.kind = plot::PathEffect::Kind::PatchShadow;
            e.offset = parseOffset(offset, {2.0f, -2.0f});
            e.thenNormal = thenNormal;
            if (!shadow_rgbface.is_none())
                e.shadowColor = parseColor(shadow_rgbface);
            if (!alpha.is_none())
                e.shadowAlpha = alpha.cast<float>();
            e.rho = rho;
            return e;
        };
        pe.def("SimplePatchShadow",
                [patchShadowFn](const py::object& offset,
                                const py::object& shadow_rgbface,
                                const py::object& alpha, float rho) {
                    return patchShadowFn(offset, shadow_rgbface, alpha,
                                         rho, false);
                },
                py::arg("offset") = py::none(),
                py::arg("shadow_rgbface") = py::none(),
                py::arg("alpha") = py::none(), py::arg("rho") = 0.3f);
        pe.def("withSimplePatchShadow",
                [patchShadowFn](const py::object& offset,
                                const py::object& shadow_rgbface,
                                const py::object& alpha, float rho) {
                    return patchShadowFn(offset, shadow_rgbface, alpha,
                                         rho, true);
                },
                py::arg("offset") = py::none(),
                py::arg("shadow_rgbface") = py::none(),
                py::arg("alpha") = py::none(), py::arg("rho") = 0.3f);
        auto lineShadowFn = [&parseOffset](const py::object& offset,
                                           const py::object& shadow_color,
                                           const py::object& alpha,
                                           float rho,
                                           bool thenNormal) {
            plot::PathEffect e;
            e.kind = plot::PathEffect::Kind::LineShadow;
            e.offset = parseOffset(offset, {2.0f, -2.0f});
            e.thenNormal = thenNormal;
            // mpl default shadow_color='k'; None → fg × rho.
            if (shadow_color.is_none())
                e.shadowColor.reset();
            else
                e.shadowColor = parseColor(shadow_color);
            if (!alpha.is_none()) e.shadowAlpha = alpha.cast<float>();
            e.rho = rho;
            return e;
        };
        pe.def("SimpleLineShadow",
                [lineShadowFn](const py::object& offset,
                               const py::object& shadow_color,
                               const py::object& alpha, float rho) {
                    return lineShadowFn(offset, shadow_color, alpha,
                                        rho, false);
                },
                py::arg("offset") = py::none(),
                py::arg("shadow_color") = py::str("k"),
                py::arg("alpha") = py::none(), py::arg("rho") = 0.3f);
        pe.def("withSimpleLineShadow",
                [lineShadowFn](const py::object& offset,
                               const py::object& shadow_color,
                               const py::object& alpha, float rho) {
                    return lineShadowFn(offset, shadow_color, alpha,
                                        rho, true);
                },
                py::arg("offset") = py::none(),
                py::arg("shadow_color") = py::str("k"),
                py::arg("alpha") = py::none(), py::arg("rho") = 0.3f);
    }
}

} // namespace vpbind

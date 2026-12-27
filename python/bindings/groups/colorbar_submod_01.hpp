// colorbar_submod bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void colorbar_submod_001(py::module_& m) {
    // ── mpl matplotlib.colorbar ──────────────────────────────────────
    {
        auto cbm = m.def_submodule("colorbar");
        // Colorbar/ColorbarBase attrs are set after the class is
        // registered (the class binding runs later in module init).
        auto normLocOri =
            [](const py::object& location,
               const py::object& orientation)
            -> std::pair<std::string, std::string> {
                // mpl _normalize_location_orientation.
                std::string loc, ori;
                if (!location.is_none())
                    loc = location.cast<std::string>();
                if (!orientation.is_none())
                    ori = orientation.cast<std::string>();
                if (ori.empty())
                    ori = (loc == "bottom" || loc == "top")
                              ? "horizontal" : "vertical";
                if (loc.empty())
                    loc = ori == "horizontal" ? "bottom" : "right";
                if (loc != "right" && loc != "left" &&
                    loc != "bottom" && loc != "top")
                    throw py::value_error(std::format(
                        "'{}' is not a valid location", loc));
                return {loc, ori};
            };
        // mpl make_axes: place a thin cax in the `fraction` slice of
        // the parents' union box, anchored by `anchor`, shrunk by
        // `shrink`.
        auto makeAxesImpl =
            [normLocOri](const py::object& parents,
                         const py::object& location,
                         const py::object& orientation,
                         float fraction, float shrink, float aspect,
                         const py::object& anchor, float pad,
                         const py::kwargs& kw)
            -> std::pair<PyAxes, py::dict> {
                auto [loc, ori] = normLocOri(location, orientation);
                // Union of parents' figure-fraction boxes.
                std::vector<PyAxes> pas;
                if (py::isinstance<PyAxes>(parents))
                    pas.push_back(parents.cast<PyAxes>());
                else
                    for (auto p : parents)
                        pas.push_back(p.cast<PyAxes>());
                if (pas.empty())
                    throw std::invalid_argument(
                        "make_axes: at least one parent axes required");
                auto& f = pas[0].owner;
                auto [Wu, Hu] = figExtentPx(f);
                const float W = float(Wu), H = float(Hu);
                float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
                for (auto& a : pas) {
                    auto r = axesRectPx(a);
                    x0 = std::min(x0, r.x / W);
                    y0 = std::min(y0,
                                  1.0f - (r.y + r.height) / H);
                    x1 = std::max(x1, (r.x + r.width) / W);
                    y1 = std::max(y1, 1.0f - r.y / H);
                }
                float pw = x1 - x0, ph = y1 - y0;
                float anch = 0.5f;
                if (!anchor.is_none()) {
                    if (py::isinstance<py::tuple>(anchor) ||
                        py::isinstance<py::list>(anchor)) {
                        auto t = anchor.cast<std::vector<float>>();
                        anch = t.size() > 1 ? t[1] : t[0];
                    } else anch = anchor.cast<float>();
                }
                // mpl: cax box = `fraction` slice at the location edge,
                // shrunk by `shrink` along the long axis, padded by
                // `pad` on the location side.
                float cx, cy, cw, ch;
                if (ori == "vertical") {
                    cw = fraction * pw;
                    ch = shrink * ph;
                    cy = y0 + (ph - ch) * anch;
                    cx = loc == "left"
                             ? x0 + pad * pw
                             : x1 - cw - pad * pw;
                } else {
                    ch = fraction * ph;
                    cw = shrink * pw;
                    cx = x0 + (pw - cw) * anch;
                    cy = loc == "top"
                             ? y1 - ch - pad * ph
                             : y0 + pad * ph;
                }
                auto* cax = f->addAxesFraction(cx, cy, cw, ch);
                cax->style().colorbar.orientation = ori;
                cax->style().colorbar.aspect = aspect;
                py::dict out(kw);
                out["orientation"] = ori;
                out["location"] = loc;
                return {wrapAxes(f, cax), out};
            };
        cbm.def("make_axes", makeAxesImpl,
                py::arg("parents"), py::arg("location") = py::none(),
                py::arg("orientation") = py::none(),
                py::arg("fraction") = 0.15f, py::arg("shrink") = 1.0f,
                py::arg("aspect") = 20.0f, py::arg("anchor") = py::none(),
                py::arg("pad") = 0.05f,
                "mpl colorbar.make_axes — returns (cax, kwargs).");
        cbm.def("make_axes_gridspec",
                [makeAxesImpl](const py::object& parent,
                               const py::object& location,
                               const py::object& orientation,
                               float fraction, float shrink,
                               float aspect, const py::object& anchor,
                               const py::kwargs& kw) {
                    return makeAxesImpl(
                        py::make_tuple(parent), location, orientation,
                        fraction, shrink, aspect, anchor, 0.05f, kw);
                },
                py::arg("parent"), py::arg("location") = py::none(),
                py::arg("orientation") = "vertical",
                py::arg("fraction") = 0.15f, py::arg("shrink") = 1.0f,
                py::arg("aspect") = 20.0f, py::arg("anchor") = py::none(),
                "mpl colorbar.make_axes_gridspec — returns (cax, kwargs).");
        cbm.def("colorbar_factory",
                [](const py::object& cax, const py::object& mappable,
                   const py::kwargs& kw) {
                    PyAxes a = cax.cast<PyAxes>();
                    auto& cbs = a.ax->style().colorbar;
                    cbs.visible = true;
                    cbs.caxMode = true;
                    if (!mappable.is_none()) {
                        if (py::isinstance<PyScalarMappable>(mappable)) {
                            auto& sm =
                                mappable.cast<PyScalarMappable&>();
                            cbs.cmapPtr = sm.cm;
                            cbs.norm = sm.norm;
                            if (!sm.arr.empty()) {
                                auto [mn, mx] =
                                    std::ranges::minmax(sm.arr);
                                cbs.explicitRange = plot::Range{mn, mx};
                            }
                        } else if (auto* mp = mappableFrom(mappable)) {
                            cbs.mappable = mp;
                        }
                    }
                    a.ax->touch();
                    return py::cast(PyColorbar{a.owner, a.ax, mappable});
                },
                py::arg("cax"), py::arg("mappable"),
                "mpl colorbar.colorbar_factory — Colorbar over a cax.");
        // `vp.colorbar(mappable, ...)` also serves as the plt.colorbar
        // pyplot forward: make the submodule itself callable via a
        // ModuleType __call__ shim.
        py::exec(R"PY(
import types as _vp_cb_types
class _CallableColorbarModule(_vp_cb_types.ModuleType):
    def __call__(self, mappable=None, cax=None, ax=None, **kw):
        import volcanoplot as _vp
        return _vp.gcf().colorbar(mappable, cax=cax, ax=ax, **kw)
del _vp_cb_types
)PY", m.attr("__dict__"));
        cbm.attr("__class__") = m.attr("_CallableColorbarModule");
    }
}

} // namespace vpbind

// misc bindings — generated part 05
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void misc_014(py::module_& m, auto&& mp) {
    mp.def("convex_tris",
           [](py::handle verts, py::handle codes) -> py::object {
        auto va = py::array_t<double,
            py::array::c_style | py::array::forcecast>::ensure(verts);
        if (!va || va.ndim() != 2 || va.shape(1) != 2) return py::none();
        const ssize_t n = va.shape(0);
        if (n < 4 || n > 257) return py::none();
        const double* v = va.data();
        size_t m; // polygon vertex count (without closing point)
        if (!codes.is_none()) {
            auto ca = py::array_t<uint8_t,
                py::array::c_style | py::array::forcecast>::ensure(
                codes);
            if (!ca || ca.size() != n) return py::none();
            const uint8_t* cd = ca.data();
            if (cd[0] != plot::Path::MoveTo ||
                cd[n - 1] != plot::Path::ClosePoly)
                return py::none();
            for (ssize_t i = 1; i < n - 1; ++i)
                if (cd[i] != plot::Path::LineTo) return py::none();
            m = size_t(n) - 1;
        } else {
            if (v[0] != v[2 * (n - 1)] || v[1] != v[2 * (n - 1) + 1])
                return py::none();
            m = size_t(n) - 1;
        }
        if (m < 3) return py::none();
        // Convexity: all non-zero scalar crosses share a sign.
        int sign = 0;
        for (size_t i = 0; i < m; ++i) {
            size_t i1 = (i + 1) % m, i2 = (i + 2) % m;
            double x0 = v[2 * i], y0 = v[2 * i + 1];
            double z = (v[2 * i1] - x0) * (v[2 * i2 + 1] - v[2 * i1 + 1])
                     - (v[2 * i1 + 1] - y0) * (v[2 * i2] - v[2 * i1]);
            if (z != 0.0) {
                int s = z > 0.0 ? 1 : -1;
                if (sign == 0) sign = s;
                else if (s != sign) return py::none();
            }
        }
        py::array_t<double> out({3 * (m - 2), size_t(2)});
        double* o = out.mutable_data();
        for (size_t i = 1; i + 1 < m; ++i) {
            std::memcpy(o, v, 16);
            std::memcpy(o + 2, v + 2 * i, 16);
            std::memcpy(o + 4, v + 2 * i + 2, 16);
            o += 6;
        }
        return py::object(std::move(out));
    },
    py::arg("verts"), py::arg("codes"));
}

inline void misc_015(py::module_& m) {
    auto mp = m.def_submodule("_mpl");
    auto colorOf = [](py::handle c) -> plot::Color {
        if (c.is_none()) return {0, 0, 0, 0};
        auto t = c.cast<py::tuple>();
        plot::Color out{0, 0, 0, 1};
        if (t.size() >= 3) {
            out.r = t[0].cast<float>();
            out.g = t[1].cast<float>();
            out.b = t[2].cast<float>();
        }
        out.a = t.size() >= 4 ? t[3].cast<float>() : 1.0f;
        return out;
    };
    auto rectOf = [](py::handle r)
            -> std::optional<plot::Rect2D> {
        if (r.is_none()) return std::nullopt;
        auto t = r.cast<py::tuple>();
        return plot::Rect2D{t[0].cast<int32_t>(), t[1].cast<int32_t>(),
                            t[2].cast<uint32_t>(), t[3].cast<uint32_t>()};
    };
    auto floatsOf = [](py::handle v) -> std::vector<float> {
        std::vector<float> out;
        if (v.is_none()) return out;
        // Fast path for numpy arrays: one bulk C-side conversion
        // (float64→float32, any layout→contiguous) instead of a
        // per-element Python object cast — matters at 1M+ points.
        if (py::isinstance<py::array>(v)) {
            auto a = py::cast<py::array_t<float,
                py::array::c_style | py::array::forcecast>>(v);
            out.assign(a.data(), a.data() + a.size());
            return out;
        }
        for (auto x : py::cast<py::sequence>(v))
            out.push_back(x.cast<float>());
        return out;
    };
    auto u8sOf = [](py::handle v) -> std::vector<uint8_t> {
        std::vector<uint8_t> out;
        if (v.is_none()) return out;
        if (py::isinstance<py::array>(v)) {
            auto a = py::cast<py::array_t<uint8_t,
                py::array::c_style | py::array::forcecast>>(v);
            out.assign(a.data(), a.data() + a.size());
            return out;
        }
        for (auto x : py::cast<py::sequence>(v))
            out.push_back(x.cast<uint8_t>());
        return out;
    };
    auto ringOf = [floatsOf](py::handle r)
            -> std::vector<plot::Point2D> {
        std::vector<plot::Point2D> out;
        if (r.is_none()) return out;
        auto flat = floatsOf(r);
        out.reserve(flat.size() / 2);
        for (size_t i = 0; i + 1 < flat.size(); i += 2)
            out.push_back({flat[i], flat[i + 1]});
        return out;
    };
    auto joinOf = [](const std::string& s) {
        return plot::joinStyleFromString(s).value_or(
            plot::JoinStyle::Round);
    };
    auto capOf = [](const std::string& s) {
        return plot::capStyleFromString(s).value_or(
            plot::CapStyle::Butt);
    };
    auto cls_misc_2 = py::class_<render::MplCanvas>(mp, "Canvas");
    misc_011(capOf, cls_misc_2, colorOf, floatsOf, joinOf, m, rectOf, ringOf, u8sOf);
    misc_012(mp);
    misc_013(mp);
    misc_014(m, mp);
}

inline void misc_016(py::module_& plt) {
    plt.def("ginput",
            [](int, const py::object&, bool, const py::object&) {
                // Headless: no pointer device — return no clicks
                // (mpl blocks until n clicks or timeout).
                return py::list();
            },
            py::arg("n") = 1, py::arg("timeout") = py::float_(30.0),
            py::arg("show_clicks") = true,
            py::arg("mouse_add") = py::none());
}

inline void misc_017(py::module_& plt) {
    plt.def("subplot_tool",
            [plt](const py::object& fig) -> py::object {
                // mpl: no target → operate on gcf().
                py::object f = fig.is_none()
                    ? py::cast(gcf()) : fig;
                // plt.widgets is the copied vp.widgets submodule.
                return plt.attr("widgets").attr("SubplotTool")(f);
            },
            py::arg("targetfig") = py::none());
}

inline void misc_018(py::module_& plt) {
    plt.def("get_plot_commands",
            [plt] {
                // mpl inspects its module and returns the pyplot
                // command names — filter our own dir() the same way.
                py::list out;
                py::object isbuiltin = py::module_::import("inspect")
                                           .attr("isbuiltin");
                for (py::handle n : plt.attr("__dir__")()) {
                    if (py::cast<std::string>(n).starts_with('_'))
                        continue;
                    if (isbuiltin(py::getattr(plt, n)).cast<bool>())
                        out.append(n);
                }
                return out;
            });
}

inline void misc_019(py::module_& plt) {
    plt.def("set_loglevel",
            [](const std::string&) {
                // mpl selects the logging verbosity; VolcanoPlot has
                // a single log level — accept and ignore.
            },
            py::arg("level"));
}

inline void misc_020(py::module_& m) {
    auto cls_misc_1 = py::class_<PyAxLine>(m, "AxLine");
    // mpl AxLine binding (returned by ax.axline) — matplotlib.lines.
    misc_001(cls_misc_1);
    misc_002(m);
    misc_003(m);
    misc_004(m);
    misc_005(m);
    misc_006(m);
    misc_007(m);
    misc_008(m);
    misc_009(m);
    misc_010(m);
    misc_015(m);
    m.attr("_vp_mpl_backend_source") = py::str(std::string(kMplBackendSource_01) + std::string(kMplBackendSource_02) + std::string(kMplBackendSource_03) + std::string(kMplBackendSource_04) + std::string(kMplBackendSource_05) + std::string(kMplBackendSource_06));
    py::exec(R"PY(
import sys as _vp_mpl_sys
import types as _vp_mpl_types

_vp_mpl_backend_mod = _vp_mpl_types.ModuleType("volcanoplot.mpl_backend")
_vp_mpl_backend_mod.__package__ = "volcanoplot"
_vp_mpl_backend_mod.__dict__["_vmpl"] = _mpl
exec(_vp_mpl_backend_source, _vp_mpl_backend_mod.__dict__)
_vp_mpl_sys.modules["volcanoplot.mpl_backend"] = _vp_mpl_backend_mod
del _vp_mpl_sys, _vp_mpl_types, _vp_mpl_backend_mod
)PY", m.attr("__dict__"));
    py::module_ plt = m.def_submodule("pyplot");
    py::dict md = m.attr("__dict__").cast<py::dict>();
    for (auto kv : md) {
        std::string name = py::str(kv.first).cast<std::string>();
        if (name.starts_with('_') || name == "pyplot") continue;
        plt.attr(name.c_str()) = kv.second;
    }
    // Class aliases mpl exposes through pyplot.
    plt.attr("FigureBase") = m.attr("Figure");
    plt.attr("Subplot") = m.attr("Axes");
    plt.attr("PolarAxes") = m.attr("projections").attr("polar").attr("PolarAxes");
    plt.attr("FigureCanvasBase") = m.attr("Canvas");
    for (const char* n : {"Rectangle", "Circle", "Polygon", "Arrow"})
        plt.attr(n) = m.attr("patches").attr(n);
    plt.attr("Normalize") = m.attr("colors").attr("Normalize");
    plt.attr("Colormap") = m.attr("colors").attr("Colormap");
    plt.attr("rcParamsDefault") = m.attr("rcParams");
    plt.attr("rcParamsOrig") = m.attr("rcParams");
    // mpl pyplot.get is matplotlib.artist.get (our getp).
    plt.attr("get") = m.attr("getp");
    plt.attr("set") = m.attr("setp");
    plt.attr("interactive") = m.attr("isinteractive");
    plt.attr("new_figure_manager") = m.attr("get_current_fig_manager");
    // Backends this build can render: headless raster + vector.
    plt.attr("available_backends") =
        py::make_tuple("agg", "png", "webp", "svg", "pdf", "eps", "pgf");
    misc_016(plt);
    misc_017(plt);
    misc_018(plt);
    misc_019(plt);
    // mpl exposes `matplotlib.pyplot.np` (numpy re-export) when
    // numpy is importable.
    try {
        plt.attr("np") = py::module_::import("numpy");
    } catch (...) {
    }
}

} // namespace vpbind

// scale bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void scale_001(py::module_& m) {
    // ── mpl matplotlib.scale ─────────────────────────────────────────
    // ScaleBase hierarchy + transform classes + the _scale_mapping
    // registry (scale_factory / register_scale / get_scale_names).
    {
        auto sm = m.def_submodule("scale");
        py::class_<PyScale, std::shared_ptr<PyScale>> scls(sm, "ScaleBase");
        scls.def_readonly("name", &PyScale::name)
            .def_readonly("axis", &PyScale::axis)
            .def("get_transform",
                 [](const PyScale& s) { return s.transform(); })
            .def("limit_range_for_scale",
                 [](const PyScale& s, double vmin, double vmax,
                    double minpos) {
                     return s.limitRange(vmin, vmax, minpos);
                 },
                 py::arg("vmin"), py::arg("vmax"), py::arg("minpos"))
            .def("set_default_locators_and_formatters",
                 [](const PyScale& s, const py::object& axis) {
                     s.setDefaults(axis);
                 },
                 py::arg("axis"));
        auto bindScale = [&]<typename T>(const char* cls, auto ctor) {
            py::class_<T, PyScale, std::shared_ptr<T>>(sm, cls)
                .def(py::init(ctor));
        };
        bindScale.template operator()<PyLinearScale>(
            "LinearScale", [](py::object axis) {
                return std::make_shared<PyLinearScale>(std::move(axis));
            });
        auto logScaleCls = py::class_<PyLogScale, PyScale,
                                      std::shared_ptr<PyLogScale>>(
            sm, "LogScale")
            .def(py::init([](py::object axis, float base,
                             py::object subs,
                             const std::string& nonpositive) {
                     return std::make_shared<PyLogScale>(
                         std::move(axis), base, std::move(subs),
                         nonpositive);
                 }),
                 py::arg("axis"), py::kw_only(),
                 py::arg("base") = 10.0f,
                 py::arg("subs") = py::none(),
                 py::arg("nonpositive") = "clip")
            .def_readonly("base", &PyLogScale::base)
            .def_readonly("subs", &PyLogScale::subs)
            .def_readonly("nonpositive", &PyLogScale::nonpositive);
        // mpl: name is a class-level string attribute.
        logScaleCls.attr("name") = "log";
        py::class_<PySymLogScale, PyScale,
                   std::shared_ptr<PySymLogScale>>(
            sm, "SymmetricalLogScale")
            .def(py::init([](py::object axis, float base,
                             float linthresh, py::object subs,
                             float linscale) {
                     return std::make_shared<PySymLogScale>(
                         std::move(axis), base, linthresh,
                         std::move(subs), linscale);
                 }),
                 py::arg("axis"), py::kw_only(),
                 py::arg("base") = 10.0f,
                 py::arg("linthresh") = 2.0f,
                 py::arg("subs") = py::none(),
                 py::arg("linscale") = 1.0f)
            .def_readonly("base", &PySymLogScale::base)
            .def_readonly("linthresh", &PySymLogScale::linthresh)
            .def_readonly("subs", &PySymLogScale::subs)
            .def_readonly("linscale", &PySymLogScale::linscale)
            .attr("name") = "symlog";
        py::class_<PyAsinhScale, PyScale,
                   std::shared_ptr<PyAsinhScale>>(sm, "AsinhScale")
            .def(py::init([](py::object axis, float linearWidth,
                             float base, py::object subs) {
                     return std::make_shared<PyAsinhScale>(
                         std::move(axis), linearWidth, base,
                         std::move(subs));
                 }),
                 py::arg("axis"), py::kw_only(),
                 py::arg("linear_width") = 1.0f,
                 py::arg("base") = 10.0f,
                 py::arg("subs") = py::none())
            .def_readonly("linear_width", &PyAsinhScale::linear_width)
            .attr("name") = "asinh";
        py::class_<PyLogitScale, PyScale,
                   std::shared_ptr<PyLogitScale>>(sm, "LogitScale")
            .def(py::init([](py::object axis,
                             const std::string& nonpositive,
                             const std::string& oneHalf,
                             bool useOverline) {
                     return std::make_shared<PyLogitScale>(
                         std::move(axis), nonpositive, oneHalf,
                         useOverline);
                 }),
                 py::arg("axis"), py::arg("nonpositive") = "mask",
                 py::kw_only(),
                 py::arg("one_half") = "\\frac{1}{2}",
                 py::arg("use_overline") = false)
            .def_readonly("nonpositive", &PyLogitScale::nonpositive)
            .attr("name") = "logit";
        py::class_<PyFuncScale, PyScale,
                   std::shared_ptr<PyFuncScale>>(sm, "FuncScale")
            .def(py::init([](py::object axis, py::object functions) {
                     return std::make_shared<PyFuncScale>(
                         std::move(axis), std::move(functions));
                 }),
                 py::arg("axis"), py::arg("functions"))
            .attr("name") = "function";
        py::class_<PyFuncScaleLog, PyScale,
                   std::shared_ptr<PyFuncScaleLog>>(sm, "FuncScaleLog")
            .def(py::init([](py::object axis, py::object functions,
                             float base) {
                     return std::make_shared<PyFuncScaleLog>(
                         std::move(axis), std::move(functions), base);
                 }),
                 py::arg("axis"), py::arg("functions"),
                 py::arg("base") = 10.0f)
            .def_readonly("base", &PyFuncScaleLog::base)
            .attr("name") = "functionlog";
        sm.attr("LinearScale").attr("name") = "linear";
        sm.attr("ScaleBase").attr("name") = py::none();

        // ── mpl scale transform classes ──────────────────────────────
        auto bindSTransform = [&]<typename T>(
                py::object scope, const char* cls, auto init,
                auto&&... args) {
            py::class_<T, plot::Transform, std::shared_ptr<T>> c(
                scope, cls);
            c.def(py::init(init), args...);
            c.def_property_readonly("input_dims",
                                    [](const T&) { return 1; })
             .def_property_readonly("output_dims",
                                    [](const T&) { return 1; })
             .def_property_readonly("is_separable",
                                    [](const T&) { return true; });
            return c;
        };
        // FuncTransform lives in mpl.scale (1D separable).
        py::class_<PyFuncTransform, plot::Transform,
                   std::shared_ptr<PyFuncTransform>>(sm, "FuncTransform")
            .def(py::init([](py::object fwd, py::object inv) {
                     if (!py::hasattr(fwd, "__call__") ||
                         !py::hasattr(inv, "__call__"))
                         throw py::value_error(
                             "arguments to FuncTransform must be "
                             "functions");
                     return std::make_shared<PyFuncTransform>(
                         std::move(fwd), std::move(inv));
                 }),
                 py::arg("forward"), py::arg("inverse"))
            .def_property_readonly("input_dims",
                                   [](const PyFuncTransform&) {
                                       return 1;
                                   })
            .def_property_readonly("output_dims",
                                   [](const PyFuncTransform&) {
                                       return 1;
                                   })
            .def_property_readonly("is_separable",
                                   [](const PyFuncTransform&) {
                                       return true;
                                   });
        bindSTransform.template operator()<PyLogTransform>(
            sm, "LogTransform",
            [](float base, const std::string& np) {
                return std::make_shared<PyLogTransform>(base, np);
            },
            py::arg("base"), py::arg("nonpositive") = "clip")
            .def_readonly("base", &PyLogTransform::base)
            .def_readonly("nonpositive", &PyLogTransform::nonpositive);
        bindSTransform.template operator()<PyInvLogTransform>(
            sm, "InvertedLogTransform",
            [](float base) {
                return std::make_shared<PyInvLogTransform>(base,
                                                           "clip");
            },
            py::arg("base"))
            .def_readonly("base", &PyInvLogTransform::base);
        bindSTransform.template operator()<PyLog2Transform>(
            sm, "Log2Transform",
            [](const std::string& np) {
                return std::make_shared<PyLog2Transform>(np);
            },
            py::arg("nonpositive") = "clip");
        bindSTransform.template operator()<PyLog10Transform>(
            sm, "Log10Transform",
            [](const std::string& np) {
                return std::make_shared<PyLog10Transform>(np);
            },
            py::arg("nonpositive") = "clip");
        bindSTransform.template operator()<PyNaturalLogTransform>(
            sm, "NaturalLogTransform",
            [](const std::string& np) {
                return std::make_shared<PyNaturalLogTransform>(np);
            },
            py::arg("nonpositive") = "clip");
        bindSTransform.template operator()<PySymLogTransform>(
            sm, "SymmetricalLogTransform",
            [](float base, float lt, float ls) {
                return std::make_shared<PySymLogTransform>(base, lt,
                                                           ls);
            },
            py::arg("base"), py::arg("linthresh"), py::arg("linscale"))
            .def_readonly("base", &PySymLogTransform::base)
            .def_readonly("linthresh", &PySymLogTransform::linthresh)
            .def_readonly("linscale", &PySymLogTransform::linscale);
        bindSTransform.template operator()<PyInvSymLogTransform>(
            sm, "InvertedSymmetricalLogTransform",
            [](float base, float lt, float ls) {
                return std::make_shared<PyInvSymLogTransform>(base, lt,
                                                              ls);
            },
            py::arg("base"), py::arg("linthresh"), py::arg("linscale"))
            .def_readonly("base", &PyInvSymLogTransform::base)
            .def_readonly("linthresh",
                          &PyInvSymLogTransform::linthresh)
            .def_readonly("linscale",
                          &PyInvSymLogTransform::linscale);
        bindSTransform.template operator()<PyAsinhTransform>(
            sm, "AsinhTransform",
            [](float w) { return std::make_shared<PyAsinhTransform>(w); },
            py::arg("linear_width"))
            .def_readonly("linear_width",
                          &PyAsinhTransform::linear_width);
        bindSTransform.template operator()<PyInvAsinhTransform>(
            sm, "InvertedAsinhTransform",
            [](float w) {
                return std::make_shared<PyInvAsinhTransform>(w);
            },
            py::arg("linear_width"))
            .def_readonly("linear_width",
                          &PyInvAsinhTransform::linear_width);
        bindSTransform.template operator()<PyLogitTransform>(
            sm, "LogitTransform",
            [](const std::string& np) {
                return std::make_shared<PyLogitTransform>(np);
            },
            py::arg("nonpositive") = "mask")
            .def_readonly("nonpositive",
                          &PyLogitTransform::nonpositive);
        bindSTransform.template operator()<PyLogisticTransform>(
            sm, "LogisticTransform",
            [](const std::string& np) {
                return std::make_shared<PyLogisticTransform>(np);
            },
            py::arg("nonpositive") = "mask")
            .def_readonly("nonpositive",
                          &PyLogisticTransform::nonpositive);

        // ── Registry (mpl _scale_mapping / scale_factory /
        //    register_scale / get_scale_names) ────────────────────────
        for (const char* n : {"linear", "log", "symlog", "asinh",
                              "logit", "function", "functionlog"}) {
            std::string clsName =
                std::string(n) == "linear"   ? "LinearScale"
                : std::string(n) == "log"    ? "LogScale"
                : std::string(n) == "symlog" ? "SymmetricalLogScale"
                : std::string(n) == "asinh"  ? "AsinhScale"
                : std::string(n) == "logit"  ? "LogitScale"
                : std::string(n) == "function" ? "FuncScale"
                                             : "FuncScaleLog";
            scaleRegistry()[n] = sm.attr(clsName.c_str());
        }
        sm.def("get_scale_names", [] {
            std::vector<std::string> names;
            for (auto& [n, c] : scaleRegistry()) names.push_back(n);
            std::ranges::sort(names);
            return names;
        });
        sm.def("scale_factory",
               [](const std::string& scale, const py::object& axis,
                  const py::kwargs& kw) {
                   auto it = scaleRegistry().find(scale);
                   if (it == scaleRegistry().end())
                       throw py::key_error(std::format(
                           "Unknown scale type '{}'", scale));
                   return kw && kw.size()
                              ? it->second(axis, **kw)
                              : it->second(axis);
               },
               py::arg("scale"), py::arg("axis"));
        sm.def("register_scale", [](const py::object& scaleClass) {
            scaleRegistry()[
                scaleClass.attr("name").cast<std::string>()] =
                scaleClass;
            return scaleClass;
        }, py::arg("scale_class"));
        sm.attr("_scale_mapping") = py::dict(py::cast(scaleRegistry()));
    }
}

} // namespace vpbind

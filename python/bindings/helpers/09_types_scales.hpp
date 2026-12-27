// Helper module: 09_types_scales
#pragma once
#include "08_types_transforms.hpp"
namespace vpbind {
struct PyLogScale : PyScale {
    PyLogScale(py::object ax, float base, py::object subs,
               std::string nonpositive)
        : base(base), subs(std::move(subs)),
          nonpositive(std::move(nonpositive)) {
        name = "log";
        axis = std::move(ax);
        if (base <= 0.0f || base == 1.0f)
            throw py::value_error("The log base cannot be <= 0 or == 1");
        if (this->nonpositive != "mask" && this->nonpositive != "clip")
            throw py::value_error(
                "'nonpositive' must be 'mask' or 'clip'");
    }
    float base;
    py::object subs;
    std::string nonpositive;
    [[nodiscard]] plot::AxisScale axisScale() const override {
        return plot::AxisScale::log(base, nonpositive == "mask");
    }
    [[nodiscard]] plot::TransformPtr transform() const override {
        return std::make_shared<PyLogTransform>(base, nonpositive);
    }
    [[nodiscard]] std::pair<double, double>
    limitRange(double vmin, double vmax, double minpos) const override {
        if (!std::isfinite(minpos)) minpos = 1e-300;
        return {vmin <= 0 ? minpos : vmin, vmax <= 0 ? minpos : vmax};
    }
    void setDefaults(const py::object& axis) const override {
        axis.attr("set_major_locator")(
            std::make_shared<plot::LogLocator>(base));
        axis.attr("set_major_formatter")(
            std::make_shared<plot::LogFormatterSciNotation>(base));
        std::vector<float> s;
        if (!subs.is_none())
            s = subs.cast<std::vector<float>>();
        axis.attr("set_minor_locator")(
            std::make_shared<plot::LogLocator>(base));
        // mpl: LogFormatterSciNotation(labelOnlyBase=subs is not None).
        auto mf = std::make_shared<plot::LogFormatterSciNotation>(base);
        mf->labelOnlyBase = !subs.is_none();
        axis.attr("set_minor_formatter")(mf);
    }
};
struct PyFuncScale : PyScale {
    PyFuncScale(py::object ax, py::object functions) {
        name = "function";
        axis = std::move(ax);
        auto seq = py::cast<py::sequence>(functions);
        if (seq.size() != 2)
            throw py::value_error(
                "'functions' must be a (forward, inverse) pair");
        fwd = py::reinterpret_borrow<py::object>(seq[0]);
        inv = py::reinterpret_borrow<py::object>(seq[1]);
        if (!py::hasattr(fwd, "__call__") || !py::hasattr(inv, "__call__"))
            throw py::value_error(
                "arguments to FuncTransform must be functions");
    }
    py::object fwd, inv;
    [[nodiscard]] plot::AxisScale axisScale() const override {
        return plot::AxisScale::function(pyFnToScalar(fwd),
                                         pyFnToScalar(inv));
    }
    [[nodiscard]] plot::TransformPtr transform() const override {
        return std::make_shared<PyFuncTransform>(fwd, inv);
    }
};
struct PyFuncScaleLog : PyScale {
    PyFuncScaleLog(py::object ax, py::object functions, float base)
        : base(base) {
        name = "functionlog";
        axis = std::move(ax);
        auto seq = py::cast<py::sequence>(functions);
        if (seq.size() != 2)
            throw py::value_error(
                "'functions' must be a (forward, inverse) pair");
        fwd = py::reinterpret_borrow<py::object>(seq[0]);
        inv = py::reinterpret_borrow<py::object>(seq[1]);
        if (base <= 0.0f || base == 1.0f)
            throw py::value_error("The log base cannot be <= 0 or == 1");
    }
    py::object fwd, inv;
    float base;
    [[nodiscard]] plot::AxisScale axisScale() const override {
        return plot::AxisScale::functionlog(pyFnToScalar(fwd),
                                            pyFnToScalar(inv), base);
    }
    [[nodiscard]] plot::TransformPtr transform() const override {
        // mpl: FuncTransform + LogTransform(base).
        return std::make_shared<PyFuncTransform>(fwd, inv)
            ->then(std::make_shared<PyLogTransform>(base, "clip"));
    }
    [[nodiscard]] std::pair<double, double>
    limitRange(double vmin, double vmax, double minpos) const override {
        if (!std::isfinite(minpos)) minpos = 1e-300;
        return {vmin <= 0 ? minpos : vmin, vmax <= 0 ? minpos : vmax};
    }
    void setDefaults(const py::object& axis) const override {
        axis.attr("set_major_locator")(
            std::make_shared<plot::LogLocator>(base));
        axis.attr("set_major_formatter")(
            std::make_shared<plot::LogFormatterSciNotation>(base));
    }
};
struct PySymLogScale : PyScale {
    PySymLogScale(py::object ax, float base, float linthresh,
                  py::object subs, float linscale)
        : base(base), linthresh(linthresh), subs(std::move(subs)),
          linscale(linscale) {
        name = "symlog";
        axis = std::move(ax);
        if (base <= 1.0f)
            throw py::value_error("'base' must be larger than 1");
        if (linthresh <= 0.0f)
            throw py::value_error("'linthresh' must be positive");
        if (linscale <= 0.0f)
            throw py::value_error("'linscale' must be positive");
    }
    float base, linthresh;
    py::object subs;
    float linscale;
    [[nodiscard]] plot::AxisScale axisScale() const override {
        return plot::AxisScale::symlog(linthresh, linscale, base);
    }
    [[nodiscard]] plot::TransformPtr transform() const override {
        return std::make_shared<PySymLogTransform>(base, linthresh,
                                                   linscale);
    }
    void setDefaults(const py::object& axis) const override {
        axis.attr("set_major_locator")(
            std::make_shared<plot::SymmetricalLogLocator>(linthresh,
                                                          base));
        axis.attr("set_major_formatter")(
            std::make_shared<plot::LogFormatterSciNotation>(base));
        axis.attr("set_minor_formatter")(
            std::make_shared<plot::NullFormatter>());
    }
};
struct PyAsinhScale : PyScale {
    PyAsinhScale(py::object ax, float linearWidth, float base,
                 py::object subs)
        : linear_width(linearWidth), base(base), subs(std::move(subs)) {
        name = "asinh";
        axis = std::move(ax);
        if (linearWidth <= 0.0f)
            throw py::value_error(
                "Scale parameter 'linear_width' must be strictly positive");
    }
    float linear_width, base;
    py::object subs;
    [[nodiscard]] plot::AxisScale axisScale() const override {
        return plot::AxisScale::asinh(linear_width);
    }
    [[nodiscard]] plot::TransformPtr transform() const override {
        return std::make_shared<PyAsinhTransform>(linear_width);
    }
    void setDefaults(const py::object& axis) const override {
        axis.attr("set_major_locator")(
            std::make_shared<plot::AsinhLocator>(linear_width));
        if (base > 1.0f)
            axis.attr("set_major_formatter")(
                std::make_shared<plot::LogFormatterSciNotation>(base));
        axis.attr("set_minor_formatter")(
            std::make_shared<plot::NullFormatter>());
    }
};
struct PyLogitScale : PyScale {
    PyLogitScale(py::object ax, std::string nonpositive,
                 std::string oneHalf, bool useOverline)
        : nonpositive(std::move(nonpositive)),
          one_half(std::move(oneHalf)), use_overline(useOverline) {
        name = "logit";
        axis = std::move(ax);
        if (this->nonpositive != "mask" && this->nonpositive != "clip")
            throw py::value_error(
                "'nonpositive' must be 'mask' or 'clip'");
    }
    std::string nonpositive, one_half;
    bool use_overline;
    [[nodiscard]] plot::AxisScale axisScale() const override {
        return plot::AxisScale::logit();
    }
    [[nodiscard]] plot::TransformPtr transform() const override {
        return std::make_shared<PyLogitTransform>(nonpositive);
    }
    [[nodiscard]] std::pair<double, double>
    limitRange(double vmin, double vmax, double minpos) const override {
        if (!std::isfinite(minpos)) minpos = 1e-7;
        return {vmin <= 0 ? minpos : vmin,
                vmax >= 1 ? 1 - minpos : vmax};
    }
    void setDefaults(const py::object& axis) const override {
        axis.attr("set_major_locator")(
            std::make_shared<plot::LogitLocator>());
        axis.attr("set_major_formatter")(
            std::make_shared<plot::LogitFormatter>());
        axis.attr("set_minor_formatter")(
            std::make_shared<plot::LogitFormatter>());
    }
};
/// mpl scale._scale_mapping — name → scale class.
inline std::unordered_map<std::string, py::object>& scaleRegistry() {
    static auto* reg = new std::unordered_map<std::string, py::object>();
    return *reg;
}
/// Resolve a scale name + kwargs (mpl Axis._set_scale value semantics):
/// returns the native AxisScale for builtins, or instantiates a
/// registered ScaleBase subclass.
inline plot::AxisScale scaleFromNameAndKwargs(const std::string& name,
                                       const py::object& axisObj,
                                       const py::kwargs& kw) {
    auto kwf = [&](const char* k, float d) {
        return kw && kw.contains(k) ? kw[k].cast<float>() : d;
    };
    auto kwstr = [&](const char* k, const char* d) {
        return kw && kw.contains(k) ? kw[k].cast<std::string>() : d;
    };
    if (name == "linear") return plot::AxisScale::linear();
    if (name == "log")
        return plot::AxisScale::log(kwf("base", 10.f),
                                    kwstr("nonpositive", "clip") == "mask");
    if (name == "symlog")
        return plot::AxisScale::symlog(kwf("linthresh", 2.f),
                                       kwf("linscale", 1.f),
                                       kwf("base", 10.f));
    if (name == "logit") return plot::AxisScale::logit();
    if (name == "asinh")
        return plot::AxisScale::asinh(kwf("linear_width", 1.f));
    if (name == "mercator") return plot::AxisScale::mercator();
    if (name == "function" || name == "functionlog") {
        if (!kw || !kw.contains("functions"))
            throw py::value_error(std::format(
                "scale '{}' requires a 'functions' (forward, inverse) "
                "pair", name));
        auto seq = py::cast<py::sequence>(kw["functions"]);
        py::object f = py::reinterpret_borrow<py::object>(seq[0]);
        py::object g = py::reinterpret_borrow<py::object>(seq[1]);
        if (name == "function")
            return plot::AxisScale::function(pyFnToScalar(f),
                                             pyFnToScalar(g));
        return plot::AxisScale::functionlog(
            pyFnToScalar(f), pyFnToScalar(g), kwf("base", 10.f));
    }
    // Custom registered scale class.
    auto it = scaleRegistry().find(name);
    if (it == scaleRegistry().end())
        throw py::value_error(
            std::format("Unknown scale type '{}'", name));
    py::object inst =
        kw && kw.size() ? it->second(axisObj, **kw) : it->second(axisObj);
    return inst.cast<PyScale&>().axisScale();
}
inline float scalarUnits(const py::object& obj, PyAxes& a, bool isX);
/// mpl Axes.set_xlim/set_ylim semantics:
///   set_xlim(left, right)         — either side may be None (unchanged)
///   set_xlim((left, right))       — single pair argument
///   set_xlim(left=..., right=...) — keyword form, xmin/xmax aliases
/// mpl returns the (left, right) pair.
inline py::tuple applySetLim(PyAxes& a, bool isX, const py::args& args,
                      const py::kwargs& kw) {
    py::object lo = py::none(), hi = py::none();
    size_t npos = args.size();
    if (npos == 1) {
        auto v = args[0];
        if (py::isinstance<py::sequence>(v) && !py::isinstance<py::str>(v)) {
            auto seq = py::reinterpret_borrow<py::sequence>(v);
            if (py::len(seq) != 2)
                throw py::value_error(
                    "single argument to set_xlim/set_ylim must be a "
                    "(min, max) pair");
            lo = seq[py::int_(0)].cast<py::object>();
            hi = seq[py::int_(1)].cast<py::object>();
        } else {
            lo = v.cast<py::object>();
        }
    } else if (npos == 2) {
        lo = args[0].cast<py::object>();
        hi = args[1].cast<py::object>();
    } else if (npos > 2) {
        throw py::type_error(
            "set_xlim/set_ylim takes at most 2 positional arguments");
    }
    if (kw) {
        const char* loKeys[3] = {isX ? "left" : "bottom",
                                 isX ? "xmin" : "ymin", nullptr};
        const char* hiKeys[3] = {isX ? "right" : "top",
                                 isX ? "xmax" : "ymax", nullptr};
        for (int i = 0; loKeys[i]; ++i)
            if (kw.contains(loKeys[i])) lo = kw[loKeys[i]].cast<py::object>();
        for (int i = 0; hiKeys[i]; ++i)
            if (kw.contains(hiKeys[i])) hi = kw[hiKeys[i]].cast<py::object>();
    }
    // mpl materializes the autoscaled view limits eagerly on every
    // plot() call, so a None side in set_*lim keeps the *autoscaled*
    // value. VolcanoPlot autoscales lazily at draw time — materialize
    // the view first when a side is left None and the axis is still in
    // autoscale mode, otherwise None would freeze the (0, 1) default.
    bool anyNone = lo.is_none() || hi.is_none();
    bool autoAxis = isX ? !a.ax->manualX() : !a.ax->manualY();
    if (anyNone && autoAxis)
        a.ax->autoscaleView(std::nullopt, isX, !isX);
    auto cur = isX ? a.ax->xlim() : a.ax->ylim();
    float loV = cur.min, hiV = cur.max;
    bool loSet = false, hiSet = false;
    // mpl converts units on scalar bounds — datetime/date values use
    // the axis's registered converter (dates → ordinals).
    if (!lo.is_none()) { loV = scalarUnits(lo, a, isX); loSet = true; }
    if (!hi.is_none()) { hiV = scalarUnits(hi, a, isX); hiSet = true; }
    // mpl: passing only one side positionally leaves the other side at
    // its current value — matching cur.min/cur.max defaults above.
    if (loSet || hiSet) {
        if (isX) a.ax->setXlim(loV, hiV);
        else a.ax->setYlim(loV, hiV);
    }
    py::tuple out(2);
    out[0] = loV;
    out[1] = hiV;
    return out;
}
/// mpl Axes.set_xscale/set_yscale: value is a str or ScaleBase.
inline void setAxisScale(PyAxes& a, bool isX, const py::object& value,
                  const py::kwargs& kw) {
    auto set = [&](const plot::AxisScale& s) {
        if (isX) a.ax->setXscale(s);
        else a.ax->setYscale(s);
    };
    if (py::isinstance<PyScale>(value)) {
        set(value.cast<PyScale&>().axisScale());
        return;
    }
    if (!py::isinstance<py::str>(value))
        throw py::type_error("'value' must be a str or ScaleBase");
    py::object axisObj = isX
        ? py::cast(PyAxis{a.owner, a.ax, true})
        : py::cast(PyAxis{a.owner, a.ax, false});
    set(scaleFromNameAndKwargs(value.cast<std::string>(), axisObj, kw));
}
} // namespace vpbind

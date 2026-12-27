// Helper module: 08_types_transforms
#pragma once
#include "07_types_artists.hpp"
namespace vpbind {
/// mpl offsetbox.AnchoredOffsetbox — anchored container. Renders via
/// the axes' anchoredTexts slot when its child flattens to text.
struct PyAnchoredOffsetbox {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    std::string loc;
    float pad = 0.4f, borderpad = 0.5f;
    bool frameon = true;
    py::object child;                  ///< the OffsetBox child
    PyBbox bboxToAnchor{0, 0, 1, 1};   ///< mpl bbox_to_anchor
    bool hasBboxToAnchor = false;
    size_t atIndex = SIZE_MAX;         ///< slot in ax->anchoredTexts()
    py::dict props_;
};
/// mpl offsetbox.AnchoredText — text + frame anchored in the axes.
struct PyAnchoredText {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    size_t index = SIZE_MAX;           ///< slot in ax->anchoredTexts()
    std::string loc;
    py::object txt;                    ///< the TextArea child
    float pad = 0.4f, borderpad = 0.5f;
    bool frameon = true;
    py::dict props_;
    [[nodiscard]] plot::AnchoredText* at() const {
        if (!ax || index >= ax->anchoredTexts().size()) return nullptr;
        return &ax->anchoredTexts()[index];
    }
};
/// mpl_toolkits.axes_grid1.AnchoredSizeBar — scale bar + label.
struct PyAnchoredSizeBar {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    size_t index = SIZE_MAX;           ///< slot in ax->sizeBars()
    plot::SizeBar pending;             ///< config until add_artist
    py::list children;                 ///< [size_bar area, txt area]
    py::dict props_;
    [[nodiscard]] plot::SizeBar* sb() const {
        if (!ax || index >= ax->sizeBars().size()) return nullptr;
        return &ax->sizeBars()[index];
    }
};
// ═══ vp.scale — ScaleBase hierarchy (matplotlib scale.py) ═════════════

/// mpl FuncTransform — a Transform backed by two Python callables.
class PyFuncTransform : public plot::Transform {
public:
    PyFuncTransform(py::object fwd, py::object inv)
        : fwd_(std::move(fwd)), inv_(std::move(inv)) {}
    [[nodiscard]] plot::Point2D apply(plot::Point2D p) const override {
        py::gil_scoped_acquire gil;
        return {fwd_(p.x).cast<float>(), fwd_(p.y).cast<float>()};
    }
    [[nodiscard]] plot::TransformPtr inverted() const override {
        return std::make_shared<PyFuncTransform>(inv_, fwd_);
    }
    [[nodiscard]] plot::TransformPtr clone() const override {
        return std::make_shared<PyFuncTransform>(fwd_, inv_);
    }
    py::object fwd_, inv_;
};
/// Pointwise scalar transform — applies one scalar function to each
/// coordinate (the mpl scale transforms are 1D separable).
class PyScalarTransform : public plot::Transform {
public:
    PyScalarTransform(std::function<float(float)> f,
                      std::function<float(float)> g)
        : f_(std::move(f)), g_(std::move(g)) {}
    [[nodiscard]] plot::Point2D apply(plot::Point2D p) const override {
        return {f_(p.x), f_(p.y)};
    }
    [[nodiscard]] plot::TransformPtr inverted() const override {
        return std::make_shared<PyScalarTransform>(g_, f_);
    }
    [[nodiscard]] plot::TransformPtr clone() const override {
        return std::make_shared<PyScalarTransform>(f_, g_);
    }
    std::function<float(float)> f_, g_;
};
inline std::function<float(float)> logBaseFwd(float b) {
    float lb = std::log(b);
    return [lb](float v) { return std::log(std::max(v, 1e-30f)) / lb; };
}
inline std::function<float(float)> logBaseInv(float b) {
    return [b](float v) { return std::pow(b, v); };
}
// mpl SymmetricalLogTransform / InvertedSymmetricalLogTransform.
inline std::function<float(float)> symLogFwd(float lt, float ls, float b) {
    return [lt, ls, b](float v) {
        float adj = ls / (1.0f - std::pow(b, -1.0f));
        float a = std::fabs(v);
        if (a <= lt) return adj * v;
        return std::copysign(lt * (adj + std::log(a / lt) / std::log(b)), v);
    };
}
inline std::function<float(float)> symLogInv(float lt, float ls, float b) {
    return [lt, ls, b](float v) {
        float adj = ls / (1.0f - std::pow(b, -1.0f));
        float a = std::fabs(v);
        if (a <= lt * adj) return v / adj;
        return std::copysign(lt * std::pow(b, a / lt - adj), v);
    };
}
inline std::function<float(float)> asinhFwdF(float w) {
    return [w](float v) { return w * std::asinh(v / std::max(w, 1e-30f)); };
}
inline std::function<float(float)> asinhInvF(float w) {
    return [w](float v) { return w * std::sinh(v / std::max(w, 1e-30f)); };
}
inline std::function<float(float)> logitFwdF() {
    // mpl LogitTransform is base-10.
    return [](float v) {
        float p = std::clamp(v, 1e-7f, 1.0f - 1e-7f);
        return std::log10(p / (1.0f - p));
    };
}
inline std::function<float(float)> logitInvF() {
    return [](float v) { return 1.0f / (1.0f + std::pow(10.0f, -v)); };
}
struct PyInvLogTransform;
/// mpl scale.LogTransform (base-b log, 1D separable).
struct PyLogTransform : PyScalarTransform {
    PyLogTransform(float base, std::string nonpositive)
        : PyScalarTransform(logBaseFwd(base), logBaseInv(base)),
          base(base), nonpositive(std::move(nonpositive)) {
        if (base <= 0.0f || base == 1.0f)
            throw py::value_error("The log base cannot be <= 0 or == 1");
    }
    float base;
    std::string nonpositive;
    [[nodiscard]] plot::TransformPtr inverted() const override;
    [[nodiscard]] plot::TransformPtr clone() const override {
        return std::make_shared<PyLogTransform>(base, nonpositive);
    }
};
/// mpl scale.InvertedLogTransform.
struct PyInvLogTransform : PyScalarTransform {
    PyInvLogTransform(float base, std::string nonpositive)
        : PyScalarTransform(logBaseInv(base), logBaseFwd(base)),
          base(base), nonpositive(std::move(nonpositive)) {
        if (base <= 0.0f || base == 1.0f)
            throw py::value_error("The log base cannot be <= 0 or == 1");
    }
    float base;
    std::string nonpositive;
    [[nodiscard]] plot::TransformPtr inverted() const override {
        return std::make_shared<PyLogTransform>(base, nonpositive);
    }
    [[nodiscard]] plot::TransformPtr clone() const override {
        return std::make_shared<PyInvLogTransform>(base, nonpositive);
    }
};
inline plot::TransformPtr PyLogTransform::inverted() const {
    return std::make_shared<PyInvLogTransform>(base, nonpositive);
}
/// mpl Log2Transform / Log10Transform / NaturalLogTransform.
struct PyLog2Transform : PyLogTransform {
    explicit PyLog2Transform(std::string np)
        : PyLogTransform(2.0f, std::move(np)) {}
};
struct PyLog10Transform : PyLogTransform {
    explicit PyLog10Transform(std::string np)
        : PyLogTransform(10.0f, std::move(np)) {}
};
struct PyNaturalLogTransform : PyLogTransform {
    explicit PyNaturalLogTransform(std::string np)
        : PyLogTransform(2.71828182845904523536f, std::move(np)) {}
};
struct PyInvSymLogTransform;
/// mpl scale.SymmetricalLogTransform.
struct PySymLogTransform : PyScalarTransform {
    PySymLogTransform(float base, float linthresh, float linscale)
        : PyScalarTransform(symLogFwd(linthresh, linscale, base),
                            symLogInv(linthresh, linscale, base)),
          base(base), linthresh(linthresh), linscale(linscale) {
        if (base <= 1.0f)
            throw py::value_error("'base' must be larger than 1");
        if (linthresh <= 0.0f)
            throw py::value_error("'linthresh' must be positive");
        if (linscale <= 0.0f)
            throw py::value_error("'linscale' must be positive");
    }
    float base, linthresh, linscale;
    [[nodiscard]] plot::TransformPtr inverted() const override;
    [[nodiscard]] plot::TransformPtr clone() const override {
        return std::make_shared<PySymLogTransform>(base, linthresh,
                                                   linscale);
    }
};
/// mpl scale.InvertedSymmetricalLogTransform.
struct PyInvSymLogTransform : PyScalarTransform {
    PyInvSymLogTransform(float base, float linthresh, float linscale)
        : PyScalarTransform(symLogInv(linthresh, linscale, base),
                            symLogFwd(linthresh, linscale, base)),
          base(base), linthresh(linthresh), linscale(linscale) {}
    float base, linthresh, linscale;
    [[nodiscard]] plot::TransformPtr inverted() const override {
        return std::make_shared<PySymLogTransform>(base, linthresh,
                                                   linscale);
    }
    [[nodiscard]] plot::TransformPtr clone() const override {
        return std::make_shared<PyInvSymLogTransform>(base, linthresh,
                                                      linscale);
    }
};
inline plot::TransformPtr PySymLogTransform::inverted() const {
    return std::make_shared<PyInvSymLogTransform>(base, linthresh,
                                                  linscale);
}
struct PyInvAsinhTransform;
/// mpl scale.AsinhTransform.
struct PyAsinhTransform : PyScalarTransform {
    explicit PyAsinhTransform(float linearWidth)
        : PyScalarTransform(asinhFwdF(linearWidth), asinhInvF(linearWidth)),
          linear_width(linearWidth) {
        if (linearWidth <= 0.0f)
            throw py::value_error(
                "Scale parameter 'linear_width' must be strictly positive");
    }
    float linear_width;
    [[nodiscard]] plot::TransformPtr inverted() const override;
    [[nodiscard]] plot::TransformPtr clone() const override {
        return std::make_shared<PyAsinhTransform>(linear_width);
    }
};
/// mpl scale.InvertedAsinhTransform.
struct PyInvAsinhTransform : PyScalarTransform {
    explicit PyInvAsinhTransform(float linearWidth)
        : PyScalarTransform(asinhInvF(linearWidth), asinhFwdF(linearWidth)),
          linear_width(linearWidth) {}
    float linear_width;
    [[nodiscard]] plot::TransformPtr inverted() const override {
        return std::make_shared<PyAsinhTransform>(linear_width);
    }
    [[nodiscard]] plot::TransformPtr clone() const override {
        return std::make_shared<PyInvAsinhTransform>(linear_width);
    }
};
inline plot::TransformPtr PyAsinhTransform::inverted() const {
    return std::make_shared<PyInvAsinhTransform>(linear_width);
}
struct PyLogisticTransform;
/// mpl scale.LogitTransform.
struct PyLogitTransform : PyScalarTransform {
    explicit PyLogitTransform(std::string nonpositive)
        : PyScalarTransform(logitFwdF(), logitInvF()),
          nonpositive(std::move(nonpositive)) {
        if (this->nonpositive != "mask" && this->nonpositive != "clip")
            throw py::value_error(
                "'nonpositive' must be 'mask' or 'clip'");
    }
    std::string nonpositive;
    [[nodiscard]] plot::TransformPtr inverted() const override;
    [[nodiscard]] plot::TransformPtr clone() const override {
        return std::make_shared<PyLogitTransform>(nonpositive);
    }
};
/// mpl scale.LogisticTransform.
struct PyLogisticTransform : PyScalarTransform {
    explicit PyLogisticTransform(std::string nonpositive)
        : PyScalarTransform(logitInvF(), logitFwdF()),
          nonpositive(std::move(nonpositive)) {}
    std::string nonpositive;
    [[nodiscard]] plot::TransformPtr inverted() const override {
        return std::make_shared<PyLogitTransform>(nonpositive);
    }
    [[nodiscard]] plot::TransformPtr clone() const override {
        return std::make_shared<PyLogisticTransform>(nonpositive);
    }
};
inline plot::TransformPtr PyLogitTransform::inverted() const {
    return std::make_shared<PyLogisticTransform>(nonpositive);
}
/// Wrap a Python callable as a scalar function (holds the GIL).
inline std::function<float(float)> pyFnToScalar(py::object f) {
    return [f = std::move(f)](float v) -> float {
        py::gil_scoped_acquire gil;
        return f(v).cast<float>();
    };
}
/// mpl scale.ScaleBase — a named axis-scale recipe. Subclasses produce
/// the native AxisScale plus the mpl Transform object.
struct PyScale {
    std::string name = "scale";
    py::object axis;
    virtual ~PyScale() = default;
    [[nodiscard]] virtual plot::AxisScale axisScale() const {
        return plot::AxisScale::linear();
    }
    [[nodiscard]] virtual plot::TransformPtr transform() const {
        return std::make_shared<plot::IdentityTransform>();
    }
    [[nodiscard]] virtual std::pair<double, double>
    limitRange(double vmin, double vmax, double) const {
        return {vmin, vmax};
    }
    /// mpl set_default_locators_and_formatters(axis).
    virtual void setDefaults(const py::object& axis) const {
        axis.attr("set_major_locator")(
            std::make_shared<plot::AutoLocator>());
        axis.attr("set_major_formatter")(
            std::make_shared<plot::ScalarFormatter>());
        axis.attr("set_minor_formatter")(
            std::make_shared<plot::NullFormatter>());
    }
};
struct PyLinearScale : PyScale {
    explicit PyLinearScale(py::object ax) {
        name = "linear";
        axis = std::move(ax);
    }
};
} // namespace vpbind

// Helper module: 10_limits_projections
#pragma once
#include "09_types_scales.hpp"
namespace vpbind {
// ═══ vp.projections ═══════════════════════════════════════════════════

/// mpl projections.polar.PolarTransform / geo _GeoTransform — wraps the
/// native plot::Projection map as a Transform.
struct PyProjectionTransform : plot::Transform {
    plot::Projection proj;
    bool inv = false;
    [[nodiscard]] plot::Point2D apply(plot::Point2D p) const override {
        return inv ? proj.inverse(p) : proj.forward(p);
    }
    [[nodiscard]] plot::TransformPtr inverted() const override {
        auto t = std::make_shared<PyProjectionTransform>(*this);
        t->inv = !inv;
        return t;
    }
    [[nodiscard]] plot::TransformPtr clone() const override {
        return std::make_shared<PyProjectionTransform>(*this);
    }
};
/// mpl polar.InvertedPolarTransform — distinct type for pybind.
struct PyInvertedPolarTransform : PyProjectionTransform {
    PyInvertedPolarTransform() { inv = true; }
};
/// mpl polar.PolarAffine: scales the unit circle to the r-limit box.
struct PyPolarAffine {};
/// mpl polar.ThetaFormatter — degree labels for radian theta ticks.
struct PyThetaFormatter : plot::Formatter {
    float vmin_ = 0.0f, vmax_ = 1.0f;
    void setViewInterval(float vmin, float vmax) override {
        vmin_ = vmin; vmax_ = vmax;
    }
    [[nodiscard]] std::string format(float v, int) const override {
        // mpl: digits = max(-int(log10(d) - 1.5), 0), d = deg span.
        double d = std::fabs(double(vmax_ - vmin_)) * 180.0 / 3.141592653589793;
        int digits = std::max(-int(std::log10(std::max(d, 1e-30)) - 1.5), 0);
        double deg = double(v) * 180.0 / 3.141592653589793;
        return std::format("{:.{}f}\xc2\xb0", deg, digits);
    }
    // mpl ThetaFormatter.__call__ does not apply fix_minus.
    [[nodiscard]] bool unicodeMinus() const override { return false; }
};
/// mpl polar.ThetaLocator — 45°-spaced radian ticks on a full circle,
/// else delegates to a degree-domain base locator.
struct PyThetaLocator : plot::Locator {
    std::shared_ptr<plot::Locator> base;
    explicit PyThetaLocator(std::shared_ptr<plot::Locator> b = {})
        : base(b ? std::move(b) : std::make_shared<plot::AutoLocator>()) {}
    [[nodiscard]] std::vector<float> tickValues(float vmin,
                                                float vmax) const override {
        constexpr float kPi = 3.14159265358979323846f;
        constexpr float kDeg = 180.0f / kPi;
        if ((vmax - vmin) * kDeg >= 360.0f - 1e-4f) {
            // mpl: deg2rad(min(lim)) + arange(8)*2pi/8.
            std::vector<float> out(8);
            for (int i = 0; i < 8; ++i)
                out[i] = vmin + float(i) * 2.0f * kPi / 8.0f;
            return out;
        }
        auto deg = base->tickValues(vmin * kDeg, vmax * kDeg);
        for (float& t : deg) t /= kDeg;
        return deg;
    }
};
/// mpl polar.RadialLocator — delegates to the base locator, keeping
/// only strictly-positive ticks for full-circle annular views.
struct PyRadialLocator : plot::Locator {
    std::shared_ptr<plot::Locator> base;
    float rorigin = 0.0f;
    explicit PyRadialLocator(std::shared_ptr<plot::Locator> b = {})
        : base(b ? std::move(b) : std::make_shared<plot::AutoLocator>()) {}
    [[nodiscard]] std::vector<float> tickValues(float vmin,
                                                float vmax) const override {
        auto t = base->tickValues(vmin, vmax);
        if (rorigin != 0.0f) {
            std::erase_if(t, [&](float v) { return v <= rorigin; });
        }
        return t;
    }
};
/// Axes subclasses for the projections module. Each carries the mpl
/// `name` class attribute and applies its native Projection at
/// construction time.
struct PyGeoAxes : PyAxes {};
struct PyAitoffAxes : PyGeoAxes {};
struct PyHammerAxes : PyGeoAxes {};
struct PyLambertAxes : PyGeoAxes {};
struct PyMollweideAxes : PyGeoAxes {};
struct PyPolarAxes : PyAxes {};
/// mpl ProjectionRegistry — name → axes-class map. py::object values
/// are deliberately leaked so teardown never decrefs after the
/// interpreter is gone.
struct PyProjectionRegistry {
    using Map = std::map<std::string, py::object>;
    [[nodiscard]] static Map& types() {
        static Map* m = new Map();
        return *m;
    }
};
/// Helper: construct an axes subclass on a figure, mpl signature
/// (fig, rect, ...). `rect` is a 4-seq figure-fraction list or an
/// int subplot code like 221.
template <typename T>
T makeProjAxes(const std::shared_ptr<PyFigure>& f, const py::object& rect,
               const std::string& projection, const py::kwargs& kw) {
    T out;
    plot::Axes* ax = nullptr;
    if (rect.is_none()) {
        ax = f->addAxes();
    } else if (py::isinstance<py::int_>(rect)) {
        int code = rect.cast<int>();
        ax = f->fig().addAxes(uint32_t(code / 100 - 1),
                              uint32_t((code / 10) % 10 - 1));
    } else {
        auto v = rect.cast<std::vector<double>>();
        if (v.size() != 4)
            throw py::value_error("rect must have 4 elements [l,b,w,h]");
        ax = f->addAxesFraction(float(v[0]), float(v[1]),
                                float(v[2]), float(v[3]));
    }
    ax->setProjection(projection);
    out.owner = f;
    out.ax = ax;
    if (projection == "polar" && kw) {
        if (auto o = kw.attr("get")("theta_offset", py::none());
            !o.is_none())
            ax->setThetaOffset(o.cast<float>());
        if (auto o = kw.attr("get")("theta_direction", py::none());
            !o.is_none())
            ax->setThetaDirection(o.cast<int>());
        if (auto o = kw.attr("get")("rlabel_position", py::none());
            !o.is_none())
            ax->setRlabelPosition(o.cast<float>());
    }
    return out;
}
/// mpl projection kwarg resolution: accepts a projection name or a
/// registered projection *class*. Custom classes resolve through the
/// registry / their MRO to the nearest known projection base.
inline std::string projNameFrom(const py::object& proj) {
    if (proj.is_none()) return "";
    static const std::set<std::string> known = {
        "polar", "aitoff", "hammer", "lambert", "mollweide",
        "rectilinear"};
    py::object cls = py::none();
    if (py::isinstance<py::str>(proj)) {
        auto name = proj.cast<std::string>();
        if (known.count(name)) return name;
        auto it = PyProjectionRegistry::types().find(name);
        if (it == PyProjectionRegistry::types().end()) return name;
        cls = it->second;
    } else
        cls = proj;
    // Class object: its own `name` wins if it's a known projection,
    // else inherit the kind from the nearest registered base.
    auto own = py::getattr(cls, "name", py::none());
    if (!own.is_none() &&
        known.count(own.cast<std::string>()))
        return own.cast<std::string>();
    for (auto base : py::list(cls.attr("__mro__"))) {
        auto n = py::getattr(base, "name", py::none());
        if (!n.is_none() && known.count(n.cast<std::string>()))
            return n.cast<std::string>();
    }
    return own.is_none() ? "" : own.cast<std::string>();
}
/// Wrap a PyAxes into the projection-specific subclass object (mpl
/// returns PolarAxes/AitoffAxes/... instances from add_subplot).
inline py::object typedAxes(const PyAxes& a) {
    switch (a.ax->projection().kind) {
    case plot::ProjectionKind::Polar:
        return py::cast(PyPolarAxes{a});
    case plot::ProjectionKind::Aitoff:
        return py::cast(PyAitoffAxes{a});
    case plot::ProjectionKind::Hammer:
        return py::cast(PyHammerAxes{a});
    case plot::ProjectionKind::Lambert:
        return py::cast(PyLambertAxes{a});
    case plot::ProjectionKind::Mollweide:
        return py::cast(PyMollweideAxes{a});
    default:
        return py::cast(a);
    }
}
// ═══ vp.units / vp.category ══════════════════════════════════════════

/// mpl category._mapping — an ordered str→int map, either a live view
/// of an axis's category list or a standalone owned list (UnitData).
struct PyCategoryMap {
    plot::Axes* ax = nullptr;
    bool isX = true;
    std::shared_ptr<PyFigure> keepalive;
    std::shared_ptr<std::vector<std::string>> owned;
    [[nodiscard]] std::vector<std::string>& list() const {
        if (owned) return *owned;
        if (ax)
            return isX ? ax->xCategoriesMut() : ax->yCategoriesMut();
        static std::vector<std::string> empty;
        return empty;
    }
    [[nodiscard]] int indexOf(std::string_view s) const {
        const auto& l = list();
        for (size_t i = 0; i < l.size(); ++i)
            if (l[i] == s) return int(i);
        return -1;
    }
};
/// mpl category.UnitData — str/bytes → int-id mapping. Attached mode
/// (ax != nullptr) views the axis's category list; standalone mode owns
/// the list shared with its _mapping object.
struct PyUnitData {
    mutable std::shared_ptr<std::vector<std::string>> owned;
    plot::Axes* ax = nullptr;
    bool isX = true;
    std::shared_ptr<PyFigure> keepalive;
    [[nodiscard]] std::vector<std::string>& list() const {
        if (ax)
            return isX ? ax->xCategoriesMut() : ax->yCategoriesMut();
        if (!owned)
            owned = std::make_shared<std::vector<std::string>>();
        return *owned;
    }
    [[nodiscard]] PyCategoryMap mapping() const {
        return {ax, isX, keepalive, owned};
    }
    /// mpl UnitData.update: unique values in order, str/bytes only.
    void update(const py::object& data);
};
/// Per-axis units storage (mpl axis.units): [x, y] unit objects.
/// Heap-allocated and never freed — destructing py::object entries
/// after interpreter teardown would segfault.
inline std::unordered_map<plot::Axes*, std::array<py::object, 2>>&
axisUnitsMap() {
    static auto* m =
        new std::unordered_map<plot::Axes*, std::array<py::object, 2>>();
    return *m;
}
inline py::object axisUnits(plot::Axes* ax, bool isX) {
    auto it = axisUnitsMap().find(ax);
    return it == axisUnitsMap().end() ? py::none()
                                      : it->second[isX ? 0 : 1];
}
inline void setAxisUnits(plot::Axes* ax, bool isX, py::object u) {
    axisUnitsMap()[ax][isX ? 0 : 1] = std::move(u);
}
/// mpl category.StrCategoryLocator — a Locator emitting every mapped
/// index, live-read from the UnitData mapping.
struct PyCategoryLocator : plot::Locator {
    PyCategoryMap map;
    [[nodiscard]] std::vector<float> tickValues(float lo,
                                                float hi) const override {
        std::vector<float> out;
        size_t n = map.list().size();
        out.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            float v = float(i);
            if (v >= lo - 1e-6f && v <= hi + 1e-6f) out.push_back(v);
        }
        return out;
    }
};
/// mpl category.StrCategoryFormatter — index → category text.
struct PyCategoryFormatter : plot::Formatter {
    PyCategoryMap map;
    [[nodiscard]] std::string format(float v, int) const override {
        const auto& l = map.list();
        long i = std::lround(v);
        return i >= 0 && size_t(i) < l.size() ? l[size_t(i)] : "";
    }
};
/// mpl units.AxisInfo — bundles axis defaults a converter supplies.
struct PyAxisInfo {
    py::object majloc = py::none(), minloc = py::none();
    py::object majfmt = py::none(), minfmt = py::none();
    py::object label = py::none();
    py::object default_limits = py::none();
};
/// mpl units.ConversionError — a TypeError raised by converters.
struct PyConversionErrorExc : std::runtime_error {
    using std::runtime_error::runtime_error;
};
/// mpl units.ConversionInterface base — subclassed by the bound
/// converters (methods are statics in mpl).
struct PyConversionInterface {
    virtual ~PyConversionInterface() = default;
};
/// mpl units.DecimalConverter.
struct PyDecimalConverter : PyConversionInterface {};
/// mpl category.StrCategoryConverter.
struct PyStrCategoryConverter : PyConversionInterface {};
/// mpl DecimalConverter.convert: float() on scalars/sequences.
inline py::object pyDecimalConvert(const py::object& v) {
    if (py::isinstance<py::sequence>(v) ||
        py::isinstance<py::array>(v)) {
        py::list out;
        for (auto e : v)
            out.append(py::float_(e.cast<double>()));
        return out;
    }
    return py::float_(v.cast<double>());
}
/// mpl dates date2num scalar conversion: datetime/date/float/
/// np.datetime64 → ordinal days since 1970-01-01 UTC. Aware datetimes
/// are normalized to UTC (naive values are read as UTC, like mpl).
inline double pyDateToOrdinal(const py::object& o) {
    if (py::isinstance<py::float_>(o) || py::isinstance<py::int_>(o))
        return o.cast<double>();
    // np.datetime64 scalar → numpy arithmetic (handles every stored
    // unit uniformly; NaT propagates to nan). Static cache: numpy is a
    // hard dependency of the plotting paths, but guard the import so a
    // bare python-datetime-only environment still works.
    static py::object npDt64 = []() -> py::object {
        try {
            return py::module_::import("numpy").attr("datetime64");
        } catch (...) {
            return py::none();
        }
    }();
    if (!npDt64.is_none() && py::isinstance(o, npDt64)) {
        py::object epoch = npDt64("1970-01-01T00:00:00");
        py::object sec = py::module_::import("numpy").attr("timedelta64")(1, "s");
        py::object d = o.attr("__sub__")(epoch);
        double s = d.attr("__truediv__")(sec).cast<double>();
        return s / 86400.0;
    }
    auto mod = py::module_::import("datetime");
    py::object o2 = o;
    if (!py::isinstance(o2, mod.attr("datetime")) &&
        py::isinstance(o2, mod.attr("date")))
        o2 = mod.attr("datetime").attr("combine")(o, mod.attr("time")());
    if (!py::isinstance(o2, mod.attr("datetime")))
        throw py::type_error(
            "date conversion: expected datetime/date/np.datetime64/"
            "float");
    if (!o2.attr("tzinfo").is_none())
        o2 = o2.attr("astimezone")(mod.attr("timezone").attr("utc"))
                 .attr("replace")(py::arg("tzinfo") = py::none());
    py::object epoch = mod.attr("datetime")(1970, 1, 1);
    py::object td = o2.attr("__sub__")(epoch);
    const double S = td.attr("days").cast<int64_t>() * 86400.0 +
                     td.attr("seconds").cast<double>();
    return (S + td.attr("microseconds").cast<double>() / 1e6) / 86400.0;
}
} // namespace vpbind

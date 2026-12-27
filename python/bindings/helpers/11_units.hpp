// Helper module: 11_units
#pragma once
#include "10_limits_projections.hpp"
namespace vpbind {
/// mpl dates.DateConverter.convert — scalars and sequences of
/// datetime/date/np.datetime64/float → ordinal days. datetime64 numpy
/// arrays convert vectorized (NaT → nan); sequences return float lists.
inline py::object pyDateConvert(const py::object& v) {
    if (py::isinstance<py::float_>(v) || py::isinstance<py::int_>(v))
        return v;
    if (py::isinstance<py::array>(v)) {
        auto arr = v.cast<py::array>();
        if (arr.dtype().kind() == 'M') {
            py::module_ np = py::module_::import("numpy");
            py::object epoch = np.attr("datetime64")("1970-01-01T00:00:00");
            py::object sec = np.attr("timedelta64")(1, "s");
            return arr.attr("__sub__")(epoch)
                .attr("__truediv__")(sec)
                .attr("__truediv__")(py::float_(86400.0));
        }
    }
    if (py::isinstance<py::sequence>(v) &&
        !py::isinstance<py::str>(v) && !py::isinstance<py::bytes>(v)) {
        py::list out;
        for (auto item : v)
            out.append(py::float_(
                pyDateToOrdinal(py::reinterpret_borrow<py::object>(item))));
        return out;
    }
    return py::float_(pyDateToOrdinal(v));
}
/// mpl StrCategoryConverter.convert — map str/bytes through the
/// UnitData mapping to float indices.
inline py::object strCategoryConvert(const py::object& value,
                                     const py::object& unit) {
    if (unit.is_none())
        throw py::value_error(
            "Missing category information for StrCategoryConverter; "
            "this might be caused by unintendedly mixing categorical "
            "and numeric data");
    if (!py::isinstance<PyUnitData>(unit))
        throw py::value_error(
            "Provided unit is not valid for a categorical converter, "
            "as it does not have a _mapping attribute.");
    auto& u = unit.cast<PyUnitData&>();
    bool scalar = py::isinstance<py::str>(value) ||
                  py::isinstance<py::bytes>(value);
    u.update(value);
    auto& l = u.list();
    std::unordered_map<std::string_view, int> idx;
    for (size_t i = 0; i < l.size(); ++i) idx[l[i]] = int(i);
    auto mapOne = [&](const py::object& v) -> float {
        std::string s = v.cast<std::string>();
        auto it = idx.find(s);
        return it == idx.end()
                   ? std::numeric_limits<float>::quiet_NaN()
                   : float(it->second);
    };
    if (scalar) return py::float_(mapOne(value));
    py::list out;
    py::sequence seq = py::isinstance<py::array>(value)
        ? value.cast<py::array>().attr("ravel")().cast<py::sequence>()
        : value.cast<py::sequence>();
    for (auto v : seq)
        out.append(py::float_(mapOne(
            py::reinterpret_borrow<py::object>(v))));
    return out;
}
/// mpl units.Registry — dict of type → ConversionInterface instance.
struct PyUnitsRegistry {
    py::dict d;
};
inline PyUnitsRegistry& unitsReg() {
    static auto* r = new PyUnitsRegistry{py::dict()};
    return *r;
}
/// mpl Registry.get_converter: walk type(x).__mro__ for a registered
/// class; for arrays/iterables inspect the first element's type.
inline py::object unitsGetConverter(py::object x) {
    auto& d = unitsReg().d;
    auto lookup = [&d](const py::object& obj) -> py::object {
        for (auto cls : obj.attr("__class__").attr("__mro__"))
            if (d.contains(cls))
                return py::reinterpret_borrow<py::object>(d[cls]);
        return py::none();
    };
    if (py::isinstance<py::array>(x)) {
        auto a = x.cast<py::array>();
        if (a.size() == 0) {
            // Empty array: infer from dtype.type's mro.
            for (auto cls : a.dtype().attr("type").attr("__mro__"))
                if (d.contains(cls))
                    return py::reinterpret_borrow<py::object>(d[cls]);
            return py::none();
        }
        return unitsGetConverter(
            py::reinterpret_borrow<py::object>(
                a.attr("ravel")()[py::int_(0)]));
    }
    py::object c = lookup(x);
    if (!c.is_none()) return c;
    if (!py::isinstance<py::str>(x) && !py::isinstance<py::bytes>(x) &&
        py::hasattr(x, "__iter__") && !py::isinstance<py::dict>(x)) {
        try {
            for (auto e : x) {
                py::object eo = py::reinterpret_borrow<py::object>(e);
                if (!eo.get_type().is(x.get_type()))
                    return unitsGetConverter(eo);
            }
        } catch (...) {
        }
    }
    return py::none();
}
inline void PyUnitData::update(const py::object& data) {
    py::sequence seq;
    if (py::isinstance<py::str>(data) || py::isinstance<py::bytes>(data))
        seq = py::make_tuple(data);
    else if (py::isinstance<py::array>(data))
        seq = data.cast<py::array>().attr("ravel")().cast<py::sequence>();
    else
        seq = data.cast<py::sequence>();
    for (auto item : seq) {
        py::object v = py::reinterpret_borrow<py::object>(item);
        std::string s;
        if (py::isinstance<py::bytes>(v))
            s = v.cast<std::string>();
        else if (py::isinstance<py::str>(v))
            s = v.cast<std::string>();
        else
            throw py::type_error(std::format(
                "'value' must be an instance of (str, bytes), not {}",
                std::string(py::str(v.get_type()))));
        if (ax) {
            // Attached mode: mpl axis.units.update → lookup-or-append,
            // which refreshes the FixedLocator/FixedFormatter.
            if (isX) (void)ax->xCategoryIndex(s);
            else (void)ax->yCategoryIndex(s);
        } else {
            auto& l = list();
            if (std::ranges::find(l, s) == l.end()) l.push_back(s);
        }
    }
}
/// mpl axis.convert_xunits/convert_yunits: run the registered unit
/// converter (if any) on *obj* before numeric conversion.
inline std::vector<float> toFloatsUnits(const py::object& obj, PyAxes& a,
                                 bool isX, bool* isDate = nullptr);
/// Scalar variant of toFloatsUnits for mpl APIs that take scalar
/// bounds (axhspan/axvspan ymin/xmin/...): bare numbers pass through,
/// datetimes and other unit-typed scalars convert via the registry.
inline float scalarUnits(const py::object& obj, PyAxes& a, bool isX) {
    if (py::isinstance<py::float_>(obj) || py::isinstance<py::int_>(obj))
        return obj.cast<float>();
    // Wrap scalars so the sequence-oriented converter path applies;
    // sequences pass through unchanged (first element wins, like mpl's
    // implicit scalar extraction for bounded spans).
    py::object in = obj;
    if (!py::isinstance<py::sequence>(obj) ||
        py::isinstance<py::str>(obj)) {
        py::list wrap;
        wrap.append(obj);
        in = wrap;
    }
    auto v = toFloatsUnits(in, a, isX);
    if (v.empty())
        throw std::invalid_argument("span bound is not a scalar number");
    return v[0];
}
/// mpl AxisInfo application: install locators/formatters/label/limits.
inline void applyAxisInfo(plot::Axes* ax, bool isX, const py::object& info) {
    auto setLoc = [&](const char* attr, bool minor) {
        py::object o = info.attr(attr);
        if (o.is_none()) return;
        try {
            auto loc = py::cast<std::shared_ptr<plot::Locator>>(o);
            if (isX) {
                if (minor) ax->setXMinorLocator(loc);
                else ax->setXLocator(loc);
            } else {
                if (minor) ax->setYMinorLocator(loc);
                else ax->setYLocator(loc);
            }
        } catch (const py::cast_error&) {
        }
    };
    auto setFmt = [&](const char* attr, bool minor) {
        py::object o = info.attr(attr);
        if (o.is_none()) return;
        try {
            auto fmt = py::cast<std::shared_ptr<plot::Formatter>>(o);
            if (isX) {
                if (minor) ax->setXMinorFormatter(fmt);
                else ax->setXFormatter(fmt);
            } else {
                if (minor) ax->setYMinorFormatter(fmt);
                else ax->setYFormatter(fmt);
            }
        } catch (const py::cast_error&) {
        }
    };
    setLoc("majloc", false);
    setLoc("minloc", true);
    setFmt("majfmt", false);
    setFmt("minfmt", true);
    py::object label = info.attr("label");
    // mpl _update_axisinfo guards on truthiness — a converter's empty
    // default label must not clobber an existing axis label.
    if (!label.is_none() && !label.cast<std::string>().empty()) {
        if (isX) ax->style().xAxis.label = label.cast<std::string>();
        else ax->style().yAxis.label = label.cast<std::string>();
    }
    py::object lim = info.attr("default_limits");
    if (!lim.is_none() && ax->plots().empty()) {
        auto [lo, hi] = lim.cast<std::pair<float, float>>();
        if (isX) ax->setXlim(lo, hi);
        else ax->setYlim(lo, hi);
    }
    ax->touch();
}
inline std::vector<float> toFloatsUnits(const py::object& obj, PyAxes& a,
                                 bool isX, bool* isDate) {
    py::object conv = unitsGetConverter(obj);
    if (conv.is_none()) return toFloats(obj, isDate);
    py::object axisObj = py::cast(PyAxis{a.owner, a.ax, isX});
    py::object units = axisUnits(a.ax, isX);
    // mpl Axis.update_units: default_units creates the unit when the
    // axis has none, else updates the existing unit.
    py::object newUnits = conv.attr("default_units")(obj, axisObj);
    if (units.is_none() && !newUnits.is_none()) {
        units = newUnits;
        setAxisUnits(a.ax, isX, units);
    } else if (!units.is_none()) {
        // default_units already updated the existing unit in place.
    }
    py::object info = conv.attr("axisinfo")(units, axisObj);
    if (!info.is_none()) applyAxisInfo(a.ax, isX, info);
    py::object res = conv.attr("convert")(obj, units, axisObj);
    return toFloats(res);
}
// ── mpl matplotlib.animation ─────────────────────────────────────
/// mpl Animation — Python-side state; the frame loop is driven by
/// the render helpers below (no event loop in the headless backend).
/// mappableFrom (defined below) resolves handle → native IPlot.
inline plot::IPlot* mappableFrom(const py::object& o);
/// mpl matplotlib.sankey.Sankey — diagrams over `plot::Sankey`.
struct PySankey {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    py::object axObj = py::none();
    std::unique_ptr<plot::Sankey> sk;
    float scaleKw = 1.0f;
    std::string unit, format;
    float radius = 0.1f, shoulder = 0.03f, offset = 0.15f;
    float head_angle = 100.0f, margin = 0.4f;
    py::dict extra;
    struct AddKw {
        py::dict kwargs;
        float trunklength;
        float rotation;
        int prior;
        std::pair<int, int> connect;
    };
    std::vector<AddKw> kwlist;
};
struct PyAnimation {
    std::shared_ptr<PyFigure> fig;
    py::object frame_seq;
    py::object event_source = py::none();
    py::object props_ = py::dict();
    bool blit = false;
    /// mpl _interval (TimedAnimation), ms between frames.
    int interval = 200;
    int repeat_delay = 0;
    bool repeat = true;
    /// mpl _draw_was_started / bookkeeping.
    bool draw_started = false;
    bool paused = false;
    virtual ~PyAnimation() = default;
};
struct PyTimedAnimation : PyAnimation {};
struct PyArtistAnimation : PyTimedAnimation {
    py::object framedata;      // mpl _framedata: list of artist lists
    py::list drawn_artists;    // mpl _drawn_artists
};
struct PyFuncAnimation : PyTimedAnimation {
    py::object func, init_func = py::none();
    py::tuple args;
    py::object iter_gen;       // mpl _iter_gen
    py::object save_count = py::none();  // mpl _save_count
    py::list save_seq;         // mpl _save_seq
    bool cache_frame_data = true;
};
/// mpl set_visible/set_animated write-through to the native artist
/// (handles resolve via mappableFrom; non-plot artists only touch
/// their props dict).
inline void animSetVisible(const py::object& artist, bool v) {
    if (auto* p = mappableFrom(artist)) { p->visible = v; p->touch(); }
    artist.attr("set_visible")(v);
}
inline void animSetAnimated(const py::object& artist, bool b) {
    if (auto* p = mappableFrom(artist)) p->animated = b;
    artist.attr("set_animated")(b);
}
/// mpl Animation._init_draw for ArtistAnimation — hide every artist
/// participating in any frame.
inline void artistAnimInitDraw(PyArtistAnimation& s) {
    for (auto frame : s.framedata) {
        for (auto a : py::reinterpret_borrow<py::sequence>(frame)) {
            py::object ao = py::reinterpret_borrow<py::object>(a);
            animSetVisible(ao, false);
            animSetAnimated(ao, s.blit);
        }
    }
    s.drawn_artists = py::list();
}
/// mpl ArtistAnimation._pre_draw — hide last frame's artists.
inline void artistAnimPreDraw(PyArtistAnimation& s, bool blit) {
    if (blit) return;  // blit restores the snapshot instead
    for (auto a : s.drawn_artists)
        animSetVisible(py::reinterpret_borrow<py::object>(a), false);
}
/// mpl ArtistAnimation._draw_frame — show this frame's artists.
inline void artistAnimDrawFrame(PyArtistAnimation& s,
                                const py::object& framedata) {
    s.drawn_artists = py::list(framedata);
    for (auto a : s.drawn_artists)
        animSetVisible(py::reinterpret_borrow<py::object>(a), true);
}
/// mpl AbstractMovieWriter — Python-side wrapper around the native
/// encode::MovieWriter (or pure-Python for HTMLWriter).
struct PyMovieWriter {
    std::shared_ptr<PyFigure> fig;
    std::unique_ptr<encode::MovieWriter> w;
    std::string outfile;
    std::string nativeName;      // "", "gif", "ffmpeg", "imagemagick"
    double fps = 5;
    double dpi = 0;
    py::dict metadata;
    py::object codec = py::none(), bitrate = py::none();
    py::object extra_args = py::none();
    py::object frame_format = py::str("rgba");
    /// HTMLWriter: PNG frames accumulate here until finish().
    std::vector<std::vector<uint8_t>> htmlFrames;
    bool isHtml = false;
    uint32_t extW = 0, extH = 0;
    virtual ~PyMovieWriter() = default;
};
/// mpl writer class variants — pybind needs a distinct C++ type per
/// bound class; behavior differs only in ctor/nativeName/isAvailable.
struct PyMovieWriterPipe : PyMovieWriter {};       // MovieWriter
struct PyFileMovieWriter : PyMovieWriterPipe {};   // FileMovieWriter
struct PyPillowWriter : PyMovieWriter {};          // PillowWriter
struct PyFFMpegWriter : PyMovieWriterPipe {};      // FFMpegWriter
} // namespace vpbind

// Helper module: 01_convert
#pragma once
namespace vpbind {
inline plot::Color parseColor(const py::object& c) {
    if (c.is_none()) return plot::Series2D::autoColor();
    // mpl rejects bare scalar colors — grayscale is only valid as a
    // string shorthand ('0.5'). Keep that strictness here.
    if (py::isinstance<py::str>(c)) {
        auto s = c.cast<std::string>();
        // mpl 'none'/'None' → transparent (0,0,0,0).
        auto lower = s;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char ch) { return std::tolower(ch); });
        if (lower == "none") return plot::Color::transparent();
        if (auto p = plot::Color::parse(s)) return *p;
        throw std::invalid_argument("unknown color '" + s + "'");
    }
    if (py::isinstance<py::sequence>(c)) {
        auto seq = c.cast<std::vector<float>>();
        if (seq.size() < 3 || seq.size() > 4)
            throw std::invalid_argument("color tuple must be (r,g,b[,a])");
        // mpl raises for components outside [0,1] and keeps float
        // precision (no u8 quantize).
        for (float v : seq)
            if (v < 0.0f || v > 1.0f)
                throw std::invalid_argument(
                    "RGBA values should be within 0-1 range");
        return plot::Color{seq[0], seq[1], seq[2],
                           seq.size() == 4 ? seq[3] : 1.0f};
    }
    throw std::invalid_argument("color must be a string or (r,g,b[,a])");
}
/// mpl `path_effects` list → vector<PathEffect>. Elements are the
/// `volcanoplot.patheffects.*` objects (bound as AbstractPathEffect).
inline std::vector<plot::PathEffect> toPathEffects(const py::object& v) {
    std::vector<plot::PathEffect> out;
    if (v.is_none()) return out;
    for (auto item : v.cast<py::sequence>())
        out.push_back(item.cast<plot::PathEffect>());
    return out;
}
/// mpl `patches.BoxStyle` instance — a parsed `BoxStyleSpec` usable
/// anywhere a `boxstyle` string is accepted. Subclasses carry their
/// own C++ type so `isinstance(x, BoxStyle.Round)` works.
struct PyBoxStyle {
    plot::BoxStyleSpec spec;
};
template<plot::BoxStyleSpec::Kind K> struct PyBoxStyleT : PyBoxStyle {
    PyBoxStyleT() { spec.kind = K; }
};
/// mpl `patches.ArrowStyle` instance — name + params, accepted as
/// `arrowstyle=` (resolved to the nearest native arrow geometry).
struct PyArrowStyle {
    std::string name;
    py::dict params;
};
template<int I> struct PyArrowStyleT : PyArrowStyle {};
/// mpl `patches.ConnectionStyle` instance — name + params, accepted
/// as `connectionstyle=`.
struct PyConnectionStyle {
    std::string name;
    py::dict params;
};
template<int I> struct PyConnectionStyleT : PyConnectionStyle {};
/// mpl patches.NonIntersectingPathException.
struct PyNonIntersectingPath : std::runtime_error {
    using std::runtime_error::runtime_error;
};
/// mpl `Text.set_bbox` / `bbox=dict(...)` semantics:
///   None → no bbox. dict → FancyBboxPatch with patch defaults
///   (fc='C0', ec='black', lw=1.0pt). `boxstyle` absent → 'square'
///   with pad = 4pt/fontsize (fraction); custom style absent pad →
///   pad = 0.3. `pad` in the dict overrides when the boxstyle string
///   has no explicit pad. `dpi` converts mpl's point units to px.
/// Works on both TextAnnotation and Annotation (identical fields).
template <typename T>
void applyTextBbox(const py::object& bbox, T& t, float dpi) {
    if (bbox.is_none()) {
        t.hasBbox = false;
        t.boxStyle.reset();
        t.bboxFaceColor = plot::Color::transparent();
        t.bboxEdgeColor = plot::Color::transparent();
        t.bboxEdgeWidth = 1.0f;
        return;
    }
    py::dict d = py::cast<py::dict>(bbox);
    t.hasBbox = true;
    // mpl FancyBboxPatch defaults (rcParams patch.*).
    t.bboxFaceColor = plot::Color::fromRgba8(0x1f, 0x77, 0xb4, 0xff);  // C0
    t.bboxEdgeColor = plot::Color::black();
    t.bboxEdgeWidth = 1.0f * dpi / 72.0f;

    std::string bsStr;
    bool bsGiven = false;
    if (d.contains("boxstyle")) {
        bsGiven = true;
        if (py::isinstance<PyBoxStyle>(
                py::reinterpret_borrow<py::object>(d["boxstyle"]))) {
            // BoxStyle instance → apply directly below.
            bsStr.clear();
        } else {
            bsStr = d["boxstyle"].cast<std::string>();
        }
    } else {
        bsStr = "square";
    }
    float pad;
    if (d.contains("pad")) {
        pad = d["pad"].cast<float>();
    } else if (bsGiven) {
        pad = 0.3f;
    } else {
        // mpl: pad = 4pt as a fraction of the fontsize.
        float fontPt = t.fontSize;
        pad = 4.0f / std::max(fontPt, 1e-3f);
    }
    if (bsGiven && bsStr.empty()) {
        // mpl: boxstyle may be a BoxStyle instance.
        t.boxStyle = py::reinterpret_borrow<py::object>(d["boxstyle"])
                         .cast<PyBoxStyle>()
                         .spec;
        if (t.boxStyle->pad == 0.3f && d.contains("pad"))
            t.boxStyle->pad = pad;
    } else {
        if (bsStr.find("pad") == std::string::npos)
            bsStr += std::format(",pad={:.2f}", pad);
        if (auto spec = plot::parseBoxStyle(bsStr)) {
            t.boxStyle = *spec;
        } else {
            // Unknown boxstyle → mpl would raise; fall back to square+pad.
            t.boxStyle = plot::BoxStyleSpec{
                plot::BoxStyleSpec::Kind::Square, pad};
        }
    }

    auto pick = [&](const char* a, const char* b) -> py::object {
        if (d.contains(a)) return py::reinterpret_borrow<py::object>(d[a]);
        if (b && d.contains(b))
            return py::reinterpret_borrow<py::object>(d[b]);
        return py::none();
    };
    // mpl color 'none' → transparent (parseColor only knows names).
    auto colorOrNone = [](const py::object& c) {
        if (py::isinstance<py::str>(c)) {
            auto s = c.cast<std::string>();
            if (s == "none" || s == "None")
                return plot::Color::transparent();
        }
        return parseColor(c);
    };
    if (auto c = pick("facecolor", "fc"); !c.is_none())
        t.bboxFaceColor = colorOrNone(c);
    if (auto c = pick("edgecolor", "ec"); !c.is_none())
        t.bboxEdgeColor = colorOrNone(c);
    if (auto v = pick("linewidth", "lw"); !v.is_none())
        t.bboxEdgeWidth = v.template cast<float>() * dpi / 72.0f;
    if (auto v = pick("alpha", nullptr); !v.is_none()) {
        float al = std::clamp(v.template cast<float>(), 0.0f, 1.0f);
        t.bboxFaceColor.a *= al;
        t.bboxEdgeColor.a *= al;
    }
    if (auto v = pick("mutation_scale", nullptr); !v.is_none())
        t.boxStyle->mutationSize *= v.template cast<float>();
}
/// Convert any array-like (list, tuple, numpy array, pandas Series/Index,
/// xarray DataArray) to a float vector. datetime64/timedelta64 numpy
/// dtypes are converted to days-since-epoch floats (mpl date2num) and
/// `*isDate` is set so the caller can install the date converter.
inline std::vector<float> toFloats(const py::object& obj, bool* isDate = nullptr) {
    if (isDate) *isDate = false;
    if (py::isinstance<py::array>(obj)) {
        auto arr = py::reinterpret_borrow<py::array>(obj);
        char kind = arr.dtype().kind();
        if (kind == 'M' || kind == 'm') {  // datetime64 / timedelta64
            // Normalize to int64 counts of the stored unit, then scale to
            // days. Units: as=1e-18 … D=86400 s.
            static const std::unordered_map<std::string, double> kToDays = {
                {"D", 1.0},  {"h", 1.0/24},  {"m", 1.0/1440},
                {"s", 1.0/86400}, {"ms", 1e-3/86400}, {"us", 1e-6/86400},
                {"ns", 1e-9/86400}, {"ps", 1e-12/86400},
            };
            std::string unit = py::str(arr.dtype()).cast<std::string>();
            // "datetime64[ns]" / "timedelta64[ms]" → unit inside brackets
            auto lb = unit.find('['), rb = unit.find(']');
            std::string u = (lb != std::string::npos && rb != std::string::npos)
                                ? unit.substr(lb + 1, rb - lb - 1)
                                : "s";
            auto it = kToDays.find(u);
            double scale = it != kToDays.end() ? it->second : 1.0 / 86400;
            py::array_t<int64_t> raw =
                arr.attr("view")(py::str("int64")).cast<py::array_t<int64_t>>();
            auto r = raw.unchecked<1>();
            std::vector<float> out(size_t(r.shape(0)));
            for (py::ssize_t i = 0; i < r.shape(0); ++i)
                out[size_t(i)] = float(double(r(i)) * scale);
            if (isDate) *isDate = (kind == 'M');
            return out;
        }
        // Numeric ndarray — forcecast handles int/float dtypes and
        // non-contiguous layouts.
        py::array_t<float, py::array::forcecast | py::array::c_style> f =
            py::array_t<float, py::array::forcecast | py::array::c_style>::ensure(obj);
        if (!f) throw std::invalid_argument("array is not numeric");
        auto r = f.unchecked<1>();
        std::vector<float> out(size_t(r.shape(0)));
        for (py::ssize_t i = 0; i < r.shape(0); ++i) out[size_t(i)] = r(i);
        return out;
    }
    // pandas/xarray expose .values (numpy) — prefer the fast path even
    // when the object itself is also a sequence (DatetimeIndex, Series).
    if (py::hasattr(obj, "values")) {
        py::object vals = obj.attr("values");
        if (py::isinstance<py::array>(vals)) return toFloats(vals, isDate);
    }
    // Buffer-protocol objects (memoryview, array.array, Arrow buffers)
    // — view as an ndarray (zero-copy when the dtype matches, one
    // forcecast copy otherwise) instead of pybind's per-element Python
    // iteration. Recursion lands back in the ndarray branch above.
    if (PyObject_CheckBuffer(obj.ptr()) == 1) {
        try {
            py::array arr = py::array::ensure(
                obj, py::array::c_style | py::array::forcecast);
            if (arr) return toFloats(arr, isDate);
        } catch (...) { /* fall through to the sequence cast */ }
    }
    // Arrow arrays don't expose the buffer protocol directly but carry
    // .buffers() — [validity, values] for primitive types. Whitelist
    // numeric-ish type names so a string/binary array can't be
    // misread as its validity bitmap.
    if (py::hasattr(obj, "buffers") && py::hasattr(obj, "type")) {
        std::string t = py::str(obj.attr("type")).cast<std::string>();
        static const char* kNumeric[] = {
            "int", "uint", "float", "double", "decimal",
            "date", "time", "timestamp", "duration",
        };
        bool numeric = false;
        for (const char* k : kNumeric)
            if (t.find(k) != std::string::npos) { numeric = true; break; }
        if (numeric) {
            try {
                py::object bufsObj = obj.attr("buffers")();
                if (!py::isinstance<py::sequence>(bufsObj))
                    return obj.cast<std::vector<float>>();
                py::sequence bufs =
                    py::reinterpret_borrow<py::sequence>(bufsObj);
                // values buffer is index 1 for primitive arrays
                // (index 0 is the optional validity bitmap)
                py::object vals;
                for (size_t i = bufs.size(); i-- > 0;)
                    if (!bufs[i].is_none() &&
                        PyObject_CheckBuffer(bufs[i].ptr()) == 1) {
                        vals = bufs[i].cast<py::object>();
                        break;
                    }
                if (!vals.is_none()) return toFloats(vals, isDate);
            } catch (...) { /* fall through */ }
        }
    }
    return obj.cast<std::vector<float>>();
}
/// toFloats that also accepts a bare scalar (mpl hlines/vlines y/x).
inline std::vector<float> toFloatList(const py::object& obj) {
    if (py::isinstance<py::float_>(obj) || py::isinstance<py::int_>(obj))
        return {obj.cast<float>()};
    return toFloats(obj);
}
/// Iterable of strings → vector<string> (tick label lists).
inline std::vector<std::string> toStrings(const py::object& obj) {
    return obj.cast<std::vector<std::string>>();
}
/// parseColor + mpl default: None → black (ref-line helpers don't
/// consume the prop cycle in volcano).
inline plot::Color lineColor(const py::object& c, plot::Color fallback) {
    auto col = parseColor(c);
    return col.a > 0 ? col : fallback;
}
/// plot::Color → (r, g, b, a) float tuple (mpl get_color returns a
/// color spec; an RGBA tuple is the unambiguous form).
inline py::tuple colorToPy(const plot::Color& c) {
    return py::make_tuple(c.r, c.g, c.b, c.a);
}
/// MarkerStyle → the mpl one-char spec (get_marker round-trip).
inline std::string markerToSpec(plot::MarkerStyle m) {
    using MS = plot::MarkerStyle;
    switch (m) {
    case MS::Point: return ".";
    case MS::Circle: return "o";
    case MS::Square: return "s";
    case MS::Diamond: return "D";
    case MS::ThinDiamond: return "d";
    case MS::Triangle: return "^";
    case MS::TriDown: return "v";
    case MS::TriLeft: return "<";
    case MS::TriRight: return ">";
    case MS::Tri1: return "1";
    case MS::Tri2: return "2";
    case MS::Tri3: return "3";
    case MS::Tri4: return "4";
    case MS::Plus: return "+";
    case MS::X: return "x";
    case MS::PlusFilled: return "P";
    case MS::XFilled: return "X";
    case MS::Star: return "*";
    case MS::Pentagon: return "p";
    case MS::Hexagon1: return "h";
    case MS::Hexagon2: return "H";
    case MS::Octagon: return "8";
    case MS::VLine: return "|";
    case MS::HLine: return "_";
    default: return "None";
    }
}
/// mpl linestyle string for Line2D.get_linestyle.
inline std::string lineStyleToSpec(plot::LineStyle ls) {
    using LS = plot::LineStyle;
    switch (ls) {
    case LS::Solid: return "-";
    case LS::Dashed: return "--";
    case LS::DashDot: return "-.";
    case LS::Dotted: return ":";
    default: return "None";
    }
}
/// mpl drawstyle string for Line2D.get_drawstyle.
inline std::string drawStyleToSpec(plot::DrawStyle ds) {
    using DS = plot::DrawStyle;
    switch (ds) {
    case DS::StepsPre: return "steps-pre";
    case DS::StepsMid: return "steps-mid";
    case DS::StepsPost: return "steps-post";
    default: return "default";
    }
}
/// mpl scale name for get_xscale/get_yscale.
inline const char* scaleKindName(plot::ScaleKind k) {
    using SK = plot::ScaleKind;
    switch (k) {
    case SK::Linear:   return "linear";
    case SK::Log:      return "log";
    case SK::Symlog:   return "symlog";
    case SK::Logit:    return "logit";
    case SK::Asinh:    return "asinh";
    case SK::Mercator: return "mercator";
    case SK::Function:    return "function";
    case SK::FunctionLog: return "functionlog";
    }
    return "linear";
}
/// mpl fillstyle string.
inline std::string fillStyleToSpec(plot::MarkerFill f) {
    using MF = plot::MarkerFill;
    switch (f) {
    case MF::Full: return "full";
    case MF::Left: return "left";
    case MF::Right: return "right";
    case MF::Bottom: return "bottom";
    case MF::Top: return "top";
    case MF::None: return "none";
    }
    return "full";
}
} // namespace vpbind

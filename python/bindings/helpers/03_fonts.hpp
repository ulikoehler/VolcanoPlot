// Helper module: 03_fonts
#pragma once
#include "02_data_fonts.hpp"
namespace vpbind {
/// mpl set_fontconfig_pattern: 'Fam1,Fam2-12:prop=val:const...'.
/// Keys map to FontProperties setters (slant→style, width→stretch).
inline void applyFontconfigPattern(PyFontProps& p, const std::string& pat) {
    // Top-level ':' splits, honoring escapes.
    auto segs = fcSplit(pat, ':', "\\-,:=_");
    auto setKey = [&](const std::string& k, const std::string& v) {
        if (k == "family" || k == "name") p.family = {v};
        else if (k == "style" || k == "slant") p.style = v;
        else if (k == "variant") p.variant = v;
        else if (k == "weight")
            p.weight = normWeight(py::str(v));
        else if (k == "stretch" || k == "width")
            p.stretch = normStretch(py::str(v));
        else if (k == "size") p.size = normSize(py::str(v));
        else if (k == "file") p.file = v;
    };
    // First segment: families[-sizes].
    if (!segs.empty() && !segs[0].empty()) {
        auto dash = fcSplitOnce(segs[0], '-', "\\-:,");
        // mpl: props['family'] list → set_family(list) keeps only
        // the first (set_fontconfig_pattern calls set_(val[0])).
        auto fams = fcSplit(dash.first, ',', "\\-:,");
        if (!fams.empty() && !fams[0].empty())
            p.family = {fams[0]};
        if (!dash.second.empty()) {
            auto sizes = fcSplit(dash.second, ',', "\\=_:,");
            if (!sizes.empty() && !sizes[0].empty())
                p.size = normSize(py::str(sizes[0]));
        }
    }
    for (size_t i = 1; i < segs.size(); ++i) {
        auto& seg = segs[i];
        if (seg.empty()) continue;
        auto eq = fcSplitOnce(seg, '=', "\\=_:,");
        if (eq.second.empty() && eq.first == seg) {
            // Bare constant word.
            auto low = eq.first;
            std::transform(low.begin(), low.end(), low.begin(),
                           ::tolower);
            if (auto it = fcConstants().find(low);
                it != fcConstants().end())
                setKey(it->second.first, it->second.second);
            else
                throw py::value_error(
                    "Could not parse fontconfig pattern '" + pat + "'");
        } else {
            auto vals = fcSplit(eq.second, ',', "\\=_:,");
            setKey(eq.first, vals.empty() ? "" : vals[0]);
        }
    }
}
/// mpl generate_fontconfig_pattern: 'Fam1,Fam2:k=v:k=v...'.
inline std::string generateFontconfigPattern(const PyFontProps& p) {
    auto escFam = [](std::string s) {  // escape \ - : ,
        std::string o;
        for (char c : s) {
            if (c == '\\' || c == '-' || c == ':' || c == ',') o += '\\';
            o += c;
        }
        return o;
    };
    auto escVal = [](std::string s) {  // escape \ = _ : ,
        std::string o;
        for (char c : s) {
            if (c == '\\' || c == '=' || c == '_' || c == ':' ||
                c == ',')
                o += '\\';
            o += c;
        }
        return o;
    };
    std::string out;
    for (size_t i = 0; i < p.family.size(); ++i) {
        if (i) out += ',';
        out += escFam(p.family[i]);
    }
    auto wstr = py::isinstance<py::str>(p.weight)
                    ? p.weight.cast<std::string>()
                    : std::to_string(p.weight.cast<int>());
    auto sstr = py::isinstance<py::str>(p.stretch)
                    ? p.stretch.cast<std::string>()
                    : std::to_string(p.stretch.cast<int>());
    std::string sizeStr = std::format("{}", p.size);
    if (sizeStr.find('.') == std::string::npos) sizeStr += ".0";
    out += std::format(":style={}:variant={}:weight={}:stretch={}",
                       escVal(p.style), escVal(p.variant),
                       escVal(wstr), escVal(sstr));
    if (!p.file.empty())
        out += std::format(":file={}", escVal(p.file));
    out += std::format(":size={}", escVal(sizeStr));
    return out;
}
/// mpl FontProperties._from_any: FontProperties | PathLike | str
/// (fontconfig pattern) | dict of kwargs.
inline PyFontProps fontPropsFromAny(const py::object& arg) {
    PyFontProps p;
    if (arg.is_none()) return p;
    if (py::isinstance<PyFontProps>(arg))
        return *arg.cast<PyFontProps*>();
    if (py::isinstance<py::str>(arg)) {
        applyFontconfigPattern(p, arg.cast<std::string>());
        return p;
    }
    if (py::isinstance<py::dict>(arg)) {
        auto d = py::reinterpret_borrow<py::dict>(arg);
        if (d.contains("family")) {
            auto f = py::reinterpret_borrow<py::object>(d["family"]);
            if (py::isinstance<py::str>(f))
                p.family = {f.cast<std::string>()};
            else
                p.family = f.cast<std::vector<std::string>>();
        }
        if (d.contains("style"))
            p.style = py::reinterpret_borrow<py::object>(d["style"])
                          .cast<std::string>();
        if (d.contains("variant"))
            p.variant = py::reinterpret_borrow<py::object>(d["variant"])
                            .cast<std::string>();
        if (d.contains("weight"))
            p.weight = normWeight(
                py::reinterpret_borrow<py::object>(d["weight"]));
        if (d.contains("stretch"))
            p.stretch = normStretch(
                py::reinterpret_borrow<py::object>(d["stretch"]));
        if (d.contains("size"))
            p.size = normSize(
                py::reinterpret_borrow<py::object>(d["size"]));
        if (d.contains("fname") || d.contains("file")) {
            auto v = py::reinterpret_borrow<py::object>(
                d.contains("fname") ? d["fname"] : d["file"]);
            if (!v.is_none()) p.file = v.cast<std::string>();
        }
        if (d.contains("math_fontfamily"))
            p.mathFontfamily =
                py::reinterpret_borrow<py::object>(
                    d["math_fontfamily"]).cast<std::string>();
        return p;
    }
    // PathLike.
    if (py::hasattr(arg, "__fspath__")) {
        p.file = arg.attr("__fspath__")().cast<std::string>();
        return p;
    }
    throw py::type_error(
        "fontproperties must be a FontProperties, dict, str, or "
        "path-like");
}
/// mpl font_manager.weight_dict.
inline const std::map<std::string, int>& weightDict() {
    static const std::map<std::string, int> d = {
        {"ultralight", 100}, {"light", 200}, {"normal", 400},
        {"regular", 400}, {"book", 400}, {"medium", 500},
        {"roman", 500}, {"semibold", 600}, {"demibold", 600},
        {"demi", 600}, {"bold", 700}, {"heavy", 800},
        {"extra bold", 800}, {"black", 900}};
    return d;
}
/// mpl font_manager.stretch_dict.
inline const std::map<std::string, int>& stretchDict() {
    static const std::map<std::string, int> d = {
        {"ultra-condensed", 100}, {"extra-condensed", 200},
        {"condensed", 300}, {"semi-condensed", 400}, {"normal", 500},
        {"semi-expanded", 600}, {"semi-extended", 600},
        {"expanded", 700}, {"extended", 700}, {"extra-expanded", 800},
        {"extra-extended", 800}, {"ultra-expanded", 900},
        {"ultra-extended", 900}};
    return d;
}
/// mpl font_scalings × default 10pt.
inline const std::map<std::string, float>& fontScalings() {
    static const std::map<std::string, float> d = {
        {"xx-small", 0.579f}, {"x-small", 0.694f}, {"small", 0.833f},
        {"medium", 1.0f}, {"large", 1.2f}, {"x-large", 1.44f},
        {"xx-large", 1.728f}, {"larger", 1.2f}, {"smaller", 0.833f}};
    return d;
}
/// mpl FontProperties.set_weight: name or int 0-1000 → py object.
inline py::object normWeight(const py::object& w) {
    if (w.is_none()) return py::str("normal");
    if (py::isinstance<py::str>(w)) {
        auto s = w.cast<std::string>();
        if (weightDict().contains(s)) return py::str(s);
        try { return py::int_(std::stoi(s)); } catch (...) {}
        throw py::value_error(
            std::format("weight={} is invalid", s));
    }
    int v = w.cast<int>();
    if (v < 0 || v > 1000)
        throw py::value_error(std::format("weight={} is invalid", v));
    return py::int_(v);
}
inline py::object normStretch(const py::object& s) {
    if (s.is_none()) return py::str("normal");
    if (py::isinstance<py::str>(s)) {
        auto v = s.cast<std::string>();
        if (stretchDict().contains(v)) return py::str(v);
        try { return py::int_(std::stoi(v)); } catch (...) {}
        throw py::value_error(
            std::format("stretch={} is invalid", v));
    }
    int v = s.cast<int>();
    if (v < 0 || v > 1000)
        throw py::value_error(std::format("stretch={} is invalid", v));
    return py::int_(v);
}
/// mpl size: float pt or a font_scalings name (× 10pt default).
inline float normSize(const py::object& s) {
    if (s.is_none()) return 10.0f;
    if (py::isinstance<py::str>(s)) {
        auto v = s.cast<std::string>();
        if (auto it = fontScalings().find(v); it != fontScalings().end())
            return it->second * 10.0f;
        try { return std::stof(v); } catch (...) {}
        throw py::value_error(std::format("Size is invalid: {}", v));
    }
    float v = s.cast<float>();
    return std::max(v, 1.0f);  // mpl clamps to >=1pt
}
/// Convert a PyFontProps to the renderer's FontProperties.
inline plot::FontProperties fontToPlot(const PyFontProps& p) {
    plot::FontProperties f;
    f.family = p.family.empty() ? "DejaVu Sans" : p.family.front();
    f.style = p.style;
    f.variant = p.variant;
    f.stretch = p.stretch.is_none() ? "normal"
                : py::isinstance<py::str>(p.stretch)
                    ? p.stretch.cast<std::string>()
                    : std::to_string(p.stretch.cast<int>());
    if (p.weight.is_none()) f.weight = "normal";
    else if (py::isinstance<py::str>(p.weight))
        f.weight = p.weight.cast<std::string>();
    else {
        int w = p.weight.cast<int>();
        f.weight = w >= 600 ? "bold" : "normal";
    }
    f.size = p.size;
    f.file = p.file;
    return f;
}
inline void applyFontPropertiesArg(plot::FontProperties& f,
                            const py::object& v);
/// mpl shared font kwargs on text-ish calls: fontproperties,
/// fontfamily/family, fontstyle/style, fontvariant/variant,
/// fontweight/weight, fontstretch/stretch, fontsize/size.
inline void applyFontKwargs(plot::FontProperties& f, const py::kwargs& kw) {
    if (!kw) return;
    auto take = [&](std::initializer_list<const char*> names)
        -> py::object {
        for (auto* n : names)
            if (kw.contains(n)) return py::reinterpret_borrow<py::object>(kw[n]);
        return py::none();
    };
    // mpl fontdict= — a dict of font kwargs (applied first; explicit
    // kwargs override it in mpl).
    if (auto v = take({"fontdict"}); !v.is_none() &&
        py::isinstance<py::dict>(v))
        applyFontKwargs(f, py::kwargs(v));
    if (auto v = take({"fontproperties", "font_properties"});
        !v.is_none())
        applyFontPropertiesArg(f, v);
    if (auto v = take({"fontfamily", "family"}); !v.is_none()) {
        if (py::isinstance<py::str>(v))
            f.family = v.cast<std::string>();
        else if (py::isinstance<py::sequence>(v)) {
            auto seq = v.cast<std::vector<std::string>>();
            if (!seq.empty()) f.family = seq.front();
        }
    }
    if (auto v = take({"fontstyle", "style"}); !v.is_none())
        f.style = v.cast<std::string>();
    if (auto v = take({"fontvariant", "variant"}); !v.is_none())
        f.variant = v.cast<std::string>();
    if (auto v = take({"fontweight", "weight"}); !v.is_none()) {
        if (py::isinstance<py::str>(v))
            f.weight = v.cast<std::string>();
        else
            f.weight = v.cast<int>() >= 600 ? "bold" : "normal";
    }
    if (auto v = take({"fontstretch", "stretch"}); !v.is_none())
        f.stretch = py::isinstance<py::str>(v)
                        ? v.cast<std::string>()
                        : std::to_string(v.cast<int>());
    if (auto v = take({"fontsize", "size"}); !v.is_none())
        f.size = normSize(v);
}
/// mpl `fontproperties=` arg: FontProperties, dict of kwargs, a
/// fontconfig pattern string, or a font file path.
inline void applyFontPropertiesArg(plot::FontProperties& f,
                            const py::object& v) {
    PyFontProps tmp;
    auto* fp = &tmp;
    if (py::isinstance<py::dict>(v)) {
        applyFontKwargs(f, py::kwargs(v));
        return;
    }
    if (py::isinstance<py::str>(v)) {
        // mpl _from_any: str → fontconfig pattern. A bare path
        // pointing to a real font file acts as fname.
        auto s = v.cast<std::string>();
        if (s.find(':') == std::string::npos &&
            s.find('=') == std::string::npos &&
            std::filesystem::exists(s)) {
            f.file = s;
            return;
        }
        applyFontconfigPattern(tmp, s);
    } else {
        tmp = fontPropsFromAny(v);
    }
    auto pf = fontToPlot(*fp);
    // Keep the renderer-relevant fields; rotation/halign stay local.
    f.family = pf.family; f.style = pf.style; f.variant = pf.variant;
    f.weight = pf.weight; f.stretch = pf.stretch; f.size = pf.size;
    f.file = pf.file;
}
inline plot::HAlign parseHAlign(const std::string& h);
inline plot::VAlign parseVAlign(const std::string& v);
/// mpl text-ish kwargs beyond fonts (shared by text/annotate/fig.text).
template <typename T>
void applyTextKwargs(T& t, const py::kwargs& kw) {
    if (!kw) return;
    auto take = [&](std::initializer_list<const char*> names)
        -> py::object {
        for (auto* n : names)
            if (kw.contains(n))
                return py::reinterpret_borrow<py::object>(kw[n]);
        return py::none();
    };
    if (auto v = take({"usetex"}); !v.is_none())
        t.usetex = v.template cast<bool>();
    if (auto v = take({"wrap"}); !v.is_none())
        t.wrap = v.template cast<bool>();
    if (auto v = take({"rotation_mode"}); !v.is_none())
        t.rotationMode = v.template cast<std::string>();
    if (auto v = take({"linespacing"}); !v.is_none())
        t.lineSpacing = v.template cast<float>();
    if (auto v = take({"multialignment", "ma"}); !v.is_none())
        t.multiAlign = parseHAlign(v.template cast<std::string>());
    if (auto v = take({"backgroundcolor"}); !v.is_none())
        t.backgroundColor = parseColor(v);
    // mpl horizontalalignment/verticalalignment aliases — these land
    // in kwargs whenever the caller spells them out (the positional
    // ha/va parameters only catch the short forms).
    if (auto v = take({"horizontalalignment", "ha"}); !v.is_none())
        if constexpr (requires { t.halign; })
            t.halign = parseHAlign(v.template cast<std::string>());
    if (auto v = take({"verticalalignment", "va"}); !v.is_none())
        if constexpr (requires { t.valign; })
            t.valign = parseVAlign(v.template cast<std::string>());
}
} // namespace vpbind

// Helper module: 02_data_fonts
#pragma once
#include "01_convert.hpp"
namespace vpbind {
/// 2D array-like → (row-major data, (nrows, ncols)). 1D input → 1×N.
inline std::pair<std::vector<float>, std::pair<uint32_t, uint32_t>>
flat2d(const py::object& obj) {
    if (py::isinstance<py::array>(obj)) {
        auto arr = py::reinterpret_borrow<py::array>(obj);
        if (arr.ndim() == 2) {
            py::array_t<float, py::array::forcecast | py::array::c_style> f =
                py::array_t<float,
                            py::array::forcecast | py::array::c_style>::ensure(
                    obj);
            auto r = f.unchecked<2>();
            uint32_t rows = uint32_t(r.shape(0)), cols = uint32_t(r.shape(1));
            std::vector<float> out(size_t(rows) * cols);
            for (py::ssize_t j = 0; j < r.shape(0); ++j)
                for (py::ssize_t i = 0; i < r.shape(1); ++i)
                    out[size_t(j) * cols + size_t(i)] = r(j, i);
            return {std::move(out), {rows, cols}};
        }
    }
    py::sequence s = obj.cast<py::sequence>();
    if (s.size() > 0 &&
        (py::isinstance<py::sequence>(s[0]) ||
         py::isinstance<py::array>(s[0]))) {
        std::vector<float> out;
        uint32_t cols = 0;
        for (auto row : s) {
            auto rv = toFloats(py::reinterpret_borrow<py::object>(row));
            if (cols == 0) cols = uint32_t(rv.size());
            if (rv.size() != cols)
                throw std::invalid_argument("ragged 2D array");
            out.insert(out.end(), rv.begin(), rv.end());
        }
        return {std::move(out), {uint32_t(s.size()), cols}};
    }
    auto v = toFloats(obj);
    return {std::move(v), {1, uint32_t(v.size())}};
}
/// Sequence of color specs (or None) → Color vector.
inline std::vector<plot::Color> toColors(const py::object& obj,
                                  plot::Color fallback) {
    std::vector<plot::Color> out;
    if (obj.is_none()) return out;
    for (auto c : obj)
        out.push_back(
            lineColor(py::reinterpret_borrow<py::object>(c), fallback));
    return out;
}
/// List-of-lists → rows; flat sequence → single row (mpl accepts both).
inline std::vector<std::vector<float>> toRows(const py::object& obj) {
    py::sequence s = obj.cast<py::sequence>();
    if (s.size() > 0 &&
        (py::isinstance<py::sequence>(s[0]) ||
         py::isinstance<py::array>(s[0]))) {
        std::vector<std::vector<float>> rows;
        for (auto r : s)
            rows.push_back(toFloats(py::reinterpret_borrow<py::object>(r)));
        return rows;
    }
    return {toFloats(obj)};
}
/// Sequence of (i, j, k) index triples → Triangle vector.
inline std::vector<plot::Triangle> toTriangles(const py::object& obj) {
    std::vector<plot::Triangle> out;
    if (obj.is_none()) return out;
    for (auto t : obj) {
        auto tri =
            py::reinterpret_borrow<py::object>(t)
                .cast<std::tuple<uint32_t, uint32_t, uint32_t>>();
        out.push_back({std::get<0>(tri), std::get<1>(tri), std::get<2>(tri)});
    }
    return out;
}
/// FFT window name → config Window enum (shared names across configs).
template <class W>
W windowByName(const std::string& n) {
    if (n == "hamming") return W::Hamming;
    if (n == "blackman" || n == "blackmanharris") return W::Blackman;
    if (n == "rectangular" || n == "none" || n == "boxcar")
        return W::Rectangular;
    return W::Hann;
}
/// Categorical x: true when the input is a sequence of strings.
inline bool isStringSeq(const py::object& obj) {
    if (!py::isinstance<py::sequence>(obj) || py::isinstance<py::str>(obj))
        return false;
    py::sequence seq = py::reinterpret_borrow<py::sequence>(obj);
    if (seq.size() == 0) return false;
    return py::isinstance<py::str>(seq[0]);
}
/// 2D array-like (nested sequence or numpy 2D) → Grid2D.

inline const plot::Colormap& cmapByName(const std::string& name) {
    try { return plot::Colormap::byName(name); }
    catch (...) { return plot::colormaps::viridis(); }
}
// (PyColormap is declared with the other artist handles below; this
// forward-free overload resolution uses py::isinstance at runtime.)
struct PyColormap;
/// mpl cmap arg: a colormap name string, a Colormap object, or None
/// (→ viridis, the mpl image.cmap default).
inline const plot::Colormap& cmapArg(const py::object& o);
// ── mpl font_manager.FontProperties ────────────────────────────────
/// Python-side font spec with mpl's full field set; converts to
/// plot::FontProperties for rendering.
struct PyFontProps {
    std::vector<std::string> family{"sans-serif"};
    std::string style = "normal";
    std::string variant = "normal";
    py::object weight = py::str("normal");   // str name or int 0-1000
    py::object stretch = py::str("normal");  // str name or int 0-1000
    float size = 10.0f;  // points
    std::string file;    // mpl fname
    std::string mathFontfamily = "dejavusans";
};
// mpl FontEntry — one discovered font file.
struct PyFontEntry {
    std::string fname, name, style = "normal",
                variant = "normal", weight = "normal",
                stretch = "normal", size = "scalable";
};
// mpl FontManager — scanned system font list + defaults.
struct PyFontManager {
    std::vector<PyFontEntry> ttflist;
    std::vector<PyFontEntry> afmlist;
    float defaultSize = 10.0f;
    std::string defaultWeight = "normal";
    std::map<std::string, std::string> defaultFamily{
        {"ttf", "DejaVu Sans"}, {"afm", "Helvetica"}};
};
/// The singleton fontManager instance (set during module init).
inline std::shared_ptr<PyFontManager>& theFontManager() {
    static std::shared_ptr<PyFontManager> m;
    return m;
}
/// Scan the usual Linux font directories for TTF/OTF faces.
inline std::vector<PyFontEntry> scanSystemFonts() {
    std::vector<PyFontEntry> out;
    std::vector<std::filesystem::path> dirs = {
        "/usr/share/fonts", "/usr/local/share/fonts",
        std::filesystem::path(
            getenv("HOME") ? getenv("HOME") : ".") / ".fonts",
        std::filesystem::path(
            getenv("HOME") ? getenv("HOME") : ".") /
            ".local/share/fonts"};
    for (const auto& d : dirs) {
        if (!std::filesystem::exists(d)) continue;
        for (auto& e :
             std::filesystem::recursive_directory_iterator(d)) {
            if (!e.is_regular_file()) continue;
            auto ext = e.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(),
                           ::tolower);
            if (ext != ".ttf" && ext != ".otf") continue;
            PyFontEntry fe;
            fe.fname = e.path().string();
            // Read the real name-table metadata like mpl's ft2font.
            auto info = text::fontFileInfo(fe.fname);
            fe.name = info.familyName;
            fe.weight = info.bold ? "bold" : "normal";
            fe.style = info.italic ? "italic" : "normal";
            if (fe.name.empty()) {
                // Fallback: filename heuristic.
                auto stem = e.path().stem().string();
                std::string lower = stem;
                std::transform(lower.begin(), lower.end(),
                               lower.begin(), ::tolower);
                fe.weight =
                    lower.find("bold") != std::string::npos
                        ? "bold" : "normal";
                fe.style = lower.find("italic") != std::string::npos ||
                           lower.find("oblique") != std::string::npos
                               ? "italic" : "normal";
                auto dash = stem.find('-');
                fe.name = dash == std::string::npos
                              ? stem : stem.substr(0, dash);
                std::string nm;
                for (size_t i = 0; i < fe.name.size(); ++i) {
                    if (i > 0 && std::isupper(fe.name[i]) &&
                        !std::isupper(fe.name[i - 1]))
                        nm += ' ';
                    nm += fe.name[i];
                }
                fe.name = nm;
            }
            out.push_back(std::move(fe));
        }
    }
    return out;
}
/// mpl generic-family aliases → resolved names.
inline std::string resolveFontAlias(std::string fam) {
    std::transform(fam.begin(), fam.end(), fam.begin(), ::tolower);
    static const std::map<std::string, std::string> gen = {
        {"sans-serif", "dejavu sans"}, {"sans", "dejavu sans"},
        {"serif", "dejavu serif"},
        {"monospace", "dejavu sans mono"},
        {"mono", "dejavu sans mono"},
        {"cursive", "dejavu sans"}, {"fantasy", "dejavu sans"}};
    if (auto it = gen.find(fam); it != gen.end()) return it->second;
    return fam;
}
/// Normalize a font-family name for comparison: lowercase, no spaces
/// or punctuation ("DejaVu Sans" → "dejavusans").
inline std::string normFontName(std::string s) {
    std::string o;
    for (char c : s)
        if (std::isalnum(static_cast<unsigned char>(c)))
            o += static_cast<char>(std::tolower(
                static_cast<unsigned char>(c)));
    return o;
}
/// mpl FontManager.findfont scoring: family match > style > weight.
/// Returns the best entry, or nullptr if nothing matches.
inline const PyFontEntry* findFontEntry(const PyFontProps& fp) {
    auto& mgr = theFontManager();
    if (!mgr) return nullptr;
    // mpl: fname wins outright when set to a real file.
    if (!fp.file.empty() && std::filesystem::exists(fp.file)) {
        for (auto& e : mgr->ttflist)
            if (e.fname == fp.file) return &e;
        static PyFontEntry fileEntry;
        fileEntry = PyFontEntry{};
        fileEntry.fname = fp.file;
        fileEntry.name =
            std::filesystem::path(fp.file).stem().string();
        return &fileEntry;
    }
    // mpl tries each family in order; take the best-scoring entry
    // across all requested families.
    const PyFontEntry* best = nullptr;
    int bestScore = -1;
    std::string pw = py::isinstance<py::str>(fp.weight)
                         ? fp.weight.cast<std::string>()
                         : (fp.weight.cast<int>() >= 600 ? "bold"
                                                         : "normal");
    for (const auto& fam0 : fp.family) {
        std::string want = normFontName(resolveFontAlias(fam0));
        // Pass 1: exact normalized name equality.
        // Pass 2 (fallback): substring containment.
        for (int pass = 0; pass < 2 && !best; ++pass) {
            for (const auto& e : mgr->ttflist) {
                std::string n = normFontName(e.name);
                bool hit = pass == 0
                               ? n == want
                               : (n.find(want) != std::string::npos ||
                                  want.find(n) != std::string::npos);
                if (!hit) continue;
                int score = 1;
                if (e.style == fp.style ||
                    (fp.style == "italic" && e.style == "oblique") ||
                    (fp.style == "oblique" && e.style == "italic"))
                    score += 2;
                if (e.weight == pw) score += 4;
                if (score > bestScore) { bestScore = score; best = &e; }
            }
        }
        if (best) break;  // mpl uses the first family that matches
    }
    return best;
}
/// mpl findfont fallback: the default face (DejaVu Sans regular).
inline const PyFontEntry* defaultFontEntry() {
    auto& mgr = theFontManager();
    if (!mgr) return nullptr;
    for (const auto& e : mgr->ttflist) {
        if (normFontName(e.name) == "dejavusans" &&
            e.style == "normal" && e.weight == "normal")
            return &e;
    }
    return mgr->ttflist.empty() ? nullptr : &mgr->ttflist.front();
}
inline std::string findFontPath(const PyFontProps& fp, bool fallback) {
    if (auto* e = findFontEntry(fp)) return e->fname;
    if (!fallback)
        throw std::runtime_error("findfont: no matching font");
    if (auto* e = defaultFontEntry()) return e->fname;
    return {};
}
inline py::object normWeight(const py::object& w);
inline py::object normStretch(const py::object& s);
inline float normSize(const py::object& s);
// ── fontconfig pattern parsing (mpl _fontconfig_pattern.py) ──
/// Split `s` on `sep`, honoring `\` escapes; unescapes each part.
inline std::vector<std::string> fcSplit(const std::string& s, char sep,
                                        const std::string& escapable) {
    std::vector<std::string> out;
    std::string cur;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '\\' && i + 1 < s.size() &&
            escapable.find(s[i + 1]) != std::string::npos) {
            cur += s[++i];
            continue;
        }
        if (c == sep) { out.push_back(std::move(cur)); cur.clear(); }
        else cur += c;
    }
    out.push_back(std::move(cur));
    return out;
}
/// Split on the first *unescaped* `sep` (for name=value props).
inline std::pair<std::string, std::string>
fcSplitOnce(const std::string& s, char sep, const std::string& escapable) {
    std::string a, b;
    bool inB = false;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '\\' && i + 1 < s.size() &&
            escapable.find(s[i + 1]) != std::string::npos) {
            (inB ? b : a) += s[++i];
            continue;
        }
        if (c == sep && !inB) { inB = true; continue; }
        (inB ? b : a) += c;
    }
    return {a, b};
}
/// mpl _CONSTANTS: bare property words in a fontconfig pattern.
inline const std::map<std::string,
                      std::pair<std::string, std::string>>&
fcConstants() {
    static const std::map<std::string,
                          std::pair<std::string, std::string>> c = {
        {"thin", {"weight", "light"}},
        {"extralight", {"weight", "light"}},
        {"ultralight", {"weight", "light"}},
        {"light", {"weight", "light"}},
        {"book", {"weight", "book"}},
        {"regular", {"weight", "regular"}},
        {"normal", {"weight", "normal"}},
        {"medium", {"weight", "medium"}},
        {"demibold", {"weight", "demibold"}},
        {"semibold", {"weight", "semibold"}},
        {"bold", {"weight", "bold"}},
        {"extrabold", {"weight", "extra bold"}},
        {"black", {"weight", "black"}},
        {"heavy", {"weight", "heavy"}},
        {"roman", {"slant", "normal"}},
        {"italic", {"slant", "italic"}},
        {"oblique", {"slant", "oblique"}},
        {"ultracondensed", {"width", "ultra-condensed"}},
        {"extracondensed", {"width", "extra-condensed"}},
        {"condensed", {"width", "condensed"}},
        {"semicondensed", {"width", "semi-condensed"}},
        {"expanded", {"width", "expanded"}},
        {"extraexpanded", {"width", "extra-expanded"}},
        {"ultraexpanded", {"width", "ultra-expanded"}},
    };
    return c;
}
} // namespace vpbind

// submodules_b bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void submodules_b_001(py::class_<PyFontEntry>& cls_submodules_b_1) {
    cls_submodules_b_1.def(py::init([](const std::string& fname,
                         const std::string& name,
                         const std::string& style,
                         const std::string& variant,
                         const std::string& weight,
                         const std::string& stretch,
                         const std::string& size) {
                 auto e = std::make_unique<PyFontEntry>();
                 e->fname = fname; e->name = name;
                 e->style = style; e->variant = variant;
                 e->weight = weight; e->stretch = stretch;
                 e->size = size;
                 return e;
             }),
             py::arg("fname") = "", py::arg("name") = "",
             py::arg("style") = "normal",
             py::arg("variant") = "normal",
             py::arg("weight") = "normal",
             py::arg("stretch") = "normal",
             py::arg("size") = "scalable");
    cls_submodules_b_1.def_readwrite("fname", &PyFontEntry::fname);
    cls_submodules_b_1.def_readwrite("name", &PyFontEntry::name);
    cls_submodules_b_1.def_readwrite("style", &PyFontEntry::style);
    cls_submodules_b_1.def_readwrite("variant", &PyFontEntry::variant);
    cls_submodules_b_1.def_readwrite("weight", &PyFontEntry::weight);
    cls_submodules_b_1.def_readwrite("stretch", &PyFontEntry::stretch);
    cls_submodules_b_1.def_readwrite("size", &PyFontEntry::size);
    cls_submodules_b_1.def("__repr__", [](const PyFontEntry& e) {
            return std::format(
                "<FontEntry '{}' name='{}' style='{}'>",
                e.fname, e.name, e.style);
        });
}

inline void submodules_b_002(py::class_<PyFontProps>& cls_submodules_b_2) {
    cls_submodules_b_2.def(py::init([](const py::object& family,
                         const py::object& style,
                         const py::object& variant,
                         const py::object& weight,
                         const py::object& stretch,
                         const py::object& size,
                         const py::object& fname,
                         const py::object& file,
                         const py::object& mathFontfamily) {
                 auto p = std::make_unique<PyFontProps>();
                 // mpl: a lone positional string is a fontconfig
                 // pattern ('DejaVu Sans:style=italic:size=9').
                 if (py::isinstance<py::str>(family) &&
                     style.is_none() && variant.is_none() &&
                     weight.is_none() && stretch.is_none() &&
                     size.is_none() && fname.is_none() &&
                     file.is_none()) {
                     applyFontconfigPattern(
                         *p, family.cast<std::string>());
                     return p;
                 }
                 if (!family.is_none()) {
                     if (py::isinstance<py::str>(family))
                         p->family = {family.cast<std::string>()};
                     else
                         p->family =
                             family.cast<std::vector<std::string>>();
                 }
                 if (!style.is_none())
                     p->style = style.cast<std::string>();
                 if (!variant.is_none()) {
                     auto v = variant.cast<std::string>();
                     if (v != "normal" && v != "small-caps")
                         throw py::value_error(
                             "variant must be 'normal' or "
                             "'small-caps'");
                     p->variant = v;
                 }
                 p->weight = normWeight(weight);
                 p->stretch = normStretch(stretch);
                 if (!size.is_none()) p->size = normSize(size);
                 if (!fname.is_none())
                     p->file = fname.cast<std::string>();
                 if (!file.is_none())
                     p->file = file.cast<std::string>();
                 if (!mathFontfamily.is_none())
                     p->mathFontfamily =
                         mathFontfamily.cast<std::string>();
                 return p;
             }),
             py::arg("family") = py::none(),
             py::arg("style") = py::none(),
             py::arg("variant") = py::none(),
             py::arg("weight") = py::none(),
             py::arg("stretch") = py::none(),
             py::arg("size") = py::none(),
             py::arg("fname") = py::none(),
             py::arg("file") = py::none(),
             py::arg("math_fontfamily") = py::none());
    cls_submodules_b_2.def("get_family",
             [](const PyFontProps& p) { return p.family; });
    cls_submodules_b_2.def("set_family",
             [](PyFontProps& p, const py::object& f) {
                 if (f.is_none()) p.family = {"sans-serif"};
                 else if (py::isinstance<py::str>(f))
                     p.family = {f.cast<std::string>()};
                 else
                     p.family =
                         f.cast<std::vector<std::string>>();
             });
    cls_submodules_b_2.def("set_name",
             [](PyFontProps& p, const std::string& f) {
                 p.family = {f};
             });
    cls_submodules_b_2.def("get_style", [](const PyFontProps& p) { return p.style; });
    cls_submodules_b_2.def("set_style",
             [](PyFontProps& p, const py::object& s) {
                 auto v = s.is_none() ? "normal"
                                      : s.cast<std::string>();
                 if (v != "normal" && v != "italic" &&
                     v != "oblique")
                     throw py::value_error(
                         "style must be 'normal', 'italic', or "
                         "'oblique'");
                 p.style = v;
             });
    cls_submodules_b_2.def("get_slant", [](const PyFontProps& p) { return p.style; });
    cls_submodules_b_2.def("set_slant",
             [](PyFontProps& p, const std::string& s) {
                 p.style = s;
             });
    cls_submodules_b_2.def("get_variant",
             [](const PyFontProps& p) { return p.variant; });
    cls_submodules_b_2.def("set_variant",
             [](PyFontProps& p, const py::object& v) {
                 auto s = v.is_none() ? "normal"
                                      : v.cast<std::string>();
                 if (s != "normal" && s != "small-caps")
                     throw py::value_error(
                         "variant must be 'normal' or 'small-caps'");
                 p.variant = s;
             });
    cls_submodules_b_2.def("get_weight",
             [](const PyFontProps& p) { return p.weight; });
    cls_submodules_b_2.def("set_weight",
             [](PyFontProps& p, const py::object& w) {
                 p.weight = normWeight(w);
             });
    cls_submodules_b_2.def("get_stretch",
             [](const PyFontProps& p) { return p.stretch; });
    cls_submodules_b_2.def("set_stretch",
             [](PyFontProps& p, const py::object& s) {
                 p.stretch = normStretch(s);
             });
    cls_submodules_b_2.def("get_size", [](const PyFontProps& p) { return p.size; });
    cls_submodules_b_2.def("get_size_in_points",
             [](const PyFontProps& p) { return p.size; });
    cls_submodules_b_2.def("set_size",
             [](PyFontProps& p, const py::object& s) {
                 p.size = normSize(s);
             });
    cls_submodules_b_2.def("get_file", [](const PyFontProps& p) { return p.file; });
    cls_submodules_b_2.def("set_file",
             [](PyFontProps& p, const std::string& f) {
                 p.file = f;
             });
    cls_submodules_b_2.def("get_math_fontfamily",
             [](const PyFontProps& p) { return p.mathFontfamily; });
    cls_submodules_b_2.def("set_math_fontfamily",
             [](PyFontProps& p, const std::string& f) {
                 p.mathFontfamily = f;
             });
    cls_submodules_b_2.def("get_name",
             [](const PyFontProps& p) {
                 // mpl: get_font(findfont(self)).family_name —
                 // the resolved font's name.
                 if (auto* e = findFontEntry(p)) return e->name;
                 if (auto* e = defaultFontEntry()) return e->name;
                 return p.family.empty() ? std::string("sans-serif")
                                         : p.family.front();
             });
    cls_submodules_b_2.def("get_fontconfig_pattern",
             [](const PyFontProps& p) {
                 return generateFontconfigPattern(p);
             });
    cls_submodules_b_2.def("set_fontconfig_pattern",
             [](PyFontProps& p, const std::string& pat) {
                 applyFontconfigPattern(p, pat);
             },
             py::arg("pattern"));
    cls_submodules_b_2.def("copy", [](const PyFontProps& p) { return p; });
    cls_submodules_b_2.def("__repr__",
             [](const PyFontProps& p) {
                 return std::format(
                     "<FontProperties family={} style={} size={}>",
                     p.family.empty() ? "sans-serif"
                                      : p.family.front(),
                     p.style, p.size);
             });
    cls_submodules_b_2.def("__str__",
             [](const PyFontProps& p) {
                 return generateFontconfigPattern(p);
             });
    cls_submodules_b_2.def("__hash__",
             [](const PyFontProps& p) {
                 size_t h = 0;
                 auto mix = [&h](size_t v) {
                     h ^= v + 0x9e3779b9 + (h << 6) + (h >> 2);
                 };
                 for (auto& f : p.family)
                     mix(std::hash<std::string>{}(f));
                 mix(std::hash<std::string>{}(p.style));
                 mix(std::hash<std::string>{}(p.variant));
                 mix(std::hash<std::string>{}(
                     py::str(p.weight).cast<std::string>()));
                 mix(std::hash<std::string>{}(
                     py::str(p.stretch).cast<std::string>()));
                 mix(std::hash<float>{}(p.size));
                 mix(std::hash<std::string>{}(p.file));
                 mix(std::hash<std::string>{}(p.mathFontfamily));
                 return static_cast<py::ssize_t>(h);
             });
    cls_submodules_b_2.def("__eq__",
             [](const PyFontProps& a, const PyFontProps& b) {
                 auto pyStr = [](const py::object& o) {
                     return py::str(o).cast<std::string>();
                 };
                 return a.family == b.family && a.style == b.style &&
                        a.variant == b.variant &&
                        pyStr(a.weight) == pyStr(b.weight) &&
                        pyStr(a.stretch) == pyStr(b.stretch) &&
                        a.size == b.size && a.file == b.file &&
                        a.mathFontfamily == b.mathFontfamily;
             });
}

inline void submodules_b_003(auto&& fmMod) {
    fmMod.def("json_dump",
              [](const PyFontProps& p) {
                  py::dict d;
                  d["family"] = p.family;
                  d["style"] = p.style;
                  d["variant"] = p.variant;
                  d["weight"] = p.weight;
                  d["stretch"] = p.stretch;
                  d["size"] = p.size;
                  d["file"] = p.file;
                  return std::string(py::str(
                      py::module_::import("json").attr("dumps")(
                          py::dict(d))));
              },
              py::arg("fontprops"));
}

inline void submodules_b_004(py::class_<PyFontManager, std::shared_ptr<PyFontManager>>& fmCls, py::module_& m) {
    fmCls.def(py::init([](const py::object& size,
                         const std::string& weight) {
                 // mpl FontManager(size=None, weight='normal').
                 auto m = std::make_shared<PyFontManager>();
                 m->ttflist = scanSystemFonts();
                 if (!size.is_none())
                     m->defaultSize = normSize(size);
                 m->defaultWeight = weight;
                 return m;
             }),
             py::arg("size") = py::none(),
             py::arg("weight") = "normal");
    fmCls.def_property_readonly(
            "ttflist",
            [](const PyFontManager& m) {
                py::list l;
                for (const auto& e : m.ttflist) l.append(e);
                return l;
            });
    fmCls.def_property_readonly(
            "afmlist",
            [](const PyFontManager& m) {
                py::list l;
                for (const auto& e : m.afmlist) l.append(e);
                return l;
            });
    fmCls.def_property_readonly(
            "defaultFamily",
            [](const PyFontManager& m) { return m.defaultFamily; });
    fmCls.def_property_readonly(
            "defaultFont",
            [](const PyFontManager& m) {
                // mpl: defaultFont[ext] = best default face.
                py::dict d;
                const PyFontEntry* def = nullptr;
                for (const auto& e : m.ttflist) {
                    if (normFontName(e.name) == "dejavusans" &&
                        e.style == "normal" &&
                        e.weight == "normal") {
                        def = &e;
                        break;
                    }
                }
                if (!def && !m.ttflist.empty())
                    def = &m.ttflist.front();
                if (def) d["ttf"] = def->fname;
                return d;
            });
    fmCls.def("get_default_size",
             [](const PyFontManager& m) { return m.defaultSize; });
    fmCls.def("set_default_size",
             [](PyFontManager& m, float s) { m.defaultSize = s; });
    fmCls.def("get_default_weight",
             [](const PyFontManager& m) { return m.defaultWeight; });
    fmCls.def("set_default_weight",
             [](PyFontManager& m, const std::string& w) {
                 m.defaultWeight = w;
             });
    fmCls.def("get_font_names",
             [](const PyFontManager& m) {
                 std::set<std::string> names;
                 for (const auto& e : m.ttflist)
                     names.insert(e.name);
                 for (const auto& e : m.afmlist)
                     names.insert(e.name);
                 return std::vector<std::string>(names.begin(),
                                                 names.end());
             });
    fmCls.def("addfont",
             [](PyFontManager& m, const std::string& path) {
                 if (!std::filesystem::exists(path))
                     throw std::invalid_argument(
                         "addfont: no such font file");
                 PyFontEntry fe;
                 fe.fname = path;
                 fe.name = std::filesystem::path(path).stem().string();
                 m.ttflist.push_back(std::move(fe));
             });
    fmCls.def("findfont",
             [](const PyFontManager&, const py::object& prop,
                const py::object& fontext,
                const py::object& directory,
                bool fallback_to_default, bool rebuild_if_missing) {
                 (void)fontext; (void)directory;
                 (void)rebuild_if_missing;
                 return findFontPath(fontPropsFromAny(prop),
                                     fallback_to_default);
             },
             py::arg("prop"), py::arg("fontext") = "ttf",
             py::arg("directory") = py::none(),
             py::arg("fallback_to_default") = true,
             py::arg("rebuild_if_missing") = true);
}

} // namespace vpbind

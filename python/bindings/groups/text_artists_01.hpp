// text_artists bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void text_artists_001(py::class_<PyText>& cls_text_artists_1, py::module_& m) {
    cls_text_artists_1.def("set_text",
             [](PyText& t, const std::string& s) {
                 t.t->text = s; t.touch();
             });
    cls_text_artists_1.def("get_text", [](const PyText& t) { return t.t->text; });
    cls_text_artists_1.def("set_position",
             [](PyText& t, float x, float y) {
                 t.t->x = x; t.t->y = y; t.touch();
             });
    cls_text_artists_1.def("get_position",
             [](const PyText& t) {
                 return py::make_tuple(t.t->x, t.t->y);
             });
    cls_text_artists_1.def("set_color",
             [](PyText& t, const py::object& c) {
                 t.t->color = parseColor(c); t.touch();
             });
    cls_text_artists_1.def("get_color",
             [](const PyText& t) { return colorToPy(t.t->color); });
    cls_text_artists_1.def("set_fontsize",
             [](PyText& t, const py::object& pt) {
                 float sz = normSize(pt);
                 t.t->font.size = sz;
                 t.t->fontSize = sz; t.t->font.size = sz;
                 t.touch();
             });
    cls_text_artists_1.def("get_fontsize",
             [](const PyText& t) { return t.t->fontSize; });
    cls_text_artists_1.def("set_rotation",
             [](PyText& t, float deg) {
                 t.t->rotation = deg * float(M_PI) / 180.0f; t.touch();
             });
    cls_text_artists_1.def("get_rotation",
             [](const PyText& t) {
                 return t.t->rotation * 180.0f / float(M_PI);
             });
    cls_text_artists_1.def("set_visible",
             [](PyText& t, bool v) { t.t->visible = v; t.touch(); });
    cls_text_artists_1.def("get_visible",
             [](const PyText& t) { return t.t->visible; });
        // mpl Text.set_path_effects / set_transform.
        // mpl Text font setters (all the font* family).
    cls_text_artists_1.def("set_fontproperties",
             [](PyText& t, const py::object& fp) {
                 applyFontPropertiesArg(t.t->font, fp);
                 t.t->fontSize = t.t->font.size;
                 t.touch();
             },
             py::arg("fontproperties"));
    cls_text_artists_1.def("get_fontproperties",
             [](PyText& t) {
                 auto p = std::make_unique<PyFontProps>();
                 p->family = {t.t->font.family};
                 p->style = t.t->font.style;
                 p->variant = t.t->font.variant;
                 p->weight = py::str(t.t->font.weight);
                 p->stretch = py::str(t.t->font.stretch);
                 p->size = t.t->font.size;
                 p->file = t.t->font.file;
                 return p;
             });
    cls_text_artists_1.def("set_fontfamily",
             [](PyText& t, const py::object& f) {
                 if (py::isinstance<py::str>(f))
                     t.t->font.family = f.cast<std::string>();
                 else {
                     auto seq = f.cast<std::vector<std::string>>();
                     if (!seq.empty()) t.t->font.family = seq.front();
                 }
                 t.touch();
             },
             py::arg("fontfamily"));
    cls_text_artists_1.def("get_fontfamily",
             [](const PyText& t) {
                 return std::vector<std::string>{t.t->font.family};
             });
    cls_text_artists_1.def("set_name",
             [](PyText& t, const std::string& f) {
                 t.t->font.family = f; t.touch();
             });
    cls_text_artists_1.def("set_fontname",
             [](PyText& t, const std::string& f) {
                 t.t->font.family = f; t.touch();
             });
    cls_text_artists_1.def("get_fontname",
             [](const PyText& t) { return t.t->font.family; });
    cls_text_artists_1.def("get_name",
             [](const PyText& t) { return t.t->font.family; });
    cls_text_artists_1.def("set_fontstyle",
             [](PyText& t, const std::string& s) {
                 t.t->font.style = s; t.touch();
             });
    cls_text_artists_1.def("get_fontstyle",
             [](const PyText& t) { return t.t->font.style; });
    cls_text_artists_1.def("set_fontvariant",
             [](PyText& t, const std::string& s) {
                 t.t->font.variant = s; t.touch();
             });
    cls_text_artists_1.def("get_fontvariant",
             [](const PyText& t) { return t.t->font.variant; });
    cls_text_artists_1.def("set_fontweight",
             [](PyText& t, const py::object& w) {
                 if (py::isinstance<py::str>(w))
                     t.t->font.weight = w.cast<std::string>();
                 else
                     t.t->font.weight =
                         w.cast<int>() >= 600 ? "bold" : "normal";
                 t.touch();
             });
    cls_text_artists_1.def("get_fontweight",
             [](const PyText& t) { return t.t->font.weight; });
    cls_text_artists_1.def("set_fontstretch",
             [](PyText& t, const py::object& s) {
                 t.t->font.stretch = py::isinstance<py::str>(s)
                     ? s.cast<std::string>()
                     : std::to_string(s.cast<int>());
                 t.touch();
             });
    cls_text_artists_1.def("get_fontstretch",
             [](const PyText& t) { return t.t->font.stretch; });
    cls_text_artists_1.def("set_math_fontfamily",
             [](PyText& t, const std::string& f) {
                 // stored for parity; mathtext fontset is figure-level
                 (void)f; t.touch();
             });
    cls_text_artists_1.def("get_math_fontfamily",
             [](const PyText&) { return "dejavusans"; });
        // mpl Text: usetex/wrap/rotation_mode/linespacing/
        // multialignment/backgroundcolor round-trip state.
    cls_text_artists_1.def("set_usetex",
             [](PyText& t, const py::object& v) {
                 t.t->usetex = !v.is_none() && v.cast<bool>();
                 t.touch();
             },
             py::arg("usetex"));
    cls_text_artists_1.def("get_usetex",
             [](const PyText& t) { return t.t->usetex; });
    cls_text_artists_1.def("set_wrap",
             [](PyText& t, bool v) { t.t->wrap = v; t.touch(); },
             py::arg("wrap"));
    cls_text_artists_1.def("get_wrap",
             [](const PyText& t) { return t.t->wrap; });
    cls_text_artists_1.def("set_rotation_mode",
             [](PyText& t, const py::object& m) {
                 std::string v = m.is_none()
                                     ? "default"
                                     : m.cast<std::string>();
                 if (v != "default" && v != "anchor")
                     throw py::value_error(
                         "rotation_mode must be 'default' or 'anchor'");
                 t.t->rotationMode = v; t.touch();
             },
             py::arg("m"));
    cls_text_artists_1.def("get_rotation_mode",
             [](const PyText& t) { return t.t->rotationMode; });
    cls_text_artists_1.def("set_linespacing",
             [](PyText& t, float s) {
                 t.t->lineSpacing = s; t.touch();
             },
             py::arg("spacing"));
    cls_text_artists_1.def("get_linespacing",
             [](const PyText& t) { return t.t->lineSpacing; });
    cls_text_artists_1.def("set_multialignment",
             [](PyText& t, const std::string& a) {
                 t.t->multiAlign = parseHAlign(a); t.touch();
             },
             py::arg("align"));
    cls_text_artists_1.def("set_ma",
             [](PyText& t, const std::string& a) {
                 t.t->multiAlign = parseHAlign(a); t.touch();
             },
             py::arg("align"));
    cls_text_artists_1.def("get_multialignment",
             [](const PyText& t) {
                 if (t.t->multiAlign)
                     return halignName(*t.t->multiAlign);
                 return halignName(t.t->halign);
             });
    cls_text_artists_1.def("set_backgroundcolor",
             [](PyText& t, const py::object& c) {
                 // mpl: backgroundcolor creates/updates the bbox
                 // facecolor (edgecolor defaults to the face).
                 t.t->backgroundColor = parseColor(c);
                 if (!t.t->hasBbox) {
                     t.t->hasBbox = true;
                     t.t->bboxFaceColor = t.t->backgroundColor;
                     t.t->bboxEdgeColor = t.t->backgroundColor;
                 } else {
                     t.t->bboxFaceColor = t.t->backgroundColor;
                 }
                 t.touch();
             },
             py::arg("color"));
    cls_text_artists_1.def("set_antialiased",
             [](PyText&, bool) { /* AA is always on in Vulkan */ });
    cls_text_artists_1.def("get_antialiased", [](const PyText&) { return true; });
    cls_text_artists_1.def("set_parse_math",
             [](PyText&, bool) { /* mathtext always parsed */ });
    cls_text_artists_1.def("get_parse_math", [](const PyText&) { return true; });
    cls_text_artists_1.def("set_path_effects",
             [](PyText& t, const py::object& e) {
                 t.t->pathEffects = toPathEffects(e); t.touch();
             });
    cls_text_artists_1.def("get_path_effects",
             [](const PyText& t) {
                 return py::cast(t.t->pathEffects);
             });
    cls_text_artists_1.def("set_transform",
             [](PyText& t, std::shared_ptr<plot::Transform> tr) {
                 t.t->transform = std::move(tr); t.touch();
             },
             py::arg("t"));
    cls_text_artists_1.def("get_transform",
             [](const PyText& t) {
                 return py::cast(t.t->transform,
                                 py::return_value_policy::reference);
             });
        // mpl Text.set_bbox / get_bbox_patch — dict or None.
    cls_text_artists_1.def("set_bbox",
             [](PyText& t, const py::object& bbox) {
                 applyTextBbox(bbox, *t.t,
                               t.owner->fig().style().dpi);
                 t.touch();
             },
             py::arg("bbox"));
    cls_text_artists_1.def("get_bbox",
             [](const PyText& t) {
                 // mpl has get_bbox_patch (the FancyBboxPatch). We
                 // expose the effective props as a dict, or None.
                 if (!t.t->hasBbox) return py::object(py::none());
                 py::dict d;
                 d["facecolor"] = colorToPy(t.t->bboxFaceColor);
                 d["edgecolor"] = colorToPy(t.t->bboxEdgeColor);
                 d["linewidth"] = t.t->bboxEdgeWidth;
                 d["pad"] = t.t->bboxPadding;
                 return py::object(std::move(d));
             });
    cls_text_artists_1.def("get_bbox_patch",
             [](const PyText& t) {
                 // Truthy when a bbox patch exists (mpl returns the
                 // FancyBboxPatch itself; the dict carries the state).
                 if (!t.t->hasBbox) return py::object(py::none());
                 py::dict d;
                 d["boxstyle"] = t.t->boxStyle ? "custom" : "square";
                 return py::object(std::move(d));
             });
    cls_text_artists_1.def("remove",
             [](PyText& t) {
                 // mpl Artist.remove() — detached texts drop out of
                 // ax.texts and are never drawn (slot kept so handles
                 // don't dangle).
                 t.t->detached = true; t.t->visible = false;
                 t.touch();
             });
}

inline void text_artists_002(py::class_<PyTitle>& cls_text_artists_2) {
    cls_text_artists_2.def("get_text",
             [](const PyTitle& t) { return t.text(); });
    cls_text_artists_2.def("set_text",
             [](PyTitle& t, const std::string& s) {
                 t.setText(s); t.touch();
             });
    cls_text_artists_2.def("get_color",
             [](const PyTitle& t) { return colorToPy(t.color()); });
    cls_text_artists_2.def("set_color",
             [](PyTitle& t, const py::object& c) {
                 t.color() = parseColor(c); t.touch();
             });
    cls_text_artists_2.def("get_fontsize",
             [](const PyTitle& t) { return t.font().size; });
    cls_text_artists_2.def("set_fontsize",
             [](PyTitle& t, const py::object& s) {
                 t.font().size = normSize(s); t.touch();
             });
    cls_text_artists_2.def("get_fontfamily",
             [](const PyTitle& t) {
                 return std::vector<std::string>{t.font().family};
             });
    cls_text_artists_2.def("set_fontfamily",
             [](PyTitle& t, const py::object& f) {
                 if (py::isinstance<py::str>(f))
                     t.font().family = f.cast<std::string>();
                 else {
                     auto seq = f.cast<std::vector<std::string>>();
                     if (!seq.empty()) t.font().family = seq.front();
                 }
                 t.touch();
             },
             py::arg("fontfamily"));
    cls_text_artists_2.def("get_fontstyle",
             [](const PyTitle& t) { return t.font().style; });
    cls_text_artists_2.def("set_fontstyle",
             [](PyTitle& t, const std::string& s) {
                 t.font().style = s; t.touch();
             });
    cls_text_artists_2.def("get_fontweight",
             [](const PyTitle& t) { return t.font().weight; });
    cls_text_artists_2.def("set_fontweight",
             [](PyTitle& t, const py::object& w) {
                 if (py::isinstance<py::str>(w))
                     t.font().weight = w.cast<std::string>();
                 else
                     t.font().weight =
                         w.cast<int>() >= 600 ? "bold" : "normal";
                 t.touch();
             });
    cls_text_artists_2.def("get_fontvariant",
             [](const PyTitle& t) { return t.font().variant; });
    cls_text_artists_2.def("get_fontstretch",
             [](const PyTitle& t) { return t.font().stretch; });
    cls_text_artists_2.def("set_fontproperties",
             [](PyTitle& t, const py::object& fp) {
                 applyFontPropertiesArg(t.font(), fp); t.touch();
             },
             py::arg("fontproperties"));
    cls_text_artists_2.def("get_fontproperties",
             [](const PyTitle& t) {
                 auto p = std::make_unique<PyFontProps>();
                 auto& f = t.font();
                 p->family = {f.family}; p->style = f.style;
                 p->variant = f.variant; p->weight = py::str(f.weight);
                 p->stretch = py::str(f.stretch); p->size = f.size;
                 p->file = f.file;
                 return p;
             });
    cls_text_artists_2.def("get_position",
             [](const PyTitle& t) {
                 using W = PyTitle::Which;
                 if (t.which == W::SupX) return std::pair{0.5f, 0.01f};
                 if (t.which == W::SupY) return std::pair{0.02f, 0.5f};
                 return std::pair{0.5f, t.ax ? 1.0f : 0.98f};
             });
    cls_text_artists_2.def("get_visible", [](const PyTitle&) { return true; });
    cls_text_artists_2.def("set_visible", [](PyTitle& t, bool) { t.touch(); });
    cls_text_artists_2.def_property_readonly("axes",
             [](const PyTitle& t) {
                 return t.ax ? py::cast(PyAxes{t.owner, t.ax, nullptr})
                             : py::object(py::none());
             });
    cls_text_artists_2.def("get_figure", [](const PyTitle& t) { return t.owner; });
}

} // namespace vpbind

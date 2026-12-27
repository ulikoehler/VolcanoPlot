// figure bindings — generated part 05
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void figure_005(py::class_<PyLine2D>& cls_figure_2, auto&& lineSetProp) {
    cls_figure_2.def("set_data",
             [](PyLine2D& l, const py::object& x, const py::object& y) {
                 l.line->setData(toFloats(x), toFloats(y));
             });
    cls_figure_2.def("set_xdata",
             [](PyLine2D& l, const py::object& x) {
                 l.line->setXdata(toFloats(x));
             });
    cls_figure_2.def("set_ydata",
             [](PyLine2D& l, const py::object& y) {
                 l.line->setYdata(toFloats(y));
             });
    cls_figure_2.def("get_xdata",
             [](const PyLine2D& l) {
                 std::vector<float> xs;
                 xs.reserve(l.line->series().points.size());
                 for (const auto& p : l.line->series().points)
                     xs.push_back(p.x);
                 return xs;
             });
    cls_figure_2.def("get_ydata",
             [](const PyLine2D& l) {
                 std::vector<float> ys;
                 ys.reserve(l.line->series().points.size());
                 for (const auto& p : l.line->series().points)
                     ys.push_back(p.y);
                 return ys;
             });
    cls_figure_2.def("set_markevery",
             [](PyLine2D& l, const py::object& every) {
                 applyMarkevery(l.line->series(), every);
                 l.line->touch();
             });
    cls_figure_2.def("get_markevery",
             [](const PyLine2D& l) {
                 return l.line->series().markevery.has_value();
             });
    cls_figure_2.def("set_color",
             [](PyLine2D& l, const py::object& c) {
                 l.line->series().color = parseColor(c);
                 l.line->touch();
             });
    cls_figure_2.def("get_color",
             [](const PyLine2D& l) {
                 return colorToPy(l.line->series().resolvedColor());
             });
    cls_figure_2.def("set_linewidth",
             [](PyLine2D& l, float w) {
                 // Series2D.lineWidth is in points (mpl linewidth).
                 l.line->series().lineWidth = w;
                 l.line->touch();
             });
    cls_figure_2.def("get_linewidth",
             [](const PyLine2D& l) {
                 // lineWidth is stored in points — mpl units.
                 return l.line->series().lineWidth;
             });
    cls_figure_2.def("set_linestyle",
             [lineSetProp](PyLine2D& l, const py::object& v) {
                 lineSetProp(l, "linestyle", v);
             });
    cls_figure_2.def("get_linestyle",
             [](const PyLine2D& l) {
                 return lineStyleToSpec(l.line->series().lineStyle);
             });
    cls_figure_2.def("set_dashes",
             [](PyLine2D& l, const py::object& seq) {
                 auto& s = l.line->series();
                 s.dashes.clear();
                 // mpl set_dashes((on, off, ...)) — a flat seq.
                 for (auto d : seq.cast<py::sequence>())
                     s.dashes.push_back(d.cast<float>());
                 l.line->touch();
             });
    cls_figure_2.def("set_marker",
             [](PyLine2D& l, const py::object& v) {
                 if (v.is_none())
                     l.line->series().marker = plot::MarkerStyle::None;
                 else if (!l.line->series().setMarker(
                              v.cast<std::string>()))
                     throw std::invalid_argument("unrecognized marker");
                 l.line->touch();
             });
    cls_figure_2.def("get_marker",
             [](const PyLine2D& l) {
                 const auto& s = l.line->series();
                 if (!s.markerTex.empty()) return "$" + s.markerTex + "$";
                 return markerToSpec(s.marker);
             });
    cls_figure_2.def("set_markersize",
             [](PyLine2D& l, float s) {
                 // Series2D.size is in points (mpl markersize).
                 l.line->series().size = s;
                 l.line->touch();
             });
    cls_figure_2.def("get_markersize",
             [](const PyLine2D& l) {
                 // Series2D.size is in points (mpl markersize).
                 return l.line->series().size;
             });
    cls_figure_2.def("set_alpha",
             [](PyLine2D& l, const py::object& a) {
                 l.line->series().alpha =
                     a.is_none() ? 1.0f : a.cast<float>();
                 l.line->touch();
             });
    cls_figure_2.def("get_alpha",
             [](const PyLine2D& l) { return l.line->series().alpha; });
    cls_figure_2.def("set_label",
             [](PyLine2D& l, const std::string& s) {
                 l.line->series().label = s; l.line->touch();
             });
    cls_figure_2.def("get_label",
             [](const PyLine2D& l) { return l.line->series().label; });
    cls_figure_2.def("set_visible",
             [](PyLine2D& l, bool v) {
                 l.line->visible = v; l.line->touch();
             });
    cls_figure_2.def("get_visible",
             [](const PyLine2D& l) { return l.line->visible; });
    cls_figure_2.def("set_zorder",
             [](PyLine2D& l, float z) {
                 l.line->zorder = z; l.line->touch();
             });
    cls_figure_2.def("get_zorder",
             [](const PyLine2D& l) { return l.line->zorder; });
    cls_figure_2.def("set_drawstyle",
             [](PyLine2D& l, const std::string& ds) {
                 auto d = plot::drawStyleFromString(ds);
                 if (!d) throw std::invalid_argument("unrecognized drawstyle");
                 l.line->series().drawStyle = *d; l.line->touch();
             });
    cls_figure_2.def("get_drawstyle",
             [](const PyLine2D& l) {
                 return drawStyleToSpec(l.line->series().drawStyle);
             });
    cls_figure_2.def("set_markerfacecolor",
             [lineSetProp](PyLine2D& l, const py::object& v) {
                 lineSetProp(l, "markerfacecolor", v);
             });
    cls_figure_2.def("set_markeredgecolor",
             [lineSetProp](PyLine2D& l, const py::object& v) {
                 lineSetProp(l, "markeredgecolor", v);
             });
    cls_figure_2.def("get_markerfacecolor",
             [](const PyLine2D& l) {
                 const auto& s = l.line->series();
                 return s.markerFaceColor ? colorToPy(*s.markerFaceColor)
                                          : colorToPy(s.resolvedColor());
             });
    cls_figure_2.def("get_markeredgecolor",
             [](const PyLine2D& l) {
                 const auto& s = l.line->series();
                 return s.markerEdgeColor ? colorToPy(*s.markerEdgeColor)
                                          : colorToPy(s.resolvedColor());
             });
    cls_figure_2.def("set_markeredgewidth",
             [](PyLine2D& l, float w) {
                 l.line->series().markerEdgeWidth = w; l.line->touch();
             });
    cls_figure_2.def("get_markeredgewidth",
             [](const PyLine2D& l) {
                 return l.line->series().markerEdgeWidth;
             });
    cls_figure_2.def("set_fillstyle",
             [](PyLine2D& l, const std::string& f) {
                 auto mf = plot::markerFillFromString(f);
                 if (!mf)
                     throw std::invalid_argument("unrecognized fillstyle");
                 l.line->series().markerFill = *mf; l.line->touch();
             });
    cls_figure_2.def("get_fillstyle",
             [](const PyLine2D& l) {
                 return fillStyleToSpec(l.line->series().markerFill);
             });
    cls_figure_2.def("set_clip_on",
             [](PyLine2D& l, bool v) {
                 l.line->clipOn = v; l.line->touch();
             });
    cls_figure_2.def("get_clip_on",
             [](const PyLine2D& l) { return l.line->clipOn; });
        // mpl Artist.set_path_effects / get_path_effects.
    cls_figure_2.def("set_path_effects",
             [](PyLine2D& l, const py::object& v) {
                 l.line->pathEffects = toPathEffects(v);
                 l.line->touch();
             },
             py::arg("path_effects"));
    cls_figure_2.def("get_path_effects",
             [](const PyLine2D& l) {
                 return py::cast(l.line->pathEffects);
             });
        // mpl Line2D.set_transform — transData/transAxes/…
    cls_figure_2.def("set_transform",
             [](PyLine2D& l, std::shared_ptr<plot::Transform> t) {
                 l.line->transform = std::move(t);
                 l.line->touch();
             },
             py::arg("t"));
    cls_figure_2.def("get_transform",
             [](const PyLine2D& l) {
                 return py::cast(l.line->transform,
                                 py::return_value_policy::reference);
             });
    cls_figure_2.def("set_solid_capstyle", [lineSetProp](PyLine2D& l, std::string s) {
                 lineSetProp(l, "capstyle", py::cast(s)); });
    cls_figure_2.def("set_dash_capstyle", [lineSetProp](PyLine2D& l, std::string s) {
                 lineSetProp(l, "capstyle", py::cast(s)); });
    cls_figure_2.def("set_solid_joinstyle", [lineSetProp](PyLine2D& l, std::string s) {
                 lineSetProp(l, "joinstyle", py::cast(s)); });
    cls_figure_2.def("set_dash_joinstyle", [lineSetProp](PyLine2D& l, std::string s) {
                 lineSetProp(l, "joinstyle", py::cast(s)); });
        // mpl Artist.set(**kwargs) — generic property dispatch.
    cls_figure_2.def("set", [lineSetProp](PyLine2D& l, const py::kwargs& kw) {
                 for (auto [k, v] : kw)
                     lineSetProp(l, k.cast<std::string>(),
                                 py::reinterpret_borrow<py::object>(v));
             });
        // mpl Artist.update({'prop': value}) / iterable of pairs.
    cls_figure_2.def("update", [lineSetProp](PyLine2D& l, const py::object& props) {
                 if (py::isinstance<py::dict>(props)) {
                     for (auto [k, v] : props.cast<py::dict>())
                         lineSetProp(l, k.cast<std::string>(),
                                     py::reinterpret_borrow<py::object>(v));
                 } else {
                     for (auto kv : props.cast<py::sequence>()) {
                         auto pair = kv.cast<py::sequence>();
                         lineSetProp(l, pair[0].cast<std::string>(),
                                     py::reinterpret_borrow<py::object>(
                                         pair[1]));
                     }
                 }
                 l.line->touch();
                 return true;
             });
        // mpl Artist.remove() — detach from the axes; the handle stays
        // usable (mpl artists outlive removal) and may be re-added.
    cls_figure_2.def("remove", [](PyLine2D& l) {
                 if (auto o = detachArtist(*l.owner, l.line))
                     l.owned = std::move(o);
             });
}

} // namespace vpbind

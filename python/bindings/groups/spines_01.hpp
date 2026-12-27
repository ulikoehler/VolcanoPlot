// spines bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void spines_001(py::class_<PySpine>& cls_spines_1, py::module_& m) {
    cls_spines_1.def(py::init([](const PyAxes& a, const std::string& spine_type,
                         const py::object& path, const py::kwargs& kw) {
                 PySpine s{a.owner, a.ax, spine_type, spine_type};
                 if (!path.is_none()) s.props_["_path"] = path;
                 return s;
             }),
             py::arg("axes"), py::arg("spine_type"), py::arg("path"));
    cls_spines_1.def("set_visible",
             [](PySpine& s, bool v) {
                 if (auto* sp = s.spec()) {
                     sp->visible = v; s.ax->touch();
                 } else
                     s.props_["_visible"] = py::bool_(v);
             },
             py::arg("visible"));
    cls_spines_1.def("get_visible",
             [](const PySpine& s) {
                 if (auto* sp = s.spec()) return sp->visible;
                 return !s.props_.contains("_visible") ||
                        s.props_["_visible"].cast<bool>();
             });
        // mpl Spine.set_position(('data'|'axes'|'outward', amount))
        // or the 'center'/'zero' shortcuts.
    cls_spines_1.def("set_position",
             [](PySpine& s, const py::object& pos) {
                 auto* spp = s.spec();
                 if (!spp) throw std::invalid_argument(
                     "set_position requires a standard spine_type");
                 auto& sp = *spp;
                 auto setMode = [&](plot::Axes::SpineSpec::PosMode m,
                                    float amt) {
                     sp.posMode = m; sp.posAmount = amt;
                     sp.positionSet = true; s.ax->touch();
                 };
                 if (py::isinstance<py::str>(pos)) {
                     auto str = pos.cast<std::string>();
                     if (str == "center")
                         setMode(plot::Axes::SpineSpec::PosMode::Axes,
                                 0.5f);
                     else if (str == "zero")
                         setMode(plot::Axes::SpineSpec::PosMode::Data,
                                 0.0f);
                     else
                         throw std::invalid_argument(
                             "unrecognized spine position '" + str + "'");
                     return;
                 }
                 auto t = pos.cast<py::tuple>();
                 if (t.size() != 2)
                     throw std::invalid_argument(
                         "spine position must be (mode, amount)");
                 auto mode = t[0].cast<std::string>();
                 float amt = t[1].cast<float>();
                 if (mode == "data")
                     setMode(plot::Axes::SpineSpec::PosMode::Data, amt);
                 else if (mode == "axes")
                     setMode(plot::Axes::SpineSpec::PosMode::Axes, amt);
                 else if (mode == "outward")
                     setMode(plot::Axes::SpineSpec::PosMode::Outward,
                             amt);
                 else
                     throw std::invalid_argument(
                         "unrecognized spine position mode '" + mode +
                         "'");
             },
             py::arg("position"));
    cls_spines_1.def("get_position",
             [](const PySpine& s) -> py::object {
                 const auto* spp = s.cspec();
                 if (!spp) return py::make_tuple("outward", 0.0f);
                 const auto& sp = *spp;
                 if (!sp.positionSet) return py::make_tuple("outward", 0.0f);
                 using M = plot::Axes::SpineSpec::PosMode;
                 const char* m = sp.posMode == M::Data ? "data"
                               : sp.posMode == M::Axes ? "axes" : "outward";
                 return py::make_tuple(m, sp.posAmount);
             });
    cls_spines_1.def("set_bounds",
             [](PySpine& s, const py::object& lo, const py::object& hi) {
                 auto* spp = s.spec();
                 if (!spp) throw std::invalid_argument(
                     "set_bounds requires a standard spine_type");
                 auto& sp = *spp;
                 if (lo.is_none() && hi.is_none()) {
                     sp.bounds.reset();
                 } else {
                     sp.bounds = {lo.cast<float>(), hi.cast<float>()};
                 }
                 s.ax->touch();
             },
             py::arg("low"), py::arg("high"));
    cls_spines_1.def("get_bounds",
             [](const PySpine& s) -> py::object {
                 const auto* spp = s.cspec();
                 if (!spp) return py::make_tuple(py::none(), py::none());
                 const auto& sp = *spp;
                 if (!sp.bounds) return py::make_tuple(py::none(), py::none());
                 return py::make_tuple(sp.bounds->first, sp.bounds->second);
             });
    cls_spines_1.def("set_color",
             [](PySpine& s, const py::object& c) {
                 if (auto* sp = s.spec()) {
                     sp->color = parseColor(c); s.ax->touch();
                 } else
                     s.props_["_color"] = c;
             });
    cls_spines_1.def("get_color",
             [](const PySpine& s) -> py::object {
                 if (const auto* sp = s.cspec())
                     return colorToPy(sp->color.value_or(
                         s.ax->style().xAxis.color));
                 return s.props_.contains("_color")
                     ? py::reinterpret_borrow<py::object>(
                           s.props_["_color"])
                     : py::none();
             });
    cls_spines_1.def("set_linewidth",
             [](PySpine& s, float w) {
                 if (auto* sp = s.spec()) {
                     sp->lineWidth = w; s.ax->touch();
                 } else
                     s.props_["_linewidth"] = py::float_(w);
             });
    cls_spines_1.def("get_linewidth",
             [](const PySpine& s) {
                 if (const auto* sp = s.cspec())
                     return sp->lineWidth.value_or(
                         s.ax->style().xAxis.lineWidth);
                 return s.props_.contains("_linewidth")
                     ? s.props_["_linewidth"].cast<float>() : 1.0f;
             });
    cls_spines_1.def("set_linestyle",
             [](PySpine& s, const std::string& ls) {
                 auto v = plot::lineStyleFromString(ls);
                 if (!v) throw std::invalid_argument("unrecognized linestyle");
                 if (auto* sp = s.spec()) {
                     sp->lineStyle = *v;
                     sp->dashes.clear();
                     s.ax->touch();
                 } else
                     s.props_["_linestyle"] = py::str(ls);
             });
    cls_spines_1.def("set_dashes",
             [](PySpine& s, const py::object& seq) {
                 if (auto* sp = s.spec()) {
                     sp->dashes.clear();
                     for (auto d : seq.cast<py::sequence>())
                         sp->dashes.push_back(d.cast<float>());
                     s.ax->touch();
                 } else
                     s.props_["_dashes"] = seq;
             });
        // ── mpl spines.Spine depth ───────────────────────────────────
    cls_spines_1.def_property_readonly("spine_type",
             [](const PySpine& s) { return s.stype(); });
    cls_spines_1.def_property_readonly("side",
             [](const PySpine& s) { return s.side; });
    cls_spines_1.def_property_readonly("axes",
             [](PySpine& s) -> py::object {
                 return s.ax ? py::cast(PyAxes{s.owner, s.ax})
                             : py::none();
             });
    cls_spines_1.def_property_readonly("figure",
             [](PySpine& s) { return s.owner; });
    cls_spines_1.def("set_patch_arc",
             [](PySpine& s, std::pair<float,float> center, float radius,
                float theta1, float theta2) {
                 auto* sp = s.spec();
                 if (!sp) throw std::invalid_argument(
                     "arc spines require a standard spine_type");
                 sp->arc = plot::Axes::SpineSpec::ArcSpec{
                     center.first, center.second, radius, theta1, theta2};
                 s.spineType = "arc";
                 s.ax->touch();
             },
             py::arg("center"), py::arg("radius"), py::arg("theta1"),
             py::arg("theta2"));
    cls_spines_1.def("set_patch_circle",
             [](PySpine& s, std::pair<float,float> center, float radius) {
                 auto* sp = s.spec();
                 if (!sp) throw std::invalid_argument(
                     "circular spines require a standard spine_type");
                 sp->arc = plot::Axes::SpineSpec::ArcSpec{
                     center.first, center.second, radius, 0.0f, 360.0f};
                 s.spineType = "circle";
                 s.ax->touch();
             },
             py::arg("center"), py::arg("radius"));
    cls_spines_1.def("set_patch_line",
             [](PySpine& s) {
                 if (auto* sp = s.spec()) {
                     sp->arc.reset();
                     s.ax->touch();
                 }
             });
    cls_spines_1.def_static("linear_spine",
             [](const PyAxes& a, const std::string& spine_type,
                const py::kwargs& kw) {
                 PySpine s{a.owner, a.ax, spine_type, spine_type};
                 if (kw) {
                     if (kw.contains("color"))
                         s.ax->spine(spine_type).color =
                             parseColor(kw["color"]);
                     if (kw.contains("linewidth"))
                         s.ax->spine(spine_type).lineWidth =
                             kw["linewidth"].cast<float>();
                     a.ax->touch();
                 }
                 return s;
             },
             py::arg("axes"), py::arg("spine_type"));
    cls_spines_1.def_static("arc_spine",
             [](const PyAxes& a, const std::string& spine_type,
                std::pair<float,float> center, float radius,
                float theta1, float theta2, const py::kwargs& kw) {
                 PySpine s{a.owner, a.ax, spine_type, "arc"};
                 if (auto* sp = s.spec()) {
                     sp->arc = plot::Axes::SpineSpec::ArcSpec{
                         center.first, center.second, radius,
                         theta1, theta2};
                     a.ax->touch();
                 }
                 return s;
             },
             py::arg("axes"), py::arg("spine_type"), py::arg("center"),
             py::arg("radius"), py::arg("theta1"), py::arg("theta2"));
    cls_spines_1.def_static("circular_spine",
             [](const PyAxes& a, std::pair<float,float> center,
                float radius, const py::kwargs& kw) {
                 PySpine s{a.owner, a.ax, "circle", "circle"};
                 return s;
             },
             py::arg("axes"), py::arg("center"), py::arg("radius"));
    cls_spines_1.def("get_spine_transform",
             [](PySpine& s) {
                 auto id = std::make_shared<plot::IdentityTransform>();
                 if (s.side == "left" || s.side == "right")
                     return plot::blendedTransformFactory(
                         id, s.ax->transData());
                 if (s.side == "bottom" || s.side == "top")
                     return plot::blendedTransformFactory(
                         s.ax->transData(), id);
                 throw std::invalid_argument(
                     "unknown spine_type '" + s.stype() + "'");
             });
    cls_spines_1.def("get_patch_transform",
             [](PySpine& s) {
                 // mpl _patch_transform scales the unit path onto the
                 // axes bbox.
                 ensureLayout(*s.owner);
                 const auto& r = s.ax->rect;
                 return plot::Affine2D{float(r.width), 0, 0,
                                       float(r.height),
                                       float(r.x), float(r.y)};
             });
    cls_spines_1.def("get_path",
             [](PySpine& s) {
                 if (s.spineType == "arc" || s.spineType == "circle") {
                     auto a = s.spec() && s.spec()->arc
                         ? *s.spec()->arc
                         : plot::Axes::SpineSpec::ArcSpec{};
                     std::vector<plot::Point2D> v;
                     float span = a.theta2 - a.theta1;
                     int n = std::max(8, int(std::abs(span) / 2.0f));
                     for (int i = 0; i <= n; ++i) {
                         float th = (a.theta1 + span * float(i) /
                                     float(n)) * 0.017453292519943295f;
                         v.push_back({std::cos(th), std::sin(th)});
                     }
                     return plot::Path(std::move(v));
                 }
                 // mpl: unit segment along the spine axis.
                 if (s.side == "left" || s.side == "right")
                     return plot::Path({{0.f, 0.f}, {0.f, 1.f}});
                 return plot::Path({{0.f, 0.f}, {1.f, 0.f}});
             });
}

inline void spines_002(py::class_<PySpine>& cls_spines_1) {
    cls_spines_1.def("get_verts",
             [](PySpine& s) {
                 py::list out;
                 if (!s.ax) return out;
                 ensureLayout(*s.owner);
                 const auto& r = s.ax->rect;
                 float x0 = float(r.x), y0 = float(r.y);
                 float x1 = x0 + float(r.width);
                 float y1 = y0 + float(r.height);
                 if (s.spec() && s.spec()->arc) {
                     const auto& a = *s.spec()->arc;
                     float span = a.theta2 - a.theta1;
                     int n = std::max(8, int(std::abs(span) / 2.0f));
                     for (int i = 0; i <= n; ++i) {
                         float th = (a.theta1 + span * float(i) /
                                     float(n)) * 0.017453292519943295f;
                         float fx = a.cx + a.radius * 0.5f * std::cos(th);
                         float fy = a.cy + a.radius * 0.5f * std::sin(th);
                         out.append(py::make_tuple(
                             x0 + fx * float(r.width),
                             y1 - fy * float(r.height)));
                     }
                     return out;
                 }
                 if (!s.spec()) return out;
                 auto g = s.ax->spineLine(s.side, r);
                 bool horiz = s.side == "top" || s.side == "bottom";
                 out.append(py::make_tuple(
                     horiz ? g.from : g.pos, horiz ? g.pos : g.from));
                 out.append(py::make_tuple(
                     horiz ? g.to : g.pos, horiz ? g.pos : g.to));
                 return out;
             });
    cls_spines_1.def("get_extents",
             [](PySpine& s) {
                 // mpl Spine.get_extents → tight bbox of the verts.
                 py::list vs = py::cast(s).attr("get_verts")()
                     .cast<py::list>();
                 if (py::len(vs) == 0) return PyBbox{};
                 double x0 = 1e30, y0 = 1e30, x1 = -1e30, y1 = -1e30;
                 for (auto v : vs) {
                     auto t = v.cast<py::tuple>();
                     double x = t[0].cast<double>(),
                            y = t[1].cast<double>();
                     x0 = std::min(x0, x); y0 = std::min(y0, y);
                     x1 = std::max(x1, x); y1 = std::max(y1, y);
                 }
                 return PyBbox{x0, y0, x1, y1};
             });
}

} // namespace vpbind

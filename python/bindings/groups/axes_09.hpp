// axes bindings — generated part 09
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_009(py::class_<PyAxes>& cls_axes_1) {
    cls_axes_1.def("text",
                 [](PyAxes& a, float x, float y, const std::string& s,
                    const py::object& transform, const py::object& color,
                    float fontsize, const std::string& ha,
                    const std::string& va, float rotation,
                    const py::object& bbox, const py::kwargs& kw) {
                     plot::TextAnnotation* t;
                     if (transform.is_none()) {
                         // mpl transform=None → transData.
                         t = a.ax->text(x, y, s, plot::CoordSystem::Data);
                     } else if (py::isinstance<py::str>(transform)) {
                         t = a.ax->text(x, y, s,
                                        toCoordSystem(transform
                                            .cast<std::string>()));
                     } else {
                         // mpl transform=Transform object.
                         t = a.ax->text(x, y, s, plot::CoordSystem::Data);
                         t->transform = transform
                             .cast<std::shared_ptr<plot::Transform>>();
                     }
                     if (auto c = parseColor(color); c.a > 0) t->color = c;
                     if (fontsize > 0.0f) t->fontSize = fontsize;
                     if (ha == "center") t->halign = plot::HAlign::Center;
                     else if (ha == "right") t->halign = plot::HAlign::Right;
                     else t->halign = plot::HAlign::Left;
                     if (va == "center") t->valign = plot::VAlign::Center;
                     else if (va == "top") t->valign = plot::VAlign::Top;
                     else if (va == "bottom") t->valign = plot::VAlign::Bottom;
                     if (rotation != 0.0f)
                         t->rotation = rotation * float(M_PI) / 180.0f;
                     if (!bbox.is_none())
                         applyTextBbox(bbox, *t,
                                       a.owner->fig().style().dpi);
                     applyFontKwargs(t->font, kw);
                     applyTextKwargs(*t, kw);
                     if (kw && (kw.contains("fontsize") ||
                                kw.contains("size") ||
                                kw.contains("fontproperties") ||
                                kw.contains("font_properties")))
                         t->fontSize = t->font.size;
                     return PyText{a.owner, a.ax, t};
                 },
                 py::arg("x"), py::arg("y"), py::arg("s"),
                 py::arg("transform") = py::none(),
                 py::arg("color") = py::none(),
                 py::arg("fontsize") = -1.0f, py::arg("ha") = "left",
                 py::arg("va") = "baseline", py::arg("rotation") = 0.0f,
                 py::arg("bbox") = py::none());
    cls_axes_1.def("annotate",
                 [](PyAxes& a, const std::string& s,
                    std::pair<float, float> xy,
                    const py::object& xytext, const std::string& xycoords,
                    const std::string& textcoords, const py::object& arrowprops,
                    const py::object& color, float fontsize,
                    const py::object& bbox, const py::kwargs& kw) {
                     auto cs = toCoordSystem(xycoords);
                     plot::Annotation* an;
                     if (xytext.is_none()) {
                         an = a.ax->annotate(xy.first, xy.second, xy.first,
                                             xy.second, s, cs);
                     } else if (py::isinstance<py::sequence>(xytext) &&
                                !py::isinstance<py::str>(xytext)) {
                         auto p = xytext.cast<std::pair<float, float>>();
                         an = a.ax->annotate(xy.first, xy.second, p.first,
                                             p.second, s, cs);
                     } else
                         throw std::invalid_argument(
                             "annotate: xytext must be an (x, y) pair");
                     an->xyTextCoords = toCoordSystem(textcoords);
                     if (an->xyTextCoords == plot::CoordSystem::OffsetPoints) {
                         an->textOffsetX = an->xyText[0];
                         an->textOffsetY = an->xyText[1];
                         an->xyText[0] = an->xyText[1] = 0.0f;
                     }
                     if (auto c = parseColor(color); c.a > 0) an->color = c;
                     if (fontsize > 0.0f) an->fontSize = fontsize;
                     if (!arrowprops.is_none()) {
                         auto d = py::cast<py::dict>(arrowprops);
                         if (d.contains("arrowstyle"))
                             an->arrowSpec = plot::parseArrowStyle(
                                 d["arrowstyle"].cast<std::string>());
                         if (d.contains("color"))
                             if (auto c2 = parseColor(
                                     py::reinterpret_borrow<py::object>(
                                         d["color"]));
                                 c2.a > 0)
                                 an->arrowColor = c2;
                         if (d.contains("connectionstyle"))
                             an->connection = plot::parseConnectionStyle(
                                 d["connectionstyle"].cast<std::string>());
                         if (d.contains("lw") || d.contains("linewidth")) {
                             auto k = d.contains("lw") ? "lw" : "linewidth";
                             an->arrowWidth = d[k].cast<float>();
                         }
                     }
                     if (!bbox.is_none())
                         applyTextBbox(bbox, *an,
                                       a.owner->fig().style().dpi);
                     applyFontKwargs(an->font, kw);
                     applyTextKwargs(*an, kw);
                     if (kw && (kw.contains("fontsize") ||
                                kw.contains("size") ||
                                kw.contains("fontproperties") ||
                                kw.contains("font_properties")))
                         an->fontSize = an->font.size;
                     // mpl annotate returns the Annotation artist.
                     return PyAnnotation{a.owner, a.ax, an};
                 },
                 py::arg("text"), py::arg("xy"), py::arg("xytext") = py::none(),
                 py::arg("xycoords") = "data", py::arg("textcoords") = "data",
                 py::arg("arrowprops") = py::none(),
                 py::arg("color") = py::none(), py::arg("fontsize") = -1.0f,
                 py::arg("bbox") = py::none());
            // ── 3D (mpl Axes3D) ──
    cls_axes_1.def("view_init",
                 [](PyAxes& a, float elev, float azim, float roll) {
                     viewInit3D(a, elev, azim, roll);
                 },
                 py::arg("elev") = 30.0f, py::arg("azim") = -60.0f,
                 py::arg("roll") = 0.0f);
    // mpl Axes3D set_xlim3d/set_ylim3d/set_zlim3d (+ legacy set_zlim).
    for (int ax3 = 0; ax3 < 3; ++ax3) {
        const char* names[3] = {"set_xlim3d", "set_ylim3d", "set_zlim3d"};
        const char* gnames[3] = {"get_xlim3d", "get_ylim3d", "get_zlim3d"};
        cls_axes_1.def(names[ax3],
                 [ax3](PyAxes& a, float lo, float hi) {
                     setLim3D(a, ax3, lo, hi);
                 },
                 py::arg("lo"), py::arg("hi"));
        cls_axes_1.def(gnames[ax3],
                 [ax3](const PyAxes& a) { return getLim3D(a, ax3); });
    }
    cls_axes_1.def("set_zlim",
                 [](PyAxes& a, float lo, float hi) {
                     setLim3D(a, 2, lo, hi);
                 },
                 py::arg("lo"), py::arg("hi"));
    cls_axes_1.def("set_zscale",
                 [](PyAxes& a, const std::string& scale) {
                     a.ax->setZscale(scale);
                 });
    cls_axes_1.def("get_zscale",
                 [](const PyAxes& a) {
                     switch (a.ax->zscale().kind) {
                     case plot::ScaleKind::Log: return std::string("log");
                     case plot::ScaleKind::Symlog: return std::string("symlog");
                     case plot::ScaleKind::Asinh: return std::string("asinh");
                     default: return std::string("linear");
                     }
                 });
    cls_axes_1.def("sharez",
                 [](PyAxes& a, PyAxes& other) {
                     a.ax->shareZ(*other.ax);
                 });
    cls_axes_1.def("set_format_coord",
                 [](PyAxes& a, const py::object& callback) {
                     if (callback.is_none()) {
                         a.ax->setFormatCoord({});
                     } else {
                         a.ax->setFormatCoord([callback](float x, float y) {
                             py::gil_scoped_acquire gil;
                             return callback(x, y).cast<std::string>();
                         });
                     }
                 });
    cls_axes_1.def("set_format_zdata",
                 [](PyAxes& a, const py::object& callback) {
                     if (callback.is_none()) {
                         a.ax->setFormatZData({});
                     } else {
                         a.ax->setFormatZData([callback](float z) {
                             py::gil_scoped_acquire gil;
                             return callback(z).cast<std::string>();
                         });
                     }
                 });
    cls_axes_1.def("format_coord",
                 [](const PyAxes& a, float x, float y) {
                     auto text = a.ax->formatCoord(x, y);
                     return text.empty()
                         ? std::format("x={:.6g}, y={:.6g}", x, y)
                         : text;
                 });
    cls_axes_1.def("format_zdata",
                 [](const PyAxes& a, float z) {
                     auto text = a.ax->formatZData(z);
                     return text.empty() ? std::format("{:.6g}", z) : text;
                 });
    cls_axes_1.def("set_pane_color",
                 [](PyAxes& a, int axis, const py::object& color) {
                     if (auto* box = firstAxes3D(*a.ax))
                         if (auto c = parseColor(color); c.a > 0)
                             box->setPaneColor(axis, c);
                     a.ax->touch();
                 },
                 py::arg("axis"), py::arg("color"));
    // mpl Axes3D.auto_scale_xyz: rebuild the box range from data.
    cls_axes_1.def("auto_scale_xyz",
                 [](PyAxes& a) {
                     if (auto* box = firstAxes3D(*a.ax))
                         box->recomputeRange();
                     a.ax->touch();
                 });
    // mpl get_w_lims → (x0, x1, y0, y1, z0, z1) world limits.
    cls_axes_1.def("get_w_lims",
                 [](const PyAxes& a) {
                     auto x = getLim3D(a, 0), y = getLim3D(a, 1),
                          z = getLim3D(a, 2);
                     return py::make_tuple(x[0], x[1], y[0], y[1],
                                           z[0], z[1]);
                 });
    // mpl Axes3D zmargin.
    cls_axes_1.def("set_zmargin",
                 [](PyAxes& a, float m) { a.ax->setZMargin(m); });
    cls_axes_1.def("get_zmargin",
                 [](const PyAxes& a) { return a.ax->zMargin(); });
    // mpl Axes3D mouse rotation toggle.
    cls_axes_1.def("disable_mouse_rotation",
                 [](PyAxes& a) { a.ax->mouseRotationEnabled = false; });
    cls_axes_1.def("enable_mouse_rotation",
                 [](PyAxes& a) { a.ax->mouseRotationEnabled = true; });
    cls_axes_1.def("mouse_init",
                 [](PyAxes& a, bool rotate) { a.ax->mouseInit(rotate); },
                 py::arg("rotate") = true);
    cls_axes_1.def("set_zlabel",
                 [](PyAxes& a, const std::string& s) {
                     for (auto& p : a.ax->plots())
                         if (auto* box =
                                 dynamic_cast<plot::Axes3DPlot*>(p.get()))
                             box->setZLabel(s);
                     a.ax->touch();
                 },
                 py::arg("label"));
    // mpl Axes3D.set_zticks/get_zticks (explicit box tick values).
    cls_axes_1.def("set_zticks",
                 [](PyAxes& a, const py::object& ticks,
                    const py::object& labels) {
                     if (auto* box = firstAxes3D(*a.ax)) {
                         auto locs = ticks.is_none()
                             ? std::vector<float>{}
                             : toFloats(ticks);
                         std::vector<std::string> labs;
                         if (!labels.is_none())
                             for (auto l : labels.cast<py::sequence>())
                                 labs.push_back(l.cast<std::string>());
                         box->setZTickValues(std::move(locs),
                                             std::move(labs));
                         a.ax->touch();
                     }
                 },
                 py::arg("ticks"), py::arg("labels") = py::none());
    cls_axes_1.def("get_zticks",
                 [](const PyAxes& a) {
                     if (auto* box = firstAxes3D(
                             const_cast<plot::Axes&>(*a.ax)))
                         return box->zTickValues();
                     return std::vector<float>{};
                 });
    cls_axes_1.def("set_projection", [](PyAxes& a, std::string p) {
                     a.ax->setProjection(p);
                 });
            // ── mpl polar axes API ──
    cls_axes_1.def("set_rgrids",
                 [](PyAxes& a, const py::object& radii) {
                     a.ax->setRgrids(toFloats(radii));
                 },
                 py::arg("radii"));
    cls_axes_1.def("set_thetagrids",
                 [](PyAxes& a, const py::object& angles) {
                     a.ax->setThetagrids(toFloats(angles));
                 },
                 py::arg("angles"));
    cls_axes_1.def("set_theta_zero_location",
                 [](PyAxes& a, const std::string& loc) {
                     a.ax->setThetaZeroLocation(loc);
                 },
                 py::arg("loc"));
    cls_axes_1.def("set_theta_direction",
                 [](PyAxes& a, int dir) { a.ax->setThetaDirection(dir); },
                 py::arg("dir"));
    cls_axes_1.def("set_theta_offset",
                 [](PyAxes& a, float rad) { a.ax->setThetaOffset(rad); },
                 py::arg("radians"));
    cls_axes_1.def("set_rlabel_position",
                 [](PyAxes& a, float deg) { a.ax->setRlabelPosition(deg); },
                 py::arg("position"));
    cls_axes_1.def("set_rmin",
                 [](PyAxes& a, float v) { a.ax->setRmin(v); },
                 py::arg("r"));
    cls_axes_1.def("set_rmax",
                 [](PyAxes& a, float v) { a.ax->setRmax(v); },
                 py::arg("r"));
    cls_axes_1.def("set_rorigin",
                 [](PyAxes& a, float v) { a.ax->setRorigin(v); },
                 py::arg("r"));
            // mpl ax.spines — Spines MutableMapping of side → Spine.
    cls_axes_1.def_property_readonly("spines",
                 [](PyAxes& a) {
                     return PySpines{a.owner, a.ax, {}, py::dict(), false};
                 });
            // mpl ax.set_prop_cycle: cycler object or key=[values] kwargs.
    cls_axes_1.def("set_prop_cycle",
                 [](PyAxes& a, const py::args& args,
                    const py::kwargs& kw) {
                     if (args.size() == 1 &&
                         py::isinstance<plot::Cycler>(args[0])) {
                         a.ax->setPropCycle(
                             args[0].cast<plot::Cycler>());
                         return;
                     }
                     a.ax->setPropCycle(makeCycler(args, kw));
                 });
            // ── Reference lines / spans (mpl ax.axhline etc.) ──
    cls_axes_1.def("axhline",
                 [](PyAxes& a, const py::object& y, const py::object& color,
                    float lw) {
                     // unit-aware scalar (datetimes) + points linewidth.
                     auto& p = a.ax->axhline(
                         scalarUnits(y, a, false),
                         lineColor(color, plot::Color::black()), lw);
                     return wrapArtist(a.owner, a.ax, &p);
                 },
                 py::arg("y") = 0.0f, py::arg("color") = py::none(),
                 py::arg("linewidth") = 1.5f);
    cls_axes_1.def("axvline",
                 [](PyAxes& a, const py::object& x, const py::object& color,
                    float lw) {
                     auto& p = a.ax->axvline(
                         scalarUnits(x, a, true),
                         lineColor(color, plot::Color::black()), lw);
                     return wrapArtist(a.owner, a.ax, &p);
                 },
                 py::arg("x") = 0.0f, py::arg("color") = py::none(),
                 py::arg("linewidth") = 1.5f);
    cls_axes_1.def("axline",
                 [](PyAxes& a, std::pair<float, float> xy1,
                    const py::object& xy2, const py::object& slope,
                    const py::object& color, float lw) {
                     auto c = lineColor(color, plot::Color::black());
                     float lwpx = lw;  // points — ReferenceLines scales at render
                     plot::AxLine* al;
                     if (!slope.is_none())
                         al = &a.ax->axline({xy1.first, xy1.second},
                                            slope.cast<float>(), c, lwpx);
                     else if (!xy2.is_none()) {
                         auto p = xy2.cast<std::pair<float, float>>();
                         al = &a.ax->axline({xy1.first, xy1.second},
                                            {p.first, p.second}, c, lwpx);
                     } else
                         throw std::invalid_argument(
                             "axline needs xy2 or slope=");
                     return wrapArtist(a.owner, a.ax, al);
                 },
                 py::arg("xy1"), py::arg("xy2") = py::none(),
                 py::arg("slope") = py::none(),
                 py::arg("color") = py::none(), py::arg("linewidth") = 1.5f);
    cls_axes_1.def("axhspan",
                 [](PyAxes& a, const py::object& ymin, const py::object& ymax,
                    const py::object& color, const py::kwargs& kw) {
                     auto& p = a.ax->axhspan(
                         scalarUnits(ymin, a, false), scalarUnits(ymax, a, false),
                         spanColor(color, kw));
                     if (kw && kw.contains("label") && !kw["label"].is_none())
                         p.setLabel(kw["label"].cast<std::string>());
                     return wrapArtist(a.owner, a.ax, &p);
                 },
                 py::arg("ymin"), py::arg("ymax"),
                 py::arg("color") = py::none());
    cls_axes_1.def("axvspan",
                 [](PyAxes& a, const py::object& xmin, const py::object& xmax,
                    const py::object& color, const py::kwargs& kw) {
                     auto& p = a.ax->axvspan(
                         scalarUnits(xmin, a, true), scalarUnits(xmax, a, true),
                         spanColor(color, kw));
                     if (kw && kw.contains("label") && !kw["label"].is_none())
                         p.setLabel(kw["label"].cast<std::string>());
                     return wrapArtist(a.owner, a.ax, &p);
                 },
                 py::arg("xmin"), py::arg("xmax"),
                 py::arg("color") = py::none());
    cls_axes_1.def("hlines",
                 [](PyAxes& a, const py::object& y, float xmin, float xmax,
                    const py::object& color, float lw) {
                     auto& p = a.ax->hlines(
                         toFloatList(y), xmin, xmax,
                         lineColor(color, plot::Color::black()), lw);
                     return wrapArtist(a.owner, a.ax, &p);
                 },
                 py::arg("y"), py::arg("xmin"), py::arg("xmax"),
                 py::arg("color") = py::none(), py::arg("linewidth") = 1.5f);
    cls_axes_1.def("vlines",
                 [](PyAxes& a, const py::object& x, float ymin, float ymax,
                    const py::object& color, float lw) {
                     auto& p = a.ax->vlines(
                         toFloatList(x), ymin, ymax,
                         lineColor(color, plot::Color::black()), lw);
                     return wrapArtist(a.owner, a.ax, &p);
                 },
                 py::arg("x"), py::arg("ymin"), py::arg("ymax"),
                 py::arg("color") = py::none(), py::arg("linewidth") = 1.5f);
            // ── Remaining mpl plot types ──
}

} // namespace vpbind

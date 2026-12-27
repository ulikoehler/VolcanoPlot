// figure bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void figure_002(py::class_<PyFigure, std::shared_ptr<PyFigure>>& cls_figure_1) {
    cls_figure_1.def("colorbar",
             [](const std::shared_ptr<PyFigure>& f,
                const py::object& mappable, const py::object& cax,
                const py::object& axObj,
                const py::object& location, const py::object& orientation,
                float fraction, float pad, float shrink, float aspect,
                const std::string& label, const std::string& extend,
                const py::object& extendfrac, bool extendrect,
                const py::object& spacing, bool drawedges,
                const py::object& ticks, const py::object& format,
                const std::string& ticklocation,
                const py::object& alpha, const py::object& cmap,
                const py::object& norm, bool useGridspec,
                const py::kwargs& kw) {
                 // mpl: cax wins over ax for the colorbar axes.
                 const py::object& axSel =
                     !cax.is_none() ? cax : axObj;
                 plot::Axes* target = nullptr;
                 if (!axSel.is_none()) {
                     target = axSel.cast<PyAxes>().ax;
                     // mpl colorbar.make_axes cax: the strip fills the
                     // cax box; the axes draws no spines/ticks.
                     if (!cax.is_none())
                         target->style().colorbar.caxMode = true;
                 }
                 else if (auto all = f->fig().allAxes(); !all.empty())
                     target = all.back();
                 if (!target)
                     throw std::invalid_argument(
                         "colorbar: no axes to attach to");
                 auto& cb = target->style().colorbar;
                 cb.visible = true;
                 // mpl _normalize_location_orientation: location
                 // implies orientation when orientation is unset.
                 std::string ori;
                 if (!location.is_none()) {
                     std::string loc = location.cast<std::string>();
                     cb.location = loc;
                     if (orientation.is_none()) {
                         if (loc == "right" || loc == "left")
                             ori = "vertical";
                         else if (loc == "bottom" || loc == "top")
                             ori = "horizontal";
                         else
                             throw py::value_error(std::format(
                                 "'{}' is not a valid location", loc));
                     }
                 }
                 if (!orientation.is_none())
                     ori = orientation.cast<std::string>();
                 if (!ori.empty()) cb.orientation = ori;
                 cb.fraction = fraction;
                 cb.pad = pad;
                 cb.shrink = shrink;
                 if (aspect > 0.0f) cb.aspect = aspect;
                 if (!label.empty()) cb.label = label;
                 cb.extend = extend;
                 if (!extendfrac.is_none()) {
                     if (py::isinstance<py::str>(extendfrac)) {
                         if (extendfrac.cast<std::string>() != "auto")
                             throw py::value_error(
                                 "invalid value for extendfrac");
                     } else {
                         cb.extendfrac = extendfrac.cast<float>();
                     }
                 }
                 cb.extendrect = extendrect;
                 if (!spacing.is_none())
                     cb.spacing = spacing.cast<std::string>();
                 cb.drawedges = drawedges;
                 cb.ticklocation = ticklocation;
                 (void)useGridspec;
                 if (!format.is_none()) {
                     // mpl accepts a format string or a Formatter.
                     if (py::isinstance<py::str>(format))
                         cb.format = format.cast<std::string>();
                 }
                 if (!alpha.is_none())
                     cb.alpha = alpha.cast<float>();
                 if (!cmap.is_none()) {
                     if (py::isinstance<py::str>(cmap))
                         cb.cmapPtr =
                             &plot::Colormap::byName(
                                 cmap.cast<std::string>());
                     else if (py::isinstance<PyColormap>(cmap))
                         cb.cmapPtr = cmap.cast<PyColormap>().cm;
                 }
                 if (!norm.is_none())
                     cb.norm = norm.cast<
                         std::shared_ptr<plot::Normalize>>();
                 if (!mappable.is_none()) {
                     if (py::isinstance<PyScalarMappable>(mappable)) {
                         // mpl cm.ScalarMappable standalone handle.
                         auto& sm =
                             mappable.cast<PyScalarMappable&>();
                         cb.cmapPtr = sm.cm;
                         cb.norm = sm.norm;
                         if (!sm.arr.empty()) {
                             auto [mn, mx] = std::ranges::minmax(sm.arr);
                             cb.explicitRange = plot::Range{mn, mx};
                         }
                     } else {
                         plot::IPlot* mp = mappableFrom(mappable);
                         if (!mp)
                             throw std::invalid_argument(
                                 "colorbar: mappable must be an artist "
                                 "handle (image, collection, ...)");
                         cb.mappable = mp;
                     }
                 }
                 if (!ticks.is_none()) cb.ticks = toFloats(ticks);
                 target->touch();
                 PyColorbar h{f, target, mappable};
                 if (kw) h.props_ = py::dict(kw);
                 auto cbh = py::cast(h);
                 // mpl: mappable.colorbar is the Colorbar created by
                 // fig.colorbar(mappable).
                 if (!mappable.is_none() &&
                     py::hasattr(mappable, "_set_colorbar"))
                     mappable.attr("_set_colorbar")(cbh);
                 return cbh;
             },
             py::arg("mappable") = py::none(),
             py::arg("cax") = py::none(),
             py::arg("ax") = py::none(),
             py::arg("location") = py::none(),
             py::arg("orientation") = py::none(),
             py::arg("fraction") = 0.15f, py::arg("pad") = 0.05f,
             py::arg("shrink") = 1.0f, py::arg("aspect") = -1.0f,
             py::arg("label") = "", py::arg("extend") = "neither",
             py::arg("extendfrac") = py::none(),
             py::arg("extendrect") = false,
             py::arg("spacing") = py::none(),
             py::arg("drawedges") = false,
             py::arg("ticks") = py::none(),
             py::arg("format") = py::none(),
             py::arg("ticklocation") = "auto",
             py::arg("alpha") = py::none(),
             py::arg("cmap") = py::none(),
             py::arg("norm") = py::none(),
             py::arg("use_gridspec") = false,
             "mpl fig.colorbar(mappable, ax=...) — returns a Colorbar.");
    cls_figure_1.def("suptitle",
             [](const std::shared_ptr<PyFigure>& f, std::string t,
                const py::kwargs& kw) {
                 f->fig().suptitle(std::move(t));
                 auto& font = f->fig().style().title.font;
                 applyFontKwargs(font, kw);
                 if (kw && kw.contains("color"))
                     f->fig().style().title.color =
                         parseColor(kw["color"]);
                 // mpl returns the suptitle Text artist — expose a
                 // TitleText-style handle over the figure title.
                 return PyTitle{f, nullptr};
             },
             py::arg("t"));
    cls_figure_1.def("supxlabel",
             [](const std::shared_ptr<PyFigure>& f, std::string t,
                const py::kwargs& kw) {
                 f->fig().supxlabel(std::move(t));
                 applyFontKwargs(f->fig().supXlabelFont, kw);
                 if (kw && kw.contains("color"))
                     f->fig().supXlabelColor = parseColor(kw["color"]);
                 return PyTitle{f, nullptr, PyTitle::Which::SupX};
             },
             py::arg("t"));
    cls_figure_1.def("supylabel",
             [](const std::shared_ptr<PyFigure>& f, std::string t,
                const py::kwargs& kw) {
                 f->fig().supylabel(std::move(t));
                 applyFontKwargs(f->fig().supYlabelFont, kw);
                 if (kw && kw.contains("color"))
                     f->fig().supYlabelColor = parseColor(kw["color"]);
                 return PyTitle{f, nullptr, PyTitle::Which::SupY};
             },
             py::arg("t"));
    cls_figure_1.def("legend",
             [](const std::shared_ptr<PyFigure>& f, py::args args,
                py::kwargs kw) {
                 auto& ls = f->fig().figureLegend();
                 ls.visible = true;
                 py::dict kwd = kw ? py::dict(kw) : py::dict();
                 if (args.size() >= 1 && !kwd.contains("handles") &&
                     !kwd.contains("labels")) {
                     auto v = py::reinterpret_borrow<py::object>(args[0]);
                     bool labelsForm = py::isinstance<py::sequence>(v) &&
                         !py::isinstance<py::str>(v);
                     if (labelsForm && py::len(v) > 0) {
                         auto first = py::reinterpret_borrow<py::object>(
                             v[py::int_(0)]);
                         labelsForm = py::isinstance<py::str>(first);
                     }
                     if (labelsForm) kwd["labels"] = v;
                     else kwd["handles"] = v;
                 }
                 if (args.size() >= 2 && !kwd.contains("labels"))
                     kwd["labels"] =
                         py::reinterpret_borrow<py::object>(args[1]);
                 applyLegendKwargs(ls, kwd, f->fig().style().faceColor,
                                   f->fig().style().edgeColor, f);
                 PyLegend leg{f, nullptr};
                 if (kwd.contains("handles"))
                     for (auto h : kwd["handles"].cast<py::sequence>())
                         leg.origHandles.append(
                             py::reinterpret_borrow<py::object>(h));
                 return leg;
             },
             "Figure-level legend collecting all axes' handles.");
    cls_figure_1.def("tight_layout", [](PyFigure& f) {
                 installLayoutEngine(f, py::str("tight"),
                                     py::kwargs()); });
    cls_figure_1.def("constrained_layout", [](PyFigure& f) {
                 installLayoutEngine(f, py::str("constrained"),
                                     py::kwargs()); });
    cls_figure_1.def("subplots_adjust",
             [](PyFigure& f, float left, float bottom, float right,
                float top, float wspace, float hspace) {
                 f.fig().subplotsAdjust(left, bottom, right, top,
                                          wspace, hspace);
             },
             py::arg("left") = 0.125f, py::arg("bottom") = 0.11f,
             py::arg("right") = 0.9f, py::arg("top") = 0.88f,
             py::arg("wspace") = 0.2f, py::arg("hspace") = 0.2f);
        // mpl fig.transFigure / dpi_scale_trans — figure fraction /
        // points → display pixels.
    cls_figure_1.def_property_readonly("transFigure",
            [](PyFigure& f) {
                 ensureLayout(f);
                 return f.fig().transFigure();
             });
    cls_figure_1.def_property_readonly("dpi_scale_trans",
            [](PyFigure& f) {
                float dpi = f.fig().style().dpi;
                return std::make_shared<plot::Affine2D>(
                    plot::Affine2D::scale(dpi, dpi));
            });
        // mpl fig.text — figure-fraction text artist.
    cls_figure_1.def("text",
             [](const std::shared_ptr<PyFigure>& f, float x, float y,
                const std::string& s, const py::kwargs& kw) {
                 auto& t = f->fig().text(x, y, s);
                 if (kw) {
                     if (kw.contains("fontsize") || kw.contains("size")) {
                         auto v = kw.contains("fontsize")
                                      ? kw["fontsize"] : kw["size"];
                         if (float fs = fontSizePt(v); fs > 0.0f)
                             t.fontSize = fs;
                     }
                     if (kw.contains("color"))
                         if (auto c = parseColor(kw["color"]); c.a > 0)
                             t.color = c;
                     if (kw.contains("ha") || kw.contains("horizontalalignment")) {
                         auto v = kw.contains("ha") ? kw["ha"]
                                      : kw["horizontalalignment"];
                         t.halign = parseHAlign(v.cast<std::string>());
                     }
                     if (kw.contains("va") || kw.contains("verticalalignment")) {
                         auto v = kw.contains("va") ? kw["va"]
                                      : kw["verticalalignment"];
                         t.valign = parseVAlign(v.cast<std::string>());
                     }
                     if (kw.contains("rotation"))
                         t.rotation = rotationDeg(kw["rotation"]) *
                                      float(M_PI) / 180.0f;
                     if (kw.contains("transform"))
                         t.transform =
                             kw["transform"].cast<plot::TransformPtr>();
                     // mpl fontproperties/fontfamily/… kwargs.
                     applyFontKwargs(t.font, kw);
                     applyTextKwargs(t, kw);
                     if (kw.contains("fontsize") || kw.contains("size") ||
                         kw.contains("fontproperties") ||
                         kw.contains("font_properties"))
                         t.fontSize = t.font.size;
                 }
                 return PyText{f, nullptr, &t};
             },
             py::arg("x"), py::arg("y"), py::arg("s"));
    cls_figure_1.def_property_readonly("texts",
             [](const std::shared_ptr<PyFigure>& f) {
                 py::list out;
                 for (auto& t : f->fig().texts())
                     if (!t.detached)
                         out.append(py::cast(PyText{f, nullptr, &t}));
                 return out;
             });
        // mpl fig.axes / get_axes — all axes in creation order.
    cls_figure_1.def_property_readonly("axes",
             [](const std::shared_ptr<PyFigure>& f) {
                 py::list out;
                 for (auto* ax : f->fig().allAxes())
                     out.append(py::cast(PyAxes{f, ax}));
                 return out;
             });
}

} // namespace vpbind

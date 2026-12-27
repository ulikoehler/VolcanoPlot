// pyplot bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void pyplot_002(py::module_& m) {
    m.def("yscale",
             [](const py::object& v, const py::kwargs& kw) {
                 auto a = gca();
                 setAxisScale(a, false, v, kw);
             },
             py::arg("scale"));
    m.def("grid",
             [](bool on, const std::string& which,
                const std::string& axis) {
                 gca().ax->grid(on, which, axis);
             },
             py::arg("on") = true, py::arg("which") = "major",
             py::arg("axis") = "both");
        // `vp.legend` is the mpl-shaped submodule (bound earlier); the
        // old pyplot forward is served by its ModuleType __call__ shim.
    m.def("_axis_impl",
             [](const py::object& arg) {
                 auto a = gca();
                 if (arg.is_none()) return;
                 if (py::isinstance<py::str>(arg)) {
                     auto s = arg.cast<std::string>();
                     if (s == "off") {
                         a.ax->style().xAxis.visible = false;
                         a.ax->style().yAxis.visible = false;
                     } else if (s == "on") {
                         a.ax->style().xAxis.visible = true;
                         a.ax->style().yAxis.visible = true;
                     } else if (s == "equal" || s == "square") {
                         a.ax->setAspect(plot::AspectMode::Equal);
                     } else if (s == "auto") {
                         a.ax->setAspect(plot::AspectMode::Auto);
                     } else if (s == "scaled" || s == "image") {
                         a.ax->setAspect(plot::AspectMode::Equal);
                         a.ax->setAdjustable(plot::Adjustable::DataLim);
                     } else if (s == "tight") {
                         a.ax->margins(0.0f);
                     } else
                         throw std::invalid_argument(
                             "unknown axis() arg '" + s + "'");
                     a.ax->touch();
                     return;
                 }
                 auto lims = arg.cast<std::vector<float>>();
                 if (lims.size() != 4)
                     throw std::invalid_argument(
                         "axis([xmin, xmax, ymin, ymax])");
                 a.ax->setXlim(lims[0], lims[1]);
                 a.ax->setYlim(lims[2], lims[3]);
             },
             py::arg("arg") = py::none());
        // mpl plt.xticks(ticks=None, labels=None, *, minor=False) —
        // returns (locs, labels); called bare, returns the current
        // values (the Axis.get_ticklocs / get_ticklabels pair).
    m.def("xticks",
             [](const py::object& ticks, const py::object& labels,
                bool minor, const py::kwargs& kw) {
                 auto a = gca();
                 if (!ticks.is_none())
                     axisSetTicks(*a.ax, true, ticks, labels, minor, kw);
                 auto locs = axisTickLocs(*a.ax, true, minor);
                 std::vector<PyTickLabel> lbls;
                 for (size_t i = 0; i < locs.size(); ++i)
                     lbls.push_back({a.owner, a.ax, true, minor,
                                     int(i), locs[i]});
                 return std::make_tuple(locs, lbls);
             },
             py::arg("ticks") = py::none(),
             py::arg("labels") = py::none(), py::arg("minor") = false);
    m.def("yticks",
             [](const py::object& ticks, const py::object& labels,
                bool minor, const py::kwargs& kw) {
                 auto a = gca();
                 if (!ticks.is_none())
                     axisSetTicks(*a.ax, false, ticks, labels, minor, kw);
                 auto locs = axisTickLocs(*a.ax, false, minor);
                 std::vector<PyTickLabel> lbls;
                 for (size_t i = 0; i < locs.size(); ++i)
                     lbls.push_back({a.owner, a.ax, false, minor,
                                     int(i), locs[i]});
                 return std::make_tuple(locs, lbls);
             },
             py::arg("ticks") = py::none(),
             py::arg("labels") = py::none(), py::arg("minor") = false);
    m.def("minorticks_on", [] { gca().ax->minorticksOn(); });
    m.def("minorticks_off", [] { gca().ax->minorticksOff(); });
        // mpl plt.ticklabel_format — Axes.ticklabel_format on gca.
    m.def("ticklabel_format",
             [](const std::string& axis, const std::string& style,
                std::pair<int, int> scilimits, bool useOffset,
                bool useMathText, bool useLocale) {
                 (void)useLocale;  // locale-aware formatting unsupported
                 gca().ax->ticklabelFormat(axis, style, scilimits,
                                           useOffset, useMathText);
             },
             py::arg("axis") = "both", py::arg("style") = "sci",
             py::arg("scilimits") = std::pair<int, int>{0, 0},
             py::arg("useOffset") = true, py::arg("useMathText") = false,
             py::arg("useLocale") = false);
        // mpl plt.tick_params(**kwargs) → Axes.tick_params on gca.
    m.def("tick_params",
             [](const std::string& axis, const std::string& which,
                bool reset, const py::kwargs& kw) {
                 auto a = gca();
                 if (axis == "x" || axis == "both")
                     applyTickParams(*a.ax, true, which, reset, kw);
                 if (axis == "y" || axis == "both")
                     applyTickParams(*a.ax, false, which, reset, kw);
             },
             py::arg("axis") = "both", py::arg("which") = "major",
             py::arg("reset") = false);
    m.def("_text_impl",
             [](float x, float y, const std::string& s,
                const std::string& transform, const py::object& color,
                float fontsize, const py::object& bbox,
                const py::kwargs& kw) {
                 auto a = gca();
                 auto* t = a.ax->text(x, y, s,
                                      toCoordSystem(transform));
                 if (auto c = parseColor(color); c.a > 0) t->color = c;
                 if (fontsize > 0.0f) t->fontSize = fontsize;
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
             py::arg("transform") = "data", py::arg("color") = py::none(),
             py::arg("fontsize") = -1.0f, py::arg("bbox") = py::none());
    m.def("subplot",
             [](const py::object& a, const py::object& b,
                const py::object& c, const py::object& projection) {
                 auto f = gcf();
                 // mpl plt.subplot(gs[i, j]) — a SubplotSpec arg.
                 const PySubplotSpec* ss = nullptr;
                 try { ss = a.cast<const PySubplotSpec*>(); }
                 catch (const py::cast_error&) {}
                 if (ss) {
                     auto ax = wrapAxes(f, f->fig().addAxes(ss->spec));
                     ax.gsKeepAlive = ss->gs;
                     if (!projection.is_none())
                         ax.ax->setProjection(
                             projNameFrom(projection));
                     return typedAxes(ax);
                 }
                 uint32_t nrows, ncols, index;
                 if (a.is_none()) {
                     // mpl: bare add_subplot() == add_subplot(111).
                     nrows = ncols = index = 1;
                 } else if (b.is_none()) {
                     int code = a.cast<int>();
                     nrows = uint32_t(code / 100);
                     ncols = uint32_t(code / 10 % 10);
                     index = uint32_t(code % 10);
                 } else {
                     nrows = a.cast<uint32_t>();
                     ncols = b.cast<uint32_t>();
                     index = c.is_none() ? 1u : c.cast<uint32_t>();
                 }
                 uint32_t r = (index - 1) / ncols,
                          col = (index - 1) % ncols;
                 return typedAxes(
                     subplotAt(f, nrows, ncols, r, col,
                               projNameFrom(projection)));
             },
             py::arg("nrows"), py::arg("ncols") = py::none(),
             py::arg("index") = py::none(),
             py::arg("projection") = py::none(),
             "mpl plt.subplot(111) or subplot(nrows, ncols, index).");
    m.def("subplot_mosaic",
             [](const py::object& mosaic) {
                 auto f = gcf();
                 std::vector<std::vector<std::string>> layout;
                 auto addRow = [](std::vector<std::vector<std::string>>& l,
                                  const std::string& row) {
                     l.emplace_back();
                     for (char ch : row)
                         if (!std::isspace(static_cast<unsigned char>(ch)))
                             l.back().push_back(std::string(1, ch));
                 };
                 if (py::isinstance<py::str>(mosaic)) {
                     std::stringstream ss(mosaic.cast<std::string>());
                     std::string row;
                     while (std::getline(ss, row, ';')) {
                         if (row.find_first_not_of(" \t\n") ==
                             std::string::npos)
                             continue;
                         addRow(layout, row);
                     }
                 } else {
                     for (auto row : py::cast<py::sequence>(mosaic)) {
                         if (py::isinstance<py::str>(row))
                             addRow(layout, row.cast<std::string>());
                         else
                             layout.push_back(
                                 row.cast<std::vector<std::string>>());
                     }
                 }
                 py::dict out;
                 for (auto& [k, v] : f->fig().subplotMosaic(layout))
                     out[py::str(k)] = wrapAxes(f, v);
                 return out;
             },
             py::arg("mosaic"));
    m.def("twinx", [] {
                 auto a = gca();
                 auto* t = a.ax->twinx();
                 if (!t) throw std::runtime_error("twinx failed");
                 return wrapAxes(a.owner, t);
             });
    m.def("twiny", [] {
                 auto a = gca();
                 auto* t = a.ax->twiny();
                 if (!t) throw std::runtime_error("twiny failed");
                 return wrapAxes(a.owner, t);
             });
        // mpl plt.colorbar: provided by the vp.colorbar
        // submodule — the module itself is callable (see
        // the _CallableColorbarModule shim in the submodule
        // block).
    m.def("savefig",
             [](const std::string& path, const py::object& transparent,
                const py::object& dpi, const py::object& format,
                const py::object& metadata, const py::object& bboxInches,
                float padInches, const py::object& facecolor,
                const py::object& edgecolor, const py::kwargs& kw) {
                 auto f = gcf();
                 auto opts = makeSaveOptions(f->fig(), transparent, dpi,
                                             format, metadata, bboxInches,
                                             padInches, facecolor,
                                             edgecolor, kw);
                 return f->savefig(path, opts);
             },
             py::arg("fname"), py::arg("transparent") = py::none(),
             py::arg("dpi") = py::none(), py::arg("format") = py::none(),
             py::arg("metadata") = py::none(),
             py::arg("bbox_inches") = py::none(),
             py::arg("pad_inches") = 0.1f,
             py::arg("facecolor") = py::none(),
             py::arg("edgecolor") = py::none());
    m.def("savefig_variants",
             [](const py::object& variants, const py::object& transparent,
                const py::object& dpi, const py::object& metadata,
                const py::object& bboxInches, float padInches,
                const py::object& facecolor, const py::object& edgecolor,
                const py::kwargs& kw) {
                 auto f = gcf();
                 auto specs = parseVariantSpecs(variants);
                 auto opts = makeSaveOptions(f->fig(), transparent, dpi,
                                             py::none(), metadata, bboxInches,
                                             padInches, facecolor, edgecolor,
                                             kw);
                 return variantResultsToList(f->savefigVariants(specs, opts));
             },
             py::arg("variants"), py::arg("transparent") = py::none(),
             py::arg("dpi") = py::none(), py::arg("metadata") = py::none(),
             py::arg("bbox_inches") = py::none(),
             py::arg("pad_inches") = 0.1f,
             py::arg("facecolor") = py::none(),
             py::arg("edgecolor") = py::none());
    m.def("cla", [] {
                 // mpl plt.cla — Axes.cla(): full axes reset.
                 gca().ax->clear();
             });
    m.def("clf", [] {
                 // mpl plt.clf: clear the current figure in place —
                 // it stays registered and keeps its number.
                 if (gCurrentFig) gCurrentFig->fig().clear();
             });
    m.def("close",
             [](const py::object& arg) {
                 // mpl pyplot.close: None=current, 'all'=all figures,
                 // int → figure number, str → label, Figure instance.
                 auto drop = [&](const std::shared_ptr<PyFigure>& f) {
                     std::erase_if(gFigReg,
                                   [&](const FigRegEntry& e) {
                                       return e.fig == f;
                                   });
                     if (gCurrentFig == f) gCurrentFig.reset();
                 };
                 if (arg.is_none()) {
                     if (gCurrentFig) drop(gCurrentFig);
                     return;
                 }
                 if (py::isinstance<py::str>(arg)) {
                     const std::string s = arg.cast<std::string>();
                     if (s == "all") {
                         gFigReg.clear();
                         gCurrentFig.reset();
                         return;
                     }
                     for (auto& e : gFigReg)
                         if (e.label == s) { drop(e.fig); return; }
                     return;
                 }
                 if (py::isinstance<py::int_>(arg)) {
                     int n = arg.cast<int>();
                     for (auto& e : gFigReg)
                         if (e.num == n) { drop(e.fig); return; }
                     return;
                 }
                 try {
                     auto f = arg.cast<std::shared_ptr<PyFigure>>();
                     if (f->root_) f = f->root_;   // SubFigure → parent
                     drop(f);
                 } catch (const py::cast_error&) {
                     // Unsupported target: mpl would raise; we no-op.
                 }
             },
             py::arg("fig") = py::none());
}

} // namespace vpbind

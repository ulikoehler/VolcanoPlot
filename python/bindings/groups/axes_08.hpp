// axes bindings — generated part 08
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_008(py::class_<PyAxes>& cls_axes_1) {
    cls_axes_1.def("set_autoscaley_on",
                 [](PyAxes& a, bool v) { a.ax->setAutoscaleyOn(v); });
    cls_axes_1.def("get_autoscalex_on",
                 [](const PyAxes& a) { return a.ax->getAutoscalexOn(); });
    cls_axes_1.def("get_autoscaley_on",
                 [](const PyAxes& a) { return a.ax->getAutoscaleyOn(); });
    cls_axes_1.def_property("use_sticky_edges",
                 [](const PyAxes& a) { return a.ax->useStickyEdges; },
                 [](PyAxes& a, bool v) { a.ax->useStickyEdges = v; });
            // mpl ax.set_sketch_params(scale, length, randomness)
    cls_axes_1.def("set_sketch_params",
                 [](PyAxes& a, const py::object& scale,
                    const py::object& length, const py::object& randomness) {
                     a.ax->setSketchParams(
                         scale.is_none() ? std::optional<float>{}
                                         : std::optional<float>(scale.cast<float>()),
                         length.is_none() ? std::optional<float>{}
                                          : std::optional<float>(length.cast<float>()),
                         randomness.is_none()
                             ? std::optional<float>{}
                             : std::optional<float>(randomness.cast<float>()));
                 },
                 py::arg("scale") = py::none(), py::arg("length") = py::none(),
                 py::arg("randomness") = py::none());
            // ── mpl Axes.set(**kwargs) / get(prop) ──
    cls_axes_1.def("set", [axesSetProp](PyAxes& a, const py::kwargs& kw) {
                     for (auto [k, v] : kw)
                         axesSetProp(a, k.cast<std::string>(),
                                     py::reinterpret_borrow<py::object>(v));
                 });
    cls_axes_1.def("get",
                 [](PyAxes& a, const std::string& prop) {
                     py::object self = py::cast(a);
                     std::string getter = "get_" + prop;
                     if (py::hasattr(self, getter.c_str()))
                         return self.attr(getter.c_str())();
                     throw py::attribute_error(
                         "Axes has no property '" + prop + "'");
                 },
                 py::arg("prop"));
            // ── mpl child introspection ──
    cls_axes_1.def("get_lines",
                 [](PyAxes& a) {
                     py::list out;
                     for (auto& p : a.ax->plots())
                         if (dynamic_cast<plot::LinePlot*>(p.get()))
                             out.append(wrapArtist(a.owner, a.ax, p.get()));
                     return out;
                 });
    cls_axes_1.def_property_readonly("lines",
                 [](PyAxes& a) {
                     py::list out;
                     for (auto& p : a.ax->plots())
                         if (dynamic_cast<plot::LinePlot*>(p.get()))
                             out.append(wrapArtist(a.owner, a.ax, p.get()));
                     return out;
                 });
    cls_axes_1.def_property_readonly("collections",
                 [](PyAxes& a) {
                     py::list out;
                     for (auto& p : a.ax->plots()) {
                         // PatchCollections surface via ax.patches instead.
                         if (dynamic_cast<plot::PatchCollection*>(p.get()))
                             continue;
                         if (dynamic_cast<plot::ScatterPlot*>(p.get()) ||
                             dynamic_cast<plot::Collection*>(p.get()) ||
                             dynamic_cast<plot::PcolormeshPlot*>(p.get()))
                             out.append(wrapArtist(a.owner, a.ax, p.get()));
                     }
                     return out;
                 });
    cls_axes_1.def_property_readonly("patches",
                 [](PyAxes& a) {
                     py::list out;
                     for (auto& p : a.ax->plots())
                         if (auto* pc =
                                 dynamic_cast<plot::PatchCollection*>(
                                     p.get()))
                             for (auto& patch : pc->patches)
                                 out.append(py::cast(
                                     PyPatch{a.owner, a.ax, pc, nullptr,
                                             plot::Patch{}, &patch}));
                     return out;
                 });
    cls_axes_1.def_property_readonly("texts",
                 [](PyAxes& a) {
                     py::list out;
                     for (auto& t : a.ax->texts())
                         if (!t.detached)
                             out.append(
                                 py::cast(PyText{a.owner, a.ax, &t}));
                     return out;
                 });
    cls_axes_1.def_property_readonly("images",
                 [](PyAxes& a) {
                     py::list out;
                     for (auto& p : a.ax->plots())
                         if (dynamic_cast<plot::HeatmapPlot*>(p.get()) ||
                             dynamic_cast<plot::MatshowPlot*>(p.get()))
                             out.append(
                                 py::cast(PyImage{a.owner, a.ax, p.get()}));
                     return out;
                 });
    cls_axes_1.def_property_readonly("artists",
                 [](PyAxes& a) {
                     py::list out;
                     for (auto& p : a.ax->plots()) {
                         auto* q = p.get();
                         if (dynamic_cast<plot::LinePlot*>(q) ||
                             dynamic_cast<plot::ScatterPlot*>(q) ||
                             dynamic_cast<plot::HeatmapPlot*>(q) ||
                             dynamic_cast<plot::MatshowPlot*>(q) ||
                             dynamic_cast<plot::Collection*>(q))
                             continue;   // covered by lines/collections/patches
                         out.append(wrapArtist(a.owner, a.ax, q));
                     }
                     return out;
                 });
    cls_axes_1.def("get_children",
                 [](PyAxes& a) {
                     py::list out;
                     for (auto& t : a.ax->texts())
                         if (!t.detached)
                             out.append(
                                 py::cast(PyText{a.owner, a.ax, &t}));
                     for (auto& p : a.ax->plots())
                         out.append(wrapArtist(a.owner, a.ax, p.get()));
                     return out;
                 });
    cls_axes_1.def("get_legend_handles_labels",
                 [](PyAxes& a) {
                     py::list handles, labels;
                     for (auto& p : a.ax->plots())
                         for (auto& e : p->legendEntries()) {
                             if (e.label.empty() || e.label.front() == '_')
                                 continue;  // mpl _nolegend_ convention
                             handles.append(
                                 wrapArtist(a.owner, a.ax, p.get()));
                             labels.append(e.label);
                         }
                     return py::make_tuple(handles, labels);
                 });
    cls_axes_1.def("findobj",
                 [](PyAxes& a, const py::object& match,
                  bool includeSelf) {
                     py::list out;
                     auto accept = [&](const py::object& o) {
                         if (match.is_none()) return true;
                         if (py::isinstance<py::type>(match))
                             return py::isinstance(o, match);
                         if (py::hasattr(match, "__call__"))
                             return PyObject_IsTrue(match(o).ptr()) == 1;
                         return false;
                     };
                     for (auto& t : a.ax->texts()) {
                         if (t.detached) continue;
                         py::object o = py::cast(PyText{a.owner, a.ax, &t});
                         if (accept(o)) out.append(o);
                     }
                     for (auto& p : a.ax->plots()) {
                         py::object o = wrapArtist(a.owner, a.ax, p.get());
                         if (accept(o)) out.append(o);
                     }
                     return out;
                 },
                 py::arg("match") = py::none(),
                 py::arg("include_self") = false);
            // ── Ticks: locators, formatters, params ──
            // mpl Axes.set_xticks(ticks, labels=None, *, minor=False,
            // **kwargs) → xaxis.set_ticks.
    cls_axes_1.def("set_xticks",
                 [](PyAxes& a, const py::object& ticks,
                    const py::object& labels, bool minor,
                    const py::kwargs& kw) {
                     // mpl Axes3D: set_xticks configures the 3D box.
                     if (auto* box = firstAxes3D(*a.ax)) {
                         auto locs = ticks.is_none()
                             ? std::vector<float>{} : toFloats(ticks);
                         std::vector<std::string> labs;
                         if (!labels.is_none())
                             for (auto l : labels.cast<py::sequence>())
                                 labs.push_back(l.cast<std::string>());
                         box->setXTickValues(std::move(locs),
                                             std::move(labs));
                         a.ax->touch();
                         return;
                     }
                     axisSetTicks(*a.ax, true, ticks, labels, minor, kw);
                 },
                 py::arg("ticks"), py::arg("labels") = py::none(),
                 py::arg("minor") = false);
    cls_axes_1.def("set_yticks",
                 [](PyAxes& a, const py::object& ticks,
                    const py::object& labels, bool minor,
                    const py::kwargs& kw) {
                     if (auto* box = firstAxes3D(*a.ax)) {
                         auto locs = ticks.is_none()
                             ? std::vector<float>{} : toFloats(ticks);
                         std::vector<std::string> labs;
                         if (!labels.is_none())
                             for (auto l : labels.cast<py::sequence>())
                                 labs.push_back(l.cast<std::string>());
                         box->setYTickValues(std::move(locs),
                                             std::move(labs));
                         a.ax->touch();
                         return;
                     }
                     axisSetTicks(*a.ax, false, ticks, labels, minor, kw);
                 },
                 py::arg("ticks"), py::arg("labels") = py::none(),
                 py::arg("minor") = false);
            // mpl Axes.set_xticklabels(labels, *, minor=False, fontdict=None,
            // **kwargs).
    cls_axes_1.def("set_xticklabels",
                 [](PyAxes& a, const std::vector<std::string>& labels,
                    bool minor, const py::kwargs& kw) {
                     if (minor) {
                         auto& tc = a.ax->style().xAxis.ticks;
                         tc.minorFormatter =
                             std::make_shared<plot::FixedFormatter>(labels);
                     } else
                         a.ax->setXFormatter(
                             std::make_shared<plot::FixedFormatter>(labels));
                     // mpl applies the remaining kwargs as Text properties
                     // on every label (rotation, ha, fontsize, color, ...).
                     applyTickFontKwargs(a.ax->style().xAxis.tickFont, a.ax->style().xAxis.ticks, kw);
                 },
                 py::arg("labels"), py::arg("minor") = false);
    cls_axes_1.def("set_yticklabels",
                 [](PyAxes& a, const std::vector<std::string>& labels,
                    bool minor, const py::kwargs& kw) {
                     if (minor) {
                         auto& tc = a.ax->style().yAxis.ticks;
                         tc.minorFormatter =
                             std::make_shared<plot::FixedFormatter>(labels);
                     } else
                         a.ax->setYFormatter(
                             std::make_shared<plot::FixedFormatter>(labels));
                     applyTickFontKwargs(a.ax->style().yAxis.tickFont, a.ax->style().yAxis.ticks, kw);
                 },
                 py::arg("labels"), py::arg("minor") = false);
            // mpl Axes.tick_params(axis='both', which='major', reset=False,
            // **kwargs) — full kwarg set via applyTickParams.
    cls_axes_1.def("tick_params",
                 [](PyAxes& a, const std::string& axis,
                    const std::string& which, bool reset,
                    const py::kwargs& kw) {
                     if (axis != "x" && axis != "y" && axis != "both")
                         throw std::invalid_argument(std::format(
                             "axis must be 'x', 'y', or 'both'; got '{}'",
                             axis));
                     if (axis == "x" || axis == "both")
                         applyTickParams(*a.ax, true, which, reset, kw);
                     if (axis == "y" || axis == "both")
                         applyTickParams(*a.ax, false, which, reset, kw);
                 },
                 py::arg("axis") = "both", py::arg("which") = "major",
                 py::arg("reset") = false);
    cls_axes_1.def("ticklabel_format",
                 [](PyAxes& a, const std::string& axis,
                    const std::string& style,
                    std::pair<int, int> scilimits, bool useOffset,
                    bool useMathText) {
                     a.ax->ticklabelFormat(axis, style, scilimits, useOffset,
                                           useMathText);
                 },
                 py::arg("axis") = "both", py::arg("style") = "",
                 py::arg("scilimits") = std::pair<int, int>{-5, 6},
                 py::arg("useOffset") = true, py::arg("useMathText") = false);
    cls_axes_1.def("minorticks_on", [](PyAxes& a) { a.ax->minorticksOn(); });
    cls_axes_1.def("minorticks_off", [](PyAxes& a) { a.ax->minorticksOff(); });
            // ── mpl date axes ──
    cls_axes_1.def("xaxis_date",
                 [](PyAxes& a, const py::object& tz) { a.ax->xaxis_date(); },
                 py::arg("tz") = py::none());
    cls_axes_1.def("yaxis_date",
                 [](PyAxes& a, const py::object& tz) { a.ax->yaxis_date(); },
                 py::arg("tz") = py::none());
    cls_axes_1.def("plot_date",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const std::string& fmt, bool xdate, bool ydate,
                    const py::object& color) {
                     bool xd = false, yd = false;
                     auto xv = toFloats(x, &xd), yv = toFloats(y, &yd);
                     if (xdate || xd) a.ax->xaxis_date();
                     if (ydate || yd) a.ax->yaxis_date();
                     // mpl plot_date defaults to markers-only.
                     plot::Series2D s;
                     s.points.reserve(xv.size());
                     for (size_t i = 0; i < xv.size(); ++i)
                         s.points.push_back({xv[i],
                                             i < yv.size() ? yv[i] : 0.0f});
                     if (auto c = parseColor(color); c.a > 0) s.color = c;
                     applyFmt(s, fmt);
                     auto* p = a.ax->addPlot(
                         std::make_unique<plot::LinePlot>(std::move(s)));
                     a.ax->touch();
                     py::list out;
                     out.append(wrapArtist(a.owner, a.ax, p));
                     return out;
                 },
                 py::arg("x"), py::arg("y"), py::arg("fmt") = "o",
                 py::arg("xdate") = true, py::arg("ydate") = false,
                 py::arg("color") = py::none());
            // ── text / annotate (mpl ax.text / ax.annotate) ──
}

} // namespace vpbind

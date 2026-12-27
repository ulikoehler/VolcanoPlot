// axes bindings — generated part 06
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_006(py::class_<PyAxes>& cls_axes_1, py::module_& m) {
    cls_axes_1.def("set_picker",
                 [](PyAxes& a, const py::object& p) {
                     if (p.is_none()) {
                         a.ax->setPicker(std::nullopt);
                     } else if (py::isinstance<py::bool_>(p)) {
                         a.ax->setPicker(p.cast<bool>()
                                             ? std::optional<float>(0.0f)
                                             : std::optional<float>{});
                     } else {
                         a.ax->setPicker(float(p.cast<double>()));
                     }
                 },
                 py::arg("p"));
    cls_axes_1.def("pickable", [](const PyAxes& a) { return a.ax->pickable(); });
    cls_axes_1.def("get_pickradius",
                 [](const PyAxes& a) { return a.ax->pickradius(); });
    cls_axes_1.def("set_pickradius",
                 [](PyAxes& a, float r) { a.ax->setPickradius(r); },
                 py::arg("pickradius"));
            // ── mpl navigation / layout bookkeeping ──
    cls_axes_1.def_property_readonly("axison",
                 [](const PyAxes& a) { return a.ax->axison(); });
    cls_axes_1.def("set_axisbelow",
                 [](PyAxes& a, const py::object& v) {
                     // mpl accepts True/False/'line' ('line' == True).
                     bool on = py::isinstance<py::str>(v)
                                   ? v.cast<std::string>() == "line"
                                   : v.cast<bool>();
                     a.ax->style().axisBelow = on;
                     a.ax->touch();
                 },
                 py::arg("b"));
    cls_axes_1.def("get_axisbelow",
                 [](const PyAxes& a) { return a.ax->style().axisBelow; });
    cls_axes_1.def("set_navigate",
                 [](PyAxes& a, bool v) { a.ax->setNavigate(v); },
                 py::arg("b"));
    cls_axes_1.def("get_navigate",
                 [](const PyAxes& a) { return a.ax->navigate(); });
    cls_axes_1.def("set_navigate_mode",
                 [](PyAxes& a, const py::object& m) {
                     a.ax->setNavigateMode(
                         m.is_none() ? "" : m.cast<std::string>());
                 },
                 py::arg("mode"));
    cls_axes_1.def("get_navigate_mode",
                 [](const PyAxes& a) -> py::object {
                     const auto& m = a.ax->navigateMode();
                     if (m.empty()) return py::object(py::none());
                     return py::cast(m);
                 });
    cls_axes_1.def("set_in_layout",
                 [](PyAxes& a, bool v) { a.ax->setInLayout(v); },
                 py::arg("in_layout"));
    cls_axes_1.def("get_in_layout",
                 [](const PyAxes& a) { return a.ax->inLayout(); });
    cls_axes_1.def("can_zoom", [](const PyAxes&) { return true; });
    cls_axes_1.def("can_pan", [](const PyAxes&) { return true; });
            // ── mpl hit-testing ──
    cls_axes_1.def("contains_point",
                 [](const PyAxes& a, const py::object& pt) {
                     ensureLayout(*a.owner);
                     auto p = pt.cast<std::pair<double, double>>();
                     return a.ax->containsPoint(
                         {float(p.first), float(p.second)});
                 },
                 py::arg("point"));
    cls_axes_1.def("contains",
                 [](const PyAxes& a, const py::object& mouseevent) {
                     // mpl MouseEvent has .x/.y in display px.
                     ensureLayout(*a.owner);
                     float x = float(mouseevent.attr("x").cast<double>());
                     float y = float(mouseevent.attr("y").cast<double>());
                     return py::make_tuple(a.ax->contains({x, y}),
                                           py::dict());
                 },
                 py::arg("mouseevent"));
    cls_axes_1.def("in_axes",
                 [](const PyAxes& a, const py::object& mouseevent) {
                     ensureLayout(*a.owner);
                     float x = float(mouseevent.attr("x").cast<double>());
                     float y = float(mouseevent.attr("y").cast<double>());
                     return a.ax->containsPoint({x, y});
                 },
                 py::arg("mouseevent"));
    cls_axes_1.def("hitlist",
                 [](const PyAxes& a, const py::object& mouseevent) {
                     // mpl Axes.hitlist — artists under the pointer.
                     ensureLayout(*a.owner);
                     float x = float(mouseevent.attr("x").cast<double>());
                     float y = float(mouseevent.attr("y").cast<double>());
                     auto frac = a.ax->canvasToFraction({x, y});
                     auto data = a.ax->fractionToData(frac);
                     py::list out;
                     for (auto* p : a.ax->pick(data))
                         out.append(wrapArtist(a.owner, a.ax,
                                               const_cast<plot::IPlot*>(p)));
                     return out;
                 },
                 py::arg("mouseevent"));
            // ── mpl aspect/box geometry ──
    cls_axes_1.def("get_adjustable",
                 [](const PyAxes& a) {
                     return a.ax->adjustable() == plot::Adjustable::Box
                                ? "box" : "datalim";
                 });
    cls_axes_1.def("set_adjustable",
                 [](PyAxes& a, const std::string& adj) {
                     if (adj != "box" && adj != "datalim")
                         throw std::invalid_argument(
                             "adjustable must be 'box' or 'datalim'");
                     a.ax->setAdjustable(adj == "box" ? plot::Adjustable::Box
                                                      : plot::Adjustable::DataLim);
                 },
                 py::arg("adjustable"));
    cls_axes_1.def("get_anchor", [](const PyAxes& a) {
                if (!a.ax->anchorName().empty()) return a.ax->anchorName();
                return std::string("C");
            });
    cls_axes_1.def("set_anchor",
                 [](PyAxes& a, const py::object& anchor) {
                     static const std::unordered_map<
                         std::string, std::pair<float, float>> m = {
                         {"C", {0.5f, 0.5f}}, {"SW", {0, 0}},
                         {"S", {0.5f, 0}}, {"SE", {1, 0}}, {"E", {1, 0.5f}},
                         {"NE", {1, 1}}, {"N", {0.5f, 1}}, {"NW", {0, 1}},
                         {"W", {0, 0.5f}}};
                     if (py::isinstance<py::str>(anchor)) {
                         auto s = anchor.cast<std::string>();
                         auto it = m.find(s);
                         if (it == m.end())
                             throw std::invalid_argument("Bad anchor " + s);
                         a.ax->setAnchor(it->second.first, it->second.second,
                                         s);
                     } else {
                         auto p = anchor.cast<std::pair<float, float>>();
                         a.ax->setAnchor(p.first, p.second, "");
                     }
                 },
                 py::arg("anchor"));
    cls_axes_1.def("get_box_aspect",
                 [](const PyAxes& a) -> py::object {
                     if (auto v = a.ax->boxAspect()) return py::float_(*v);
                     return py::none();
                 });
    cls_axes_1.def("set_box_aspect",
                 [](PyAxes& a, const py::object& aspect) {
                     a.ax->setBoxAspect(
                         aspect.is_none()
                             ? std::optional<float>{}
                             : std::optional<float>(aspect.cast<float>()));
                 },
                 py::arg("aspect") = py::none());
    cls_axes_1.def("apply_aspect",
                 [](PyAxes& a, const py::object&) {
                     a.ax->applyAspect();
                 },
                 py::arg("position") = py::none());
    cls_axes_1.def("get_data_ratio",
                 [](const PyAxes& a) { return a.ax->dataRatio(); });
    cls_axes_1.def("get_data_ratio_log",
                 [](const PyAxes& a) { return a.ax->dataRatioLog(); });
            // ── mpl shared-axis introspection ──
    cls_axes_1.def("get_shared_x_axes",
                 [](const PyAxes& a) {
                     return PyGrouperView{a.owner, a.ax, true};
                 });
    cls_axes_1.def("get_shared_y_axes",
                 [](const PyAxes& a) {
                     return PyGrouperView{a.owner, a.ax, false};
                 });
            // ── mpl axes locator bookkeeping ──
    cls_axes_1.def("get_axes_locator",
                 [](const PyAxes& a) -> py::object {
                     auto it = a.owner->axesLocators_.find(a.ax);
                     if (it == a.owner->axesLocators_.end())
                         return py::none();
                     return it->second.locator;
                 });
    cls_axes_1.def("set_axes_locator",
                 [](PyAxes& a, const py::object& locator) {
                     if (locator.is_none())
                         a.owner->axesLocators_.erase(a.ax);
                     else
                         a.owner->axesLocators_[a.ax] =
                             {locator, a.owner};
                 },
                 py::arg("locator"));
            // ── mpl transforms convenience ──
    cls_axes_1.def("get_xaxis_transform",
                 [](const PyAxes& a, const py::object& which) {
                     (void)which;
                     return plot::blendedTransformFactory(
                         a.ax->transData(), a.ax->transAxes());
                 },
                 py::arg("which") = "grid");
    cls_axes_1.def("get_yaxis_transform",
                 [](const PyAxes& a, const py::object& which) {
                     (void)which;
                     return plot::blendedTransformFactory(
                         a.ax->transAxes(), a.ax->transData());
                 },
                 py::arg("which") = "grid");
    cls_axes_1.def("get_transform",
                 [](const PyAxes& a) { return a.ax->transData(); });
    cls_axes_1.def("is_transform_set", [](const PyAxes&) { return true; });
            // ── mpl pan/zoom navigation ──
    cls_axes_1.def("start_pan",
                 [](PyAxes& a, float x, float y, int button) {
                     ensureLayout(*a.owner);
                     a.ax->startPan(x, y);
                 },
                 py::arg("x"), py::arg("y"), py::arg("button"));
    cls_axes_1.def("drag_pan",
                 [](PyAxes& a, int button, const py::object& key,
                    float x, float y) {
                     a.ax->dragPan(button,
                                   key.is_none() ? "" : key.cast<std::string>(),
                                   x, y);
                 },
                 py::arg("button"), py::arg("key"), py::arg("x"), py::arg("y"));
    cls_axes_1.def("end_pan", [](PyAxes& a) { a.ax->endPan(); });
            // ── mpl legend/subplotspec/data-limit introspection ──
    cls_axes_1.def("get_legend",
                 [](PyAxes& a) -> py::object {
                     if (!a.ax->style().legend.visible)
                         return py::none();
                     return py::cast(PyLegend{a.owner, a.ax});
                 });
    cls_axes_1.def("get_subplotspec",
                 [](PyAxes& a) -> py::object {
                     auto s = a.ax->subplotSpec();
                     if (!s) return py::none();
                     return py::cast(PySubplotSpec{
                         a.owner, *s,
                         s->grid
                             ? std::make_shared<PyGridSpec>(
                                   PyGridSpec{a.owner,
                                              gridRef(a.owner, s->grid),
                                              nullptr})
                             : nullptr});
                 });
    cls_axes_1.def("set_subplotspec",
                 [](PyAxes& a, const PySubplotSpec& s) {
                     a.owner->fig().setAxesSubplotSpec(a.ax, s.spec);
                     ensureLayout(*a.owner);
                 },
                 py::arg("subplotspec"));
    cls_axes_1.def("get_gridspec",
                 [](PyAxes& a) -> py::object {
                     auto s = a.ax->subplotSpec();
                     if (!s || !s->grid) return py::none();
                     return py::cast(PyGridSpec{a.owner,
                                                gridRef(a.owner, s->grid),
                                                nullptr});
                 });
    cls_axes_1.def("get_ignore_existing_data_limits",
                 [](const PyAxes& a) {
                     return a.ax->ignoreExistingDataLimits;
                 });
    cls_axes_1.def("set_ignore_existing_data_limits",
                 [](PyAxes& a, bool b) {
                     a.ax->ignoreExistingDataLimits = b;
                 },
                 py::arg("b"));
            // ── mpl artist containers ──
    cls_axes_1.def("add_line",
                 [](PyAxes& a, PyLine2D& l) -> PyLine2D {
                     // mpl add_line: attach a (detached) Line2D to the axes.
                     if (l.owned) {
                         l.line = static_cast<plot::LinePlot*>(
                             a.ax->addPlot(l.owned));
                         l.owned.reset();
                     } else if (l.line->owner() &&
                                l.line->owner() != a.ax) {
                         // mpl keeps it on the old axes too; we move it.
                         if (auto o = l.line->owner()->removePlot(l.line)) {
                             l.line = static_cast<plot::LinePlot*>(
                                 a.ax->addPlot(std::move(o)));
                         }
                     }
                     return l;
                 },
                 py::arg("line"));
}

} // namespace vpbind

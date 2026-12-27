// axes bindings — generated part 05
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_005(py::class_<PyAxes>& cls_axes_1, py::module_& m) {
    cls_axes_1.def("get_yticklines",
                 [](const PyAxes& a, bool minor) {
                     auto locs = axisTickLocs(*a.ax, false, minor);
                     std::vector<PyTickLine> out;
                     for (float l : locs)
                         out.push_back({a.owner, a.ax, false, minor,
                                        false, l});
                     return out;
                 },
                 py::arg("minor") = false);
    cls_axes_1.def("get_xgridlines",
                 [](const PyAxes& a) {
                     auto locs = axisTickLocs(*a.ax, true, false);
                     std::vector<PyTickLine> out;
                     for (float l : locs)
                         out.push_back({a.owner, a.ax, true, false, true,
                                        l});
                     return out;
                 });
    cls_axes_1.def("get_ygridlines",
                 [](const PyAxes& a) {
                     auto locs = axisTickLocs(*a.ax, false, false);
                     std::vector<PyTickLine> out;
                     for (float l : locs)
                         out.push_back({a.owner, a.ax, false, false, true,
                                        l});
                     return out;
                 });
    cls_axes_1.def("get_xscale",
                 [](const PyAxes& a) {
                     return scaleKindName(a.ax->xscale().kind);
                 });
    cls_axes_1.def("get_yscale",
                 [](const PyAxes& a) {
                     return scaleKindName(a.ax->yscale().kind);
                 });
    cls_axes_1.def("get_aspect",
                 [](const PyAxes& a) {
                     using AM = plot::AspectMode;
                     return a.ax->aspect() == AM::Equal ? "equal" : "auto";
                 });
    cls_axes_1.def("get_position",
                 [](const PyAxes& a, const py::object&, bool) {
                     // mpl Bbox: figure-fraction box, Y-up.
                     ensureLayout(*a.owner);
                     auto ext = a.owner->backend()->extent();
                     const auto& r = a.ax->rect;
                     float w = std::max(float(ext.width), 1.0f);
                     float h = std::max(float(ext.height), 1.0f);
                     double x0 = double(r.x) / w;
                     double y0 = 1.0 - double(r.y + r.height) / h;
                     return PyBbox{x0, y0,
                                   x0 + double(r.width) / w,
                                   y0 + double(r.height) / h};
                 },
                 py::arg("original") = py::none(),
                 py::arg("for_layout_only") = false);
    cls_axes_1.def("set_position",
                 [](PyAxes& a, const py::object& pos,
                    const std::string& which) {
                     // mpl set_position(pos, which='active'): pos is a Bbox
                     // or [x0, y0, w, h] in figure fraction.
                     (void)which;
                     double x0, y0, w, h;
                     if (py::isinstance<PyBbox>(pos)) {
                         const auto& b = pos.cast<const PyBbox&>();
                         x0 = b.x0; y0 = b.y0;
                         w = b.x1 - b.x0; h = b.y1 - b.y0;
                     } else {
                         auto v = pos.cast<std::vector<double>>();
                         if (v.size() != 4)
                             throw std::invalid_argument(
                                 "position must be a Bbox or [x0,y0,w,h]");
                         x0 = v[0]; y0 = v[1]; w = v[2]; h = v[3];
                     }
                     a.owner->fig().setAxesFraction(
                         a.ax, float(x0), float(y0), float(w), float(h));
                     ensureLayout(*a.owner);
                 },
                 py::arg("pos"), py::arg("which") = "active");
    cls_axes_1.def("get_xmargin",
                 [](const PyAxes& a) { return a.ax->marginX(); });
    cls_axes_1.def("get_ymargin",
                 [](const PyAxes& a) { return a.ax->marginY(); });
    cls_axes_1.def("set_xmargin",
                 [](PyAxes& a, float m) { a.ax->setXMargin(m); },
                 py::arg("m"));
    cls_axes_1.def("set_ymargin",
                 [](PyAxes& a, float m) { a.ax->setYMargin(m); },
                 py::arg("m"));
            // ── mpl data/view limits introspection ──
    cls_axes_1.def_property_readonly("dataLim",
                 [](const PyAxes& a) {
                     auto v = a.ax->dataLim();
                     return PyBbox{v.x.min, v.y.min, v.x.max, v.y.max};
                 });
    cls_axes_1.def_property_readonly("viewLim",
                 [](const PyAxes& a) {
                     const auto& v = a.ax->viewport();
                     return PyBbox{v.x.min, v.y.min, v.x.max, v.y.max};
                 });
    cls_axes_1.def("update_datalim",
                 [](PyAxes& a, const py::object& xys, bool updatex,
                    bool updatey) {
                     std::vector<plot::Point2D> pts;
                     for (auto item : py::reinterpret_borrow<py::sequence>(xys)) {
                         auto p = item.cast<std::pair<double, double>>();
                         pts.push_back({float(p.first), float(p.second)});
                     }
                     a.ax->updateDataLim(pts, updatex, updatey);
                 },
                 py::arg("xys"), py::arg("updatex") = true,
                 py::arg("updatey") = true);
    cls_axes_1.def_property("ignore_existing_data_limits",
                 [](const PyAxes& a) {
                     return a.ax->ignoreExistingDataLimits;
                 },
                 [](PyAxes& a, bool v) {
                     a.ax->ignoreExistingDataLimits = v;
                     if (v) a.ax->touch();
                 });
    cls_axes_1.def_property_readonly("sticky_edges",
                 [](PyAxes& a) {
                     return PyStickyEdges{
                         a.owner,
                         {&a.ax->stickyEdges, [](plot::StickyEdges*) {}}};
                 });
            // ── mpl Axes bounding boxes ──
    cls_axes_1.def_property_readonly("bbox",
                 [](const PyAxes& a) {
                     // mpl ax.bbox: axes rect in figure pixels (canvas Y-down).
                     ensureLayout(*a.owner);
                     auto ext = a.owner->backend()->extent();
                     const auto& r = a.ax->rect;
                     return PyBbox{double(r.x),
                                   double(ext.height) - r.y - r.height,
                                   double(r.x + r.width),
                                   double(ext.height) - r.y};
                 });
    cls_axes_1.def("get_window_extent",
                 [](const PyAxes& a, const py::object&) {
                     // mpl Axes.get_window_extent — axes patch in display px.
                     ensureLayout(*a.owner);
                     auto ext = a.owner->backend()->extent();
                     const auto& r = a.ax->rect;
                     return PyBbox{double(r.x),
                                   double(ext.height) - r.y - r.height,
                                   double(r.x + r.width),
                                   double(ext.height) - r.y};
                 },
                 py::arg("renderer") = py::none());
    cls_axes_1.def("get_tightbbox",
                 [](const PyAxes& a, const py::object&, bool,
                    const py::object&, bool) {
                     // mpl Axes.get_tightbbox — axes rect union the axes'
                     // decorators (tick labels, axis labels, title).
                     // Approximated from tick/label metrics.
                     ensureLayout(*a.owner);
                     auto ext = a.owner->backend()->extent();
                     const auto& r = a.ax->rect;
                     double dpi = a.owner->fig().style().dpi;
                     auto pt2px = [&](double pt) { return pt * dpi / 72.0; };
                     const auto& xs = a.ax->style().xAxis;
                     const auto& ys = a.ax->style().yAxis;
                     double below = 0, left = 0, above = 0, right = 0;
                     if (a.ax->axison()) {
                         const auto& xf = a.ax->xFurniture();
                         const auto& yf = a.ax->yFurniture();
                         if (xf.labelsNear)
                             below += pt2px(xs.tickFont.size * 1.3 +
                                            xs.ticks.majorSize +
                                            xs.ticks.majorPad);
                         if (xf.labelsFar)
                             above += pt2px(xs.tickFont.size * 1.3 +
                                            xs.ticks.majorSize +
                                            xs.ticks.majorPad);
                         if (yf.labelsNear)
                             left += pt2px(ys.tickFont.size * 3.0 +
                                           ys.ticks.majorSize +
                                           ys.ticks.majorPad);
                         if (yf.labelsFar)
                             right += pt2px(ys.tickFont.size * 3.0 +
                                            ys.ticks.majorSize +
                                            ys.ticks.majorPad);
                         if (!xs.label.empty())
                             (xf.labelFar ? above : below) +=
                                 pt2px(xs.labelFont.size * 1.5 + xs.labelPad);
                         if (!ys.label.empty())
                             (yf.labelFar ? right : left) +=
                                 pt2px(ys.labelFont.size * 1.5 + ys.labelPad);
                         if (!a.ax->style().title.text.empty())
                             above += pt2px(a.ax->style().title.font.size *
                                            1.4 + a.ax->style().title.pad);
                     }
                     double y0 = double(ext.height) - r.y - r.height;
                     return PyBbox{double(r.x) - left, y0 - above,
                                   double(r.x + r.width) + right,
                                   y0 + r.height + below};
                 },
                 py::arg("renderer") = py::none(),
                 py::arg("call_axes_locator") = true,
                 py::arg("bbox_extra_artists") = py::none(),
                 py::arg("for_layout_only") = false);
    cls_axes_1.def("get_default_bbox_extra_artists",
                 [](const PyAxes& a) {
                     py::list out;
                     for (auto& t : a.ax->texts())
                         if (!t.detached)
                             out.append(py::cast(PyText{a.owner, a.ax, &t}));
                     return out;
                 });
            // ── mpl artist state on the axes ──
    cls_axes_1.def_property_readonly("figure",
                 [](const PyAxes& a) { return a.owner; });
    cls_axes_1.def_property_readonly("axes",
                 [](const PyAxes& a) { return a; });
    cls_axes_1.def("get_figure",
                 [](const PyAxes& a) { return a.owner; });
    cls_axes_1.def("set_figure",
                 [](PyAxes& a, const std::shared_ptr<PyFigure>& fig) {
                     // mpl Artist.set_figure: move the axes to `fig`.
                     if (a.owner.get() == fig.get()) return;
                     auto o = a.owner->fig().removeAxes(a.ax);
                     if (!o)
                         throw std::runtime_error(
                             "axes is not attached to a figure");
                     a.ax = fig->fig().attachAxes(std::move(o));
                     a.owner = fig;
                 },
                 py::arg("fig"));
    cls_axes_1.def("get_visible", [](const PyAxes& a) { return a.ax->visible(); });
    cls_axes_1.def("set_visible",
                 [](PyAxes& a, bool v) { a.ax->setVisible(v); },
                 py::arg("b"));
    cls_axes_1.def("get_zorder", [](const PyAxes& a) { return a.ax->zorder(); });
    cls_axes_1.def("set_zorder",
                 [](PyAxes& a, float z) { a.ax->setZorder(z); },
                 py::arg("level"));
    cls_axes_1.def("get_alpha",
                 [](const PyAxes& a) -> py::object {
                     if (auto v = a.ax->alpha()) return py::float_(*v);
                     return py::none();
                 });
    cls_axes_1.def("set_alpha",
                 [](PyAxes& a, const py::object& v) {
                     a.ax->setAlpha(v.is_none()
                                      ? std::optional<float>{}
                                      : std::optional<float>(v.cast<float>()));
                 },
                 py::arg("alpha"));
    cls_axes_1.def("get_gid", [](const PyAxes& a) { return a.ax->gid(); });
    cls_axes_1.def("set_gid",
                 [](PyAxes& a, const std::string& g) { a.ax->setGid(g); },
                 py::arg("gid"));
    cls_axes_1.def("get_url", [](const PyAxes& a) { return a.ax->url(); });
    cls_axes_1.def("set_url",
                 [](PyAxes& a, const std::string& u) { a.ax->setUrl(u); },
                 py::arg("url"));
    cls_axes_1.def("get_snap",
                 [](const PyAxes& a) -> py::object {
                     if (auto v = a.ax->snap()) return py::bool_(*v);
                     return py::none();
                 });
    cls_axes_1.def("set_snap",
                 [](PyAxes& a, const py::object& v) {
                     a.ax->setSnap(v.is_none()
                                       ? std::optional<bool>{}
                                       : std::optional<bool>(v.cast<bool>()));
                 },
                 py::arg("snap"));
    cls_axes_1.def("get_rasterized",
                 [](const PyAxes& a) { return a.ax->rasterized(); });
    cls_axes_1.def("set_rasterized",
                 [](PyAxes& a, bool v) { a.ax->setRasterized(v); },
                 py::arg("rasterized"));
    cls_axes_1.def("get_animated",
                 [](const PyAxes& a) { return a.ax->animated(); });
    cls_axes_1.def("set_animated",
                 [](PyAxes& a, bool v) { a.ax->setAnimated(v); },
                 py::arg("b"));
    cls_axes_1.def_property_readonly("mouseover",
                 [](const PyAxes& a) { return a.ax->mouseover(); });
    cls_axes_1.def("set_mouseover",
                 [](PyAxes& a, bool v) { a.ax->setMouseover(v); },
                 py::arg("b"));
    cls_axes_1.def("get_picker",
                 [](const PyAxes& a) -> py::object {
                     if (auto v = a.ax->picker()) return py::float_(*v);
                     return py::none();
                 });
}

} // namespace vpbind

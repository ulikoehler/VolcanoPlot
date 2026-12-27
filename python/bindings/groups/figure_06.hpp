// figure bindings — generated part 06
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void figure_006(py::class_<PyCollection>& pathCollCls) {
    pathCollCls.def("set_sizes",
             [](PyCollection& c, const py::object& s) {
                 // mpl sizes are marker areas in pt²; native sizes_ are
                 // marker diameters in px.
                 const float k = (c.ax && c.ax->figure()
                                      ? c.ax->figure()->dpi() : 100.0f)
                                 / 72.0f;
                 auto v = toFloats(s);
                 for (auto& d : v) d = std::sqrt(std::max(d, 0.0f)) * k;
                 c.scatter->setSizes(std::move(v));
             },
             py::arg("sizes"));
    pathCollCls.def("get_sizes",
             [](const PyCollection& c) {
                 // Convert stored px diameters back to mpl pt² areas.
                 const float inv = 72.0f / (c.ax && c.ax->figure()
                                                ? c.ax->figure()->dpi()
                                                : 100.0f);
                 auto v = c.scatter->sizes();
                 for (auto& d : v) {
                     d *= inv;
                     d *= d;
                 }
                 return v;
             });
    pathCollCls.def("set_facecolor",
             [](PyCollection& c, const py::object& col) {
                 // mpl: facecolor replaces explicit per-point colors.
                 c.scatter->colors_.clear();
                 if (auto p = parseColor(col); p.a > 0)
                     c.scatter->series().color = p;
                 c.owner->fig().markStale();
             },
             py::arg("c"));
    pathCollCls.def("set_edgecolor",
             [](PyCollection& c, const py::object& col) {
                 c.scatter->series().markerEdgeColor = parseColor(col);
                 c.owner->fig().markStale();
             },
             py::arg("c"));
    pathCollCls.def("set_offsets",
             [](PyCollection& c, const py::object& offs) {
                 // mpl PathCollection.set_offsets(offsets): Nx2 array.
                 std::vector<plot::Point2D> pts;
                 for (const auto h : py::cast<py::sequence>(offs)) {
                     auto p = toFloats(
                         py::reinterpret_borrow<py::object>(h));
                     if (p.size() >= 2) pts.push_back({p[0], p[1]});
                 }
                 c.scatter->setOffsets(std::move(pts));
                 c.owner->fig().markStale();
             },
             py::arg("offsets"));
    pathCollCls.def("get_offsets",
             [](const PyCollection& c) {
                 py::list out;
                 for (const auto& p : c.scatter->series().points)
                     out.append(py::make_tuple(p.x, p.y));
                 return out;
             });
        // mpl get_facecolors: resolved RGBA array — explicit colors_
        // when set, else cmap(norm(array)), else the series color.
    pathCollCls.def("get_facecolors",
             [](const PyCollection& c) {
                 if (!c.scatter->colors_.empty())
                     return colorsToPy(c.scatter->colors_);
                 if (!c.scatter->array_.empty()) {
                     auto nrm = c.scatter->norm();
                     const auto* cm = c.scatter->cmap();
                     py::list out;
                     for (const float v : c.scatter->array_)
                         out.append(colorToPy(cm->sample(
                             nrm ? (*nrm)(v) : v)));
                     return out;
                 }
                 return colorsToPy({c.scatter->series().resolvedColor()});
             });
    pathCollCls.def("set_facecolors",
             [](PyCollection& c, const py::object& col) {
                 c.scatter->colors_ = toColorVec(col);
                 c.owner->fig().markStale();
             },
             py::arg("c"));
    pathCollCls.def("get_edgecolors",
             [](const PyCollection& c) {
                 if (c.scatter->series().markerEdgeColor)
                     return colorsToPy(
                         {*c.scatter->series().markerEdgeColor});
                 // mpl edgecolors='face' → edges track faces.
                 if (!c.scatter->colors_.empty())
                     return colorsToPy(c.scatter->colors_);
                 return colorsToPy({});
             });
    pathCollCls.def("set_edgecolors",
             [](PyCollection& c, const py::object& col) {
                 // mpl 'face' → edges track the face colors.
                 if (py::isinstance<py::str>(col) &&
                     col.cast<std::string>() == "face") {
                     c.scatter->series().markerEdgeColor = std::nullopt;
                 } else if (auto v = toColorVec(col); !v.empty()) {
                     c.scatter->series().markerEdgeColor = v.front();
                 }
                 c.owner->fig().markStale();
             },
             py::arg("c"));
    pathCollCls.def("set_color",
             [](PyCollection& c, const py::object& col) {
                 c.scatter->colors_ = toColorVec(col);
                 if (!c.scatter->colors_.empty())
                     c.scatter->series().markerEdgeColor =
                         c.scatter->colors_.front();
                 c.owner->fig().markStale();
             },
             py::arg("c"));
    pathCollCls.def("get_linewidths",
             [](const PyCollection& c) {
                 // markerEdgeWidth is stored in points — mpl units.
                 py::list out;
                 out.append(c.scatter->series().markerEdgeWidth);
                 return out;
             });
    pathCollCls.def("set_linewidths",
             [](PyCollection& c, const py::object& w) {
                 // mpl linewidths are points — same unit as the native
                 // markerEdgeWidth (converted at render time).
                 if (py::isinstance<py::int_>(w) ||
                     py::isinstance<py::float_>(w)) {
                     c.scatter->series().markerEdgeWidth =
                         w.cast<float>();
                 } else if (const auto v = toFloats(w); !v.empty())
                     c.scatter->series().markerEdgeWidth = v[0];
                 c.owner->fig().markStale();
             },
             py::arg("linewidths"));
    pathCollCls.def("legend_elements",
             [](const PyCollection&) {
                 return py::make_tuple(py::list(), py::list());
             });
    pathCollCls.def("set_visible",
             [](PyCollection& c, bool v) {
                 c.scatter->visible = v; c.owner->fig().markStale();
             }, py::arg("b"));
    pathCollCls.def("get_visible",
             [](const PyCollection& c) { return c.scatter->visible; });
    pathCollCls.def("set_zorder",
             [](PyCollection& c, float z) {
                 c.scatter->zorder = z; c.owner->fig().markStale();
             }, py::arg("level"));
    pathCollCls.def("get_zorder",
             [](const PyCollection& c) { return c.scatter->zorder; });
    pathCollCls.def("set_clip_on",
             [](PyCollection& c, bool v) {
                 c.scatter->clipOn = v; c.owner->fig().markStale();
             }, py::arg("b"));
    pathCollCls.def("get_clip_on",
             [](const PyCollection& c) { return c.scatter->clipOn; });
    pathCollCls.def("set_label",
             [](PyCollection& c, const std::string& s) {
                 c.scatter->series().label = s;
                 c.owner->fig().markStale();
             }, py::arg("s"));
    pathCollCls.def("get_label",
             [](const PyCollection& c) {
                 return c.scatter->series().label;
             });
    pathCollCls.def("set_alpha",
             [](PyCollection& c, float a) {
                 c.scatter->series().alpha = a;
                 c.owner->fig().markStale();
             }, py::arg("a"));
    pathCollCls.def("get_alpha",
             [](const PyCollection& c) {
                 return c.scatter->series().alpha;
             });
    pathCollCls.def("remove", [](PyCollection& c) {
                 if (auto o = detachArtist(*c.owner, c.scatter))
                     c.owned = std::move(o);
             });
}

} // namespace vpbind

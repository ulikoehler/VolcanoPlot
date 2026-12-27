// axes bindings — generated part 04
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_004(py::class_<PyAxes>& cls_axes_1) {
    cls_axes_1.def_property_readonly(
                "xaxis",
                [](PyAxes& a) {
                    PyXAxis x;
                    static_cast<PyAxis&>(x) = PyAxis{a.owner, a.ax, true};
                    return x;
                },
                "mpl ax.xaxis — the XAxis instance.");
    cls_axes_1.def_property_readonly(
                "yaxis",
                [](PyAxes& a) {
                    PyYAxis y;
                    static_cast<PyAxis&>(y) = PyAxis{a.owner, a.ax, false};
                    return y;
                },
                "mpl ax.yaxis — the YAxis instance.");
    cls_axes_1.def("get_xaxis",
                 [](PyAxes& a) {
                     PyXAxis x;
                     static_cast<PyAxis&>(x) = PyAxis{a.owner, a.ax, true};
                     return x;
                 },
                 "mpl Axes.get_xaxis → the XAxis instance.");
    cls_axes_1.def("get_yaxis",
                 [](PyAxes& a) {
                     PyYAxis y;
                     static_cast<PyAxis&>(y) = PyAxis{a.owner, a.ax, false};
                     return y;
                 },
                 "mpl Axes.get_yaxis → the YAxis instance.");
            // mpl set_xaxis/set_yaxis swap the axis object; we keep the
            // per-axis config on the Axes so this is a no-op placeholder
            // for API compatibility.
    cls_axes_1.def("set_xaxis", [](PyAxes&, const py::object&) {});
    cls_axes_1.def("set_yaxis", [](PyAxes&, const py::object&) {});
            // mpl bound transforms: transData / transAxes. The aliasing
            // shared_ptr keeps both the transform node and the owning
            // figure alive.
    cls_axes_1.def_property_readonly("transData",
                [](PyAxes& a) {
                    auto t = plot::transData(*a.ax);
                    return std::shared_ptr<plot::Transform>(
                        t.get(), [t, o = a.owner](plot::Transform*) {});
                });
    cls_axes_1.def_property_readonly("transAxes",
                [](PyAxes& a) {
                    auto t = plot::transAxes(*a.ax);
                    return std::shared_ptr<plot::Transform>(
                        t.get(), [t, o = a.owner](plot::Transform*) {});
                });
    cls_axes_1.def("grid",
                 [](PyAxes& a, bool on, const std::string& which,
                    const std::string& axis) {
                     a.ax->grid(on, which, axis);
                 },
                 py::arg("on") = true, py::arg("which") = "major",
                 py::arg("axis") = "both");
    cls_axes_1.def("legend",
                 [](PyAxes& a, py::args args, py::kwargs kw) {
                     auto& ls = a.ax->legend();
                     py::dict kwd = kw ? py::dict(kw) : py::dict();
                     // mpl positional forms: legend(labels),
                     // legend(handles, labels).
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
                     applyLegendKwargs(ls, kwd, a.ax->style().faceColor,
                                       a.ax->style().edgeColor);
                     PyLegend leg{a.owner, a.ax};
                     if (kwd.contains("handles"))
                         for (auto h : kwd["handles"].cast<py::sequence>())
                             leg.origHandles.append(
                                 py::reinterpret_borrow<py::object>(h));
                     return leg;
                 });
            // ── mpl axis() / aspect / margins / inversion ──
    cls_axes_1.def("axis",
                 [](PyAxes& a, const py::object& arg) {
                     if (arg.is_none()) return;
                     if (py::isinstance<py::str>(arg)) {
                         auto s = arg.cast<std::string>();
                         if (!a.ax->axis(s))
                             throw std::invalid_argument(
                                 "unknown axis() arg '" + s + "'");
                         return;
                     }
                     auto lims = arg.cast<std::vector<float>>();
                     if (lims.size() != 4)
                         throw std::invalid_argument(
                             "axis([xmin, xmax, ymin, ymax])");
                     a.ax->axis(lims[0], lims[1], lims[2], lims[3]);
                 },
                 py::arg("arg") = py::none(),
                 "mpl ax.axis(): 'off'/'on'/'equal'/'scaled'/'tight'/'auto' "
                 "or [xmin, xmax, ymin, ymax].");
    cls_axes_1.def("set_aspect",
                 [](PyAxes& a, const py::object& aspect) {
                     if (py::isinstance<py::str>(aspect)) {
                         auto s = aspect.cast<std::string>();
                         a.ax->setAspect(s == "equal" ? plot::AspectMode::Equal
                                                      : plot::AspectMode::Auto);
                     } else {
                         // Numeric aspect — only equal/auto modes exist.
                         a.ax->setAspect(aspect.cast<float>() == 1.0f
                                             ? plot::AspectMode::Equal
                                             : plot::AspectMode::Auto);
                     }
                 },
                 py::arg("aspect"));
    cls_axes_1.def("margins",
                 [](PyAxes& a, const py::args& args,
                    const py::kwargs& kw) -> py::object {
                     // mpl Axes.margins(*margins, x=None, y=None, tight=True).
                     if (args.size() > 0 &&
                         (kw.contains("x") || kw.contains("y")))
                         throw py::type_error(
                             "Cannot pass both positional and keyword "
                             "arguments for x and/or y.");
                     if (args.size() > 2)
                         throw py::type_error(
                             "Must pass a single positional argument for all "
                             "margins, or one for each margin (x, y).");
                     py::object x = py::none(), y = py::none();
                     if (kw && kw.contains("x")) x = kw["x"];
                     if (kw && kw.contains("y")) y = kw["y"];
                     if (args.size() == 1) x = y = args[0];
                     else if (args.size() == 2) { x = args[0]; y = args[1]; }
                     if (x.is_none() && y.is_none())
                         return py::make_tuple(a.ax->marginX(),
                                               a.ax->marginY());
                     if (!x.is_none()) a.ax->setXMargin(x.cast<float>());
                     if (!y.is_none()) a.ax->setYMargin(y.cast<float>());
                     return py::none();
                 });
    cls_axes_1.def("invert_xaxis", [](PyAxes& a) { a.ax->invertXAxis(); });
    cls_axes_1.def("invert_yaxis", [](PyAxes& a) { a.ax->invertYAxis(); });
    cls_axes_1.def("set_axis_off", [](PyAxes& a) { a.ax->setAxisOff(); });
    cls_axes_1.def("set_axis_on", [](PyAxes& a) { a.ax->setAxisOn(true); });
    cls_axes_1.def("set_frame_on",
                 [](PyAxes& a, bool on) { a.ax->setFrameOn(on); });
    cls_axes_1.def("get_frame_on",
                 [](PyAxes& a) { return a.ax->frameOn(); });
            // mpl `ax.remove()` — detach the axes from the figure; the
            // handle stays usable (the axes lives on in `owned`).
    cls_axes_1.def("remove", [](PyAxes& a) {
                     if (a.owned) return;
                     if (auto o = a.owner->fig().removeAxes(a.ax))
                         a.owned = std::move(o);
                 });
    cls_axes_1.def("label_outer",
                 [](PyAxes& a, bool removeInnerTicks) {
                     a.ax->labelOuter(removeInnerTicks);
                 },
                 py::arg("remove_inner_ticks") = false);
    cls_axes_1.def("set_xbound",
                 [](PyAxes& a, const py::object& lower, const py::object& upper) {
                     if (!lower.is_none() && !upper.is_none()) {
                         a.ax->setXbound(lower.cast<float>(),
                                         upper.cast<float>());
                         return;
                     }
                     if (lower.is_none() && upper.is_none()) {
                         // mpl set_xbound() form: a (lower, upper) seq is
                         // also legal — handled by callers passing kwargs.
                         return;
                     }
                     a.ax->setXbound(
                         lower.is_none() ? std::optional<float>{}
                                         : std::optional<float>(lower.cast<float>()),
                         upper.is_none() ? std::optional<float>{}
                                         : std::optional<float>(upper.cast<float>()));
                 },
                 py::arg("lower") = py::none(), py::arg("upper") = py::none());
    cls_axes_1.def("set_ybound",
                 [](PyAxes& a, const py::object& lower, const py::object& upper) {
                     a.ax->setYbound(
                         lower.is_none() ? std::optional<float>{}
                                         : std::optional<float>(lower.cast<float>()),
                         upper.is_none() ? std::optional<float>{}
                                         : std::optional<float>(upper.cast<float>()));
                 },
                 py::arg("lower") = py::none(), py::arg("upper") = py::none());
    cls_axes_1.def("locator_params",
                 [](PyAxes& a, const std::string& axis,
                    const py::object& nbins, const py::object& steps,
                    const py::object& integer, const py::object& symmetric,
                    const py::object& prune, const py::object& minNTicks,
                    bool tight) {
                     plot::LocatorParams p;
                     if (!nbins.is_none()) p.nbins = nbins.cast<int>();
                     if (!steps.is_none()) p.steps = toFloats(steps);
                     if (!integer.is_none()) p.integer = integer.cast<bool>();
                     if (!symmetric.is_none())
                         p.symmetric = symmetric.cast<bool>();
                     if (!prune.is_none())
                         p.prune = prune.cast<std::string>();
                     if (!minNTicks.is_none())
                         p.minNTicks = minNTicks.cast<int>();
                     p.tight = tight;
                     a.ax->locatorParams(axis, p);
                 },
                 py::arg("axis") = "both", py::arg("nbins") = py::none(),
                 py::arg("steps") = py::none(), py::arg("integer") = py::none(),
                 py::arg("symmetric") = py::none(), py::arg("prune") = py::none(),
                 py::arg("min_n_ticks") = py::none(), py::arg("tight") = false);
            // ── mpl Axes getters ──
    cls_axes_1.def("get_xlim",
                 [](const PyAxes& a) {
                     auto r = a.ax->viewport().x;
                     return py::make_tuple(r.min, r.max);
                 });
    cls_axes_1.def("get_ylim",
                 [](const PyAxes& a) {
                     auto r = a.ax->viewport().y;
                     return py::make_tuple(r.min, r.max);
                 });
    cls_axes_1.def("get_zlim",
                 [](const PyAxes& a) {
                     auto r = a.ax->viewport().z;
                     return py::make_tuple(r.min, r.max);
                 });
    cls_axes_1.def("get_xbound",
                 [](const PyAxes& a) {
                     auto r = a.ax->viewport().x;
                     return py::make_tuple(std::min(r.min, r.max),
                                           std::max(r.min, r.max));
                 });
    cls_axes_1.def("get_ybound",
                 [](const PyAxes& a) {
                     auto r = a.ax->viewport().y;
                     return py::make_tuple(std::min(r.min, r.max),
                                           std::max(r.min, r.max));
                 });
    cls_axes_1.def("get_title",
                 [](const PyAxes& a) { return a.ax->style().title.text; });
    cls_axes_1.def("get_xlabel",
                 [](const PyAxes& a) { return a.ax->style().xAxis.label; });
    cls_axes_1.def("get_ylabel",
                 [](const PyAxes& a) { return a.ax->style().yAxis.label; });
    cls_axes_1.def("get_xticks",
                 [](const PyAxes& a) {
                     return axisMajorTickLocs(*a.ax, true);
                 });
    cls_axes_1.def("get_yticks",
                 [](const PyAxes& a) {
                     return axisMajorTickLocs(*a.ax, false);
                 });
            // ── mpl Axes tick-label / tick-line / gridline handles ──
    cls_axes_1.def("get_xticklabels",
                 [](const PyAxes& a, bool minor, const py::object& which) {
                     auto locs = axisTickLocs(*a.ax, true, minor);
                     std::vector<PyTickLabel> out;
                     for (size_t i = 0; i < locs.size(); ++i)
                         out.push_back({a.owner, a.ax, true, minor,
                                        int(i), locs[i]});
                     return out;
                 },
                 py::arg("minor") = false, py::arg("which") = py::none());
    cls_axes_1.def("get_yticklabels",
                 [](const PyAxes& a, bool minor, const py::object& which) {
                     auto locs = axisTickLocs(*a.ax, false, minor);
                     std::vector<PyTickLabel> out;
                     for (size_t i = 0; i < locs.size(); ++i)
                         out.push_back({a.owner, a.ax, false, minor,
                                        int(i), locs[i]});
                     return out;
                 },
                 py::arg("minor") = false, py::arg("which") = py::none());
    cls_axes_1.def("get_xticklines",
                 [](const PyAxes& a, bool minor) {
                     auto locs = axisTickLocs(*a.ax, true, minor);
                     std::vector<PyTickLine> out;
                     for (float l : locs)
                         out.push_back({a.owner, a.ax, true, minor,
                                        false, l});
                     return out;
                 },
                 py::arg("minor") = false);
}

} // namespace vpbind

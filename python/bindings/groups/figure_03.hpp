// figure bindings — generated part 03
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void figure_003(py::class_<PyFigure, std::shared_ptr<PyFigure>>& cls_figure_1) {
    cls_figure_1.def("get_axes",
             [](const std::shared_ptr<PyFigure>& f) {
                 py::list out;
                 for (auto* ax : f->fig().allAxes())
                     out.append(py::cast(PyAxes{f, ax}));
                 return out;
             });
        // mpl fig.clf / clear — drop all axes and figure artists.
    cls_figure_1.def("clf",
             [](const std::shared_ptr<PyFigure>& f) {
                 f->fig().clear();
                 f->currentAx_ = nullptr;
                 f->containers_.clear();
                 f->tables_.clear();
             });
    cls_figure_1.def("clear",
             [](const std::shared_ptr<PyFigure>& f) {
                 f->fig().clear();
                 f->currentAx_ = nullptr;
                 f->containers_.clear();
                 f->tables_.clear();
             });
        // mpl fig.gca / sca — per-figure current-axes stack.
    cls_figure_1.def("gca",
             [](const std::shared_ptr<PyFigure>& f) -> py::object {
                 if (f->currentAx_)
                     return py::cast(PyAxes{f, f->currentAx_});
                 auto axs = f->fig().allAxes();
                 if (!axs.empty()) {
                     f->currentAx_ = axs.back();
                     return py::cast(PyAxes{f, axs.back()});
                 }
                 // mpl creates an axes when the figure has none.
                 auto ax = wrapAxes(f, f->fig().addAxes(0, 0));
                 return py::cast(ax);
             });
    cls_figure_1.def("sca",
             [](const std::shared_ptr<PyFigure>& f, PyAxes& a) {
                 if (a.owner != f)
                     throw std::invalid_argument(
                         "sca: axes belongs to a different figure");
                 f->currentAx_ = a.ax;
             },
             py::arg("ax"));
    cls_figure_1.def("delaxes",
             [](PyFigure& f, PyAxes& a) {
                 auto owned = f.fig().removeAxes(a.ax);
                 if (a.ax == f.currentAx_) f.currentAx_ = nullptr;
                 if (owned) a.owned = std::move(owned);
             },
             py::arg("ax"));
        // mpl fig.subplotpars — view over the top-level GridSpec.
    cls_figure_1.def_property_readonly("subplotpars",
             [](const std::shared_ptr<PyFigure>& f) {
                 return PySubplotParams{f};
             });
        // mpl subfigures — fig.subfigures(rows, cols) /
        // add_subfigure(spec).
    cls_figure_1.def("subfigures",
             [](std::shared_ptr<PyFigure> f, uint32_t rows,
                uint32_t cols) {
                 py::list out;
                 for (auto* sf : f->fig().subfigures(rows, cols))
                     out.append(py::cast(
                         PyFigure::subview<PySubFigure>(f, sf)));
                 return out;
             },
             py::arg("nrows") = 1, py::arg("ncols") = 1);
    cls_figure_1.def("add_subfigure",
             [](std::shared_ptr<PyFigure> f, const PySubplotSpec& s) {
                 return PyFigure::subview<PySubFigure>(
                     f, f->fig().addSubfigure(s.spec));
             },
             py::arg("subplotspec"));
    cls_figure_1.def("get_suptitle",
             [](const std::shared_ptr<PyFigure>& f) {
                 return PyTitle{f, nullptr};
             });
    cls_figure_1.def("get_supxlabel",
             [](const std::shared_ptr<PyFigure>& f) {
                 return PyTitle{f, nullptr, PyTitle::Which::SupX};
             });
    cls_figure_1.def("get_supylabel",
             [](const std::shared_ptr<PyFigure>& f) {
                 return PyTitle{f, nullptr, PyTitle::Which::SupY};
             });
        // mpl set_tight_layout/set_constrained_layout route through
        // set_layout_engine, so the engine object stays observable.
    cls_figure_1.def("set_tight_layout",
             [](PyFigure& f, py::object on) {
                 installLayoutEngine(
                     f,
                     on.cast<bool>() ? py::object(py::str("tight"))
                                     : py::none(),
                     py::kwargs());
             },
             py::arg("tight"));
    cls_figure_1.def("get_tight_layout",
             [](const PyFigure& f) { return f.fig().tightLayout(); });
    cls_figure_1.def("set_constrained_layout",
             [](PyFigure& f, py::object on) {
                 installLayoutEngine(
                     f,
                     on.cast<bool>()
                         ? py::object(py::str("constrained"))
                         : py::none(),
                     py::kwargs());
             },
             py::arg("constrained"));
    cls_figure_1.def("get_constrained_layout",
             [](const PyFigure& f) {
                 return f.fig().constrainedLayout();
             });
        // mpl fig.set_layout_engine — accepts None, an engine name
        // ('tight'|'compressed'|'constrained'|'none'), or a
        // LayoutEngine object; kwargs update the engine's params.
    cls_figure_1.def("set_layout_engine",
             [](PyFigure& f, const py::object& engine,
                const py::kwargs& kw) {
                 installLayoutEngine(f, engine, kw);
             },
             py::arg("layout") = py::none());
    cls_figure_1.def("get_layout_engine",
             [](const PyFigure& f) { return f.layoutEngine_; });
    cls_figure_1.def("get_constrained_layout_pads",
             [](const PyFigure& f) {
                 // mpl returns (w_pad, h_pad, wspace, hspace) in
                 // inches — read them off the installed engine when
                 // present, else mpl's defaults.
                 float wpad = 0.04167f, hpad = 0.04167f;
                 float ws = 0.02f, hs = 0.02f;
                 if (!f.layoutEngine_.is_none()) {
                     if (auto* e = f.layoutEngine_
                             .cast<PyLayoutEngine*>()) {
                         if (e->params.contains("w_pad") &&
                             !e->params["w_pad"].is_none())
                             wpad = e->params["w_pad"].cast<float>();
                         if (e->params.contains("h_pad") &&
                             !e->params["h_pad"].is_none())
                             hpad = e->params["h_pad"].cast<float>();
                         if (e->params.contains("wspace") &&
                             !e->params["wspace"].is_none())
                             ws = e->params["wspace"].cast<float>();
                         if (e->params.contains("hspace") &&
                             !e->params["hspace"].is_none())
                             hs = e->params["hspace"].cast<float>();
                     }
                 }
                 return py::make_tuple(wpad, hpad, ws, hs);
             });
        // mpl Figure artist state — figures are always visible and
        // above the canvas patch.
    cls_figure_1.def("get_visible", [](const PyFigure&) { return true; });
    cls_figure_1.def("set_visible", [](PyFigure&, bool) {});
    cls_figure_1.def("get_zorder", [](const PyFigure&) { return 0.0f; });
    cls_figure_1.def("set_zorder", [](PyFigure&, float) {});
    cls_figure_1.def("get_figwidth",
             [](PyFigure& f) {
                 return f.backend()->extent().width /
                        f.fig().style().dpi;
             });
    cls_figure_1.def("get_figheight",
             [](PyFigure& f) {
                 return f.backend()->extent().height /
                        f.fig().style().dpi;
             });
    cls_figure_1.def("contains",
             [](PyFigure& f, const py::object& mouseevent) {
                 // mpl Figure.contains — any point inside the canvas.
                 float x = float(mouseevent.attr("x").cast<double>());
                 float y = float(mouseevent.attr("y").cast<double>());
                 auto e = f.backend()->extent();
                 return py::make_tuple(
                     x >= 0 && y >= 0 && x <= e.width && y <= e.height,
                     py::dict());
             });
    cls_figure_1.def("findobj",
             [](const std::shared_ptr<PyFigure>& f,
                const py::object& match) {
                 // mpl findobj — all artists whose properties match.
                 py::list out;
                 for (auto* ax : f->fig().allAxes())
                     out.append(py::cast(PyAxes{f, ax}));
                 for (auto& t : f->fig().texts())
                     if (!t.detached)
                         out.append(py::cast(PyText{f, nullptr, &t}));
                 return out;
             },
             py::arg("match") = py::none());
    cls_figure_1.def("get_children",
             [](const std::shared_ptr<PyFigure>& f) {
                 py::list out;
                 for (auto* ax : f->fig().allAxes())
                     out.append(py::cast(PyAxes{f, ax}));
                 for (auto& t : f->fig().texts())
                     if (!t.detached)
                         out.append(py::cast(PyText{f, nullptr, &t}));
                 return out;
             });
    cls_figure_1.def("get_default_bbox_extra_artists",
             [](const std::shared_ptr<PyFigure>& f) {
                 py::list out;
                 for (auto& t : f->fig().texts())
                     if (!t.detached)
                         out.append(py::cast(PyText{f, nullptr, &t}));
                 return out;
             });
    cls_figure_1.def("get_tightbbox",
             [](PyFigure& f, const py::object&, bool) {
                 // mpl Figure.get_tightbbox — union of axes tightbboxes;
                 // approximate with the figure rect plus margins.
                 ensureLayout(f);
                 auto e = f.backend()->extent();
                 return PyBbox{0.0, 0.0, double(e.width),
                               double(e.height)};
             },
             py::arg("renderer") = py::none(),
             py::arg("for_layout_only") = false);
    cls_figure_1.def("get_window_extent",
             [](PyFigure& f, const py::object&) {
                 auto e = f.backend()->extent();
                 return PyBbox{0.0, 0.0, double(e.width),
                               double(e.height)};
             },
             py::arg("renderer") = py::none());
    cls_figure_1.def("draw",
             [](PyFigure& f) { f.renderer()->renderFrame(f.fig()); });
    cls_figure_1.def("align_labels", [](PyFigure& f) { f.fig().alignLabels(); });
    cls_figure_1.def("align_xlabels", [](PyFigure& f) { f.fig().alignXlabels(); });
    cls_figure_1.def("align_ylabels", [](PyFigure& f) { f.fig().alignYlabels(); });
        // ── mpl figure geometry: inches × dpi = canvas pixels ──
    cls_figure_1.def("get_size_inches",
             [](PyFigure& f) {
                 auto e = f.backend()->extent();
                 float dpi = f.fig().style().dpi;
                 return py::make_tuple(e.width / dpi, e.height / dpi);
             },
             "mpl fig.get_size_inches() → (w, h) in inches.");
    cls_figure_1.def("set_size_inches",
             [](PyFigure& f, const py::object& w,
                const py::object& h, bool forward) {
                 float wi, hi;
                 if (py::isinstance<py::sequence>(w) &&
                     !py::isinstance<py::str>(w)) {
                     auto s = w.cast<std::pair<float, float>>();
                     wi = s.first;
                     hi = h.is_none() ? s.second : h.cast<float>();
                 } else {
                     wi = w.cast<float>();
                     hi = h.is_none() ? wi : h.cast<float>();
                 }
                 if (forward) {
                     float dpi = f.fig().style().dpi;
                     f.resizeBackend(uint32_t(wi * dpi + 0.5f),
                                     uint32_t(hi * dpi + 0.5f));
                 }
                 f.fig().markStale();
             },
             py::arg("w"), py::arg("h") = py::none(),
             py::arg("forward") = true,
             "mpl fig.set_size_inches(w, h, forward=True) — resizes the "
             "canvas to w×h inches at the current dpi.");
    cls_figure_1.def("get_figwidth",
             [](PyFigure& f) {
                 return f.backend()->extent().width /
                        f.fig().style().dpi;
             });
    cls_figure_1.def("get_figheight",
             [](PyFigure& f) {
                 return f.backend()->extent().height /
                        f.fig().style().dpi;
             });
    cls_figure_1.def("set_figwidth",
             [](PyFigure& f, float val, bool forward) {
                 auto e = f.backend()->extent();
                 float dpi = f.fig().style().dpi;
                 if (forward)
                     f.resizeBackend(uint32_t(val * dpi + 0.5f),
                                     e.height);
                 f.fig().markStale();
             },
             py::arg("val"), py::arg("forward") = true);
    cls_figure_1.def("set_figheight",
             [](PyFigure& f, float val, bool forward) {
                 auto e = f.backend()->extent();
                 float dpi = f.fig().style().dpi;
                 if (forward)
                     f.resizeBackend(e.width,
                                     uint32_t(val * dpi + 0.5f));
                 f.fig().markStale();
             },
             py::arg("val"), py::arg("forward") = true);
        // mpl fig.dpi — display resolution; set_dpi rescales the canvas
        // (inches stay fixed, pixels change).
    cls_figure_1.def("get_dpi",
             [](PyFigure& f) { return f.fig().style().dpi; });
}

} // namespace vpbind

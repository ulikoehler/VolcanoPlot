// figure bindings — generated part 04
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void figure_004(py::class_<PyFigure, std::shared_ptr<PyFigure>>& cls_figure_1) {
    cls_figure_1.def("set_dpi",
             [](PyFigure& f, float val) {
                 auto e = f.backend()->extent();
                 float old = f.fig().style().dpi;
                 float wi = e.width / old, hi = e.height / old;
                 f.fig().style().dpi = val;
                 f.resizeBackend(uint32_t(wi * val + 0.5f),
                                 uint32_t(hi * val + 0.5f));
                 f.fig().markStale();
             },
             py::arg("val"));
    cls_figure_1.def_property("dpi",
             [](PyFigure& f) { return f.fig().style().dpi; },
             [](PyFigure& f, float val) {
                 auto e = f.backend()->extent();
                 float old = f.fig().style().dpi;
                 f.fig().style().dpi = val;
                 f.resizeBackend(uint32_t(e.width / old * val + 0.5f),
                                 uint32_t(e.height / old * val + 0.5f));
                 f.fig().markStale();
             });
        // ── mpl figure patch: facecolor / edgecolor / frameon ──
    cls_figure_1.def("set_facecolor",
             [](PyFigure& f, const py::object& c) {
                 if (py::isinstance<py::str>(c) &&
                     c.cast<std::string>() == "none")
                     f.fig().style().faceColor =
                         plot::Color::transparent();
                 else
                     f.fig().style().faceColor = parseColor(c);
                 f.fig().markStale();
             },
             py::arg("color"));
    cls_figure_1.def("get_facecolor",
             [](PyFigure& f) {
                 auto c = f.fig().style().faceColor;
                 return py::make_tuple(c.r, c.g, c.b, c.a);
             });
    cls_figure_1.def("set_edgecolor",
             [](PyFigure& f, const py::object& c) {
                 if (py::isinstance<py::str>(c) &&
                     c.cast<std::string>() == "none")
                     f.fig().style().edgeColor =
                         plot::Color::transparent();
                 else
                     f.fig().style().edgeColor = parseColor(c);
                 f.fig().markStale();
             },
             py::arg("color"));
    cls_figure_1.def("get_edgecolor",
             [](PyFigure& f) {
                 auto c = f.fig().style().edgeColor;
                 return py::make_tuple(c.r, c.g, c.b, c.a);
             });
    cls_figure_1.def("set_frameon",
             [](PyFigure& f, bool b) {
                 f.fig().style().frameOn = b;
                 f.fig().markStale();
             },
             py::arg("b"));
    cls_figure_1.def("get_frameon",
             [](PyFigure& f) { return f.fig().style().frameOn; });
    cls_figure_1.def("get_window_extent",
             [](PyFigure& f, const py::object&) {
                 auto e = f.backend()->extent();
                 return py::make_tuple(0.0f, 0.0f, float(e.width),
                                       float(e.height));
             },
             py::arg("renderer") = py::none(),
             "mpl fig.get_window_extent() → (x0, y0, w, h) in display px.");
        // mpl fig.autofmt_xdate: rotate x tick labels (30° right-aligned
        // by default) so date labels don't overlap.
    cls_figure_1.def("autofmt_xdate",
             [](PyFigure& f, float bottom, float rotation,
                const std::string& ha, const std::string& which) {
                 auto axes = f.fig().allAxes();
                 bool allSubplots = !axes.empty();
                 for (auto* ax : axes)
                     if (!ax->subplotSpec()) allSubplots = false;
                 auto styleLabels = [&](plot::Axes& ax) {
                     auto& xf = ax.style().xAxis.tickFont;
                     xf.rotation = rotation * float(M_PI) / 180.0f;
                     if (ha == "right") xf.halign = plot::HAlign::Right;
                     else if (ha == "center")
                         xf.halign = plot::HAlign::Center;
                     else if (ha == "left") xf.halign = plot::HAlign::Left;
                 };
                 if (axes.size() == 1) {
                     styleLabels(*axes[0]);
                 } else if (allSubplots) {
                     // mpl: rotate only last-row subplots; hide the x tick
                     // labels and clear the xlabel on all others.
                     for (auto* ax : axes) {
                         const auto& sp = *ax->subplotSpec();
                         const bool lastRow = sp.grid &&
                             sp.row + sp.rowSpan >= sp.grid->rows();
                         if (lastRow) {
                             styleLabels(*ax);
                         } else {
                             py::kwargs kw;
                             kw["labelbottom"] = py::bool_(false);
                             applyTickParams(*ax, true, "major", false, kw);
                             ax->style().xAxis.label.clear();
                         }
                     }
                 }
                 // mpl: subplots_adjust(bottom=bottom) when every axes has
                 // a SubplotSpec (adjust_compatible layout engine).
                 if (allSubplots)
                     f.fig().grid().bottom = bottom;
                 f.fig().markStale();
             },
             py::arg("bottom") = 0.2f, py::arg("rotation") = 30.0f,
             py::arg("ha") = "right", py::arg("which") = "major");
        // mpl fig.figimage(Z, xo, yo): pixel-space RGBA overlay that
        // ignores axes coordinates (watermarks, logos).
    cls_figure_1.def("figimage",
             [](const std::shared_ptr<PyFigure>& f,
                const py::object& img, uint32_t xo,
                uint32_t yo, const std::string& cmap,
                const py::object& vmin, const py::object& vmax) {
                 auto im = toRgbaImage(img, cmap, vmin, vmax);
                 plot::FigImageConfig cfg;
                 cfg.x = xo; cfg.y = yo;
                 // FigImagePlot draws in figure pixels regardless of the
                 // owning axes' viewport — attach to the first axes.
                 auto* ax = f->fig().allAxes().empty()
                                ? f->addAxes()
                                : f->fig().allAxes().front();
                 auto* p = ax->addPlot(
                     std::make_unique<plot::FigImagePlot>(
                         std::move(im.px), im.w, im.h, cfg));
                 ax->touch();
                 auto h = py::cast(PyImage{f, ax, p});
                 f->currentMappable_[ax] = h;
                 return h;
             },
             py::arg("X"), py::arg("xo") = 0, py::arg("yo") = 0,
             py::arg("cmap") = "viridis", py::arg("vmin") = py::none(),
             py::arg("vmax") = py::none());
        /// mpl fig.canvas — mpl_connect/mpl_disconnect.
    cls_figure_1.def_property_readonly("canvas",
             [](std::shared_ptr<PyFigure> f) {
                 return canvasFor(f);
             });
        /// mpl plt.show(): open a GLFW window and run the interactive
        /// event loop until the window closes (or 'q'). No-op without a
        /// display/GLFW build.
    cls_figure_1.def("show",
             [](std::shared_ptr<PyFigure> f) {
                 auto ext = f->backend()->extent();
                 backend::BackendDesc desc;
                 desc.width = ext.width;
                 desc.height = ext.height;
                 desc.windowTitle = "VolcanoPlot";
                 desc.samples = vk::SampleCountFlagBits::e4;
                 auto win = backend::createScreenBackend(desc);
                 if (!win)
                     throw std::runtime_error(
                         "screen backend unavailable (no display/GLFW)");
                 render::Renderer r(*win);
                 r.prepare(f->fig());
                 auto& nav = f->fig().nav();
                 nav.scrollZoom = true;
                 bool running = true;
                 nav.onQuitRequest = [&] { running = false; };
                 nav.onFullscreenToggle = [&] { win->toggleFullscreen(); };
                 nav.onSaveRequest = [&] {
                     r.savefig(f->fig(), "volcano_screen.png");
                 };
                 {
                     py::gil_scoped_release release;
                     while (running && win->pollEvents()) {
                         if (!r.processInput(f->fig())) break;
                         r.renderFrame(f->fig());
                     }
                 }
             });
    cls_figure_1.def("savefig",
             [](const std::shared_ptr<PyFigure>& f,
                const py::object& fname, const py::object& transparent,
                const py::object& dpi, const py::object& format,
                const py::object& metadata, const py::object& bboxInches,
                float padInches, const py::object& facecolor,
                const py::object& edgecolor, const py::kwargs& kw) {
                 auto opts = makeSaveOptions(f->fig(), transparent, dpi,
                                             format, metadata, bboxInches,
                                             padInches, facecolor,
                                             edgecolor, kw);
                 return savefigDispatch(f, fname, opts);
             },
             py::arg("fname"), py::arg("transparent") = py::none(),
             py::arg("dpi") = py::none(), py::arg("format") = py::none(),
             py::arg("metadata") = py::none(),
             py::arg("bbox_inches") = py::none(),
             py::arg("pad_inches") = 0.1f,
             py::arg("facecolor") = py::none(),
             py::arg("edgecolor") = py::none(),
             "mpl fig.savefig(fname, *, dpi='figure', transparent=, "
             "facecolor=, edgecolor=, bbox_inches='tight', pad_inches=, "
             "format=, metadata=).");
    cls_figure_1.def("savefig_variants",
             [](const std::shared_ptr<PyFigure>& f,
                const py::object& variants, const py::object& transparent,
                const py::object& dpi, const py::object& metadata,
                const py::object& bboxInches, float padInches,
                const py::object& facecolor, const py::object& edgecolor,
                const py::kwargs& kw) {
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
             py::arg("edgecolor") = py::none(),
             "Single-render multi-variant export. `variants` is a list of "
             "path strings or dicts {path, format, scale|width|height, "
             "filter, quality, compression_level, backend, metadata}. "
             "Returns a list of result dicts {path, ok, width, height, "
             "bytes, used_gpu, error}.");
    cls_figure_1.def("savefig_variants_memory",
             [](const std::shared_ptr<PyFigure>& f,
                const py::object& variants, const py::object& transparent,
                const py::object& dpi, const py::object& metadata,
                const py::object& bboxInches, float padInches,
                const py::object& facecolor, const py::object& edgecolor,
                const py::kwargs& kw) {
                 auto specs = parseVariantSpecs(variants);
                 auto opts = makeSaveOptions(f->fig(), transparent, dpi,
                                             py::none(), metadata, bboxInches,
                                             padInches, facecolor, edgecolor,
                                             kw);
                 return variantResultsToList(
                     f->savefigVariantsToMemory(specs, opts));
             },
             py::arg("variants"), py::arg("transparent") = py::none(),
             py::arg("dpi") = py::none(), py::arg("metadata") = py::none(),
             py::arg("bbox_inches") = py::none(),
             py::arg("pad_inches") = 0.1f,
             py::arg("facecolor") = py::none(),
             py::arg("edgecolor") = py::none(),
             "In-memory variant of savefig_variants: identical single-render "
             "pipeline, but each result dict carries the encoded bytes in "
             "'data' and nothing is written to disk. Variant paths act as "
             "labels only.");
    // #9 diagnostics: uploaded-series cache counters for this figure's
    // GPU bundle (shared by same-size figures — identical series across
    // figures/languages upload once).
    cls_figure_1.def("series_cache_stats",
             [](const std::shared_ptr<PyFigure>& f) {
                 auto s = f->renderer()->gpu().seriesCacheStats();
                 py::dict d;
                 d["hits"] = s.hits;
                 d["uploads"] = s.uploads;
                 return d;
             },
             "Uploaded-series cache counters {hits, uploads} (#9).");
}

} // namespace vpbind

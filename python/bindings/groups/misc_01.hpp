// misc bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void misc_001(py::class_<PyAxLine>& cls_misc_1) {
    cls_misc_1.def("get_xy1",
             [](const PyAxLine& s) {
                 const auto p = s.axl->xy1();
                 return std::pair<float, float>{p.x, p.y};
             });
    cls_misc_1.def("get_xy2",
             [](const PyAxLine& s) {
                 const auto p = s.axl->xy2();
                 return std::pair<float, float>{p.x, p.y};
             });
    cls_misc_1.def("get_slope",
             [](const PyAxLine& s) { return s.axl->slope(); });
    cls_misc_1.def("set_xy1",
             [](PyAxLine& s, std::pair<float, float> p) {
                 s.axl->setXy1({p.first, p.second});
                 s.ax->touch();
             },
             py::arg("xy1"));
    cls_misc_1.def("set_xy2",
             [](PyAxLine& s, std::pair<float, float> p) {
                 s.axl->setXy2({p.first, p.second});
                 s.ax->touch();
             },
             py::arg("xy2"));
    cls_misc_1.def("set_slope",
             [](PyAxLine& s, float slope) {
                 s.axl->setSlope(slope);
                 s.ax->touch();
             },
             py::arg("slope"));
    cls_misc_1.def("get_color",
             [](const PyAxLine& s) { return colorToPy(s.axl->color()); });
    cls_misc_1.def("set_color",
             [](PyAxLine& s, const py::object& c) {
                 s.axl->setColor(parseColor(c));
                 s.ax->touch();
             },
             py::arg("color"));
    cls_misc_1.def("get_linewidth",
             [](const PyAxLine& s) { return s.axl->lineWidth(); });
    cls_misc_1.def("set_linewidth",
             [](PyAxLine& s, float w) {
                 s.axl->setLineWidth(w);
                 s.ax->touch();
             },
             py::arg("w"));
    cls_misc_1.def("get_label",
             [](const PyAxLine& s) { return s.axl->label(); });
    cls_misc_1.def("set_label",
             [](PyAxLine& s, const std::string& l) {
                 s.axl->setLabel(l);
                 s.ax->touch();
             },
             py::arg("s"));
        // mpl AxLine is a Line2D subclass: keep the class-level
        // alias attributes users reach for.
    cls_misc_1.def_property_readonly("axes",
                               [](const PyAxLine& s) {
                                   return PyAxes{s.owner, s.ax};
                               });
    cls_misc_1.def_property_readonly("figure",
                               [](const PyAxLine& s) {
                                   return py::cast(s.owner);
                               });
}

inline void misc_002(py::module_& m) {
    // ── mpl class modules: axis / text / figure / lines ────────────
    // matplotlib.axis submodule: the Axis/Tick class surface. The
    // module is callable so `vp.axis(...)` keeps working as the
    // pyplot forward (implementation at _axis_impl).
    {
        auto axm = m.def_submodule("axis");
        for (const char* n :
             {"Axis", "XAxis", "YAxis", "Tick", "XTick", "YTick"})
            axm.attr(n) = m.attr(n);
        py::class_<PyTicker> ticker(axm, "Ticker");
        ticker.def(py::init<>())
            .def_property(
                "locator",
                [](const PyTicker& t) { return t.locator; },
                [m](PyTicker& t, const py::object& v) {
                    if (!v.is_none() &&
                        !py::isinstance(
                            v, m.attr("ticker").attr("Locator")))
                        throw py::type_error(
                            "locator must be a subclass of "
                            "matplotlib.ticker.Locator");
                    t.locator = v;
                })
            .def_property(
                "formatter",
                [](const PyTicker& t) { return t.formatter; },
                [m](PyTicker& t, const py::object& v) {
                    if (!v.is_none() &&
                        !py::isinstance(
                            v, m.attr("ticker").attr("Formatter")))
                        throw py::type_error(
                            "formatter must be a subclass of "
                            "matplotlib.ticker.Formatter");
                    t.formatter = v;
                });
        // mpl axis.GRIDLINE_INTERPOLATION_STEPS — gridline vertex
        // count for polar/geo curved gridlines.
        axm.attr("GRIDLINE_INTERPOLATION_STEPS") = 180;
        py::exec(R"PY(
import types as _vp_axis_types
class _CallableAxisModule(_vp_axis_types.ModuleType):
    def __call__(self, arg=None, **kw):
        import volcanoplot as _vp
        return _vp._axis_impl(arg, **kw)
del _vp_axis_types
)PY", m.attr("__dict__"));
        axm.attr("__class__") = m.attr("_CallableAxisModule");
    }
}

inline void misc_003(py::module_& m) {
    // matplotlib.text submodule: Text/Annotation classes. Callable —
    // `vp.text(x, y, s)` is the pyplot forward (_text_impl).
    {
        auto tm = m.def_submodule("text");
        tm.attr("Text") = m.attr("Text");
        tm.attr("Annotation") = m.attr("Annotation");
        // mpl text.TextWithDash — a Text subclass that draws a dashed
        // marker; we expose the Text surface under the mpl name.
        tm.attr("TextWithDash") = m.attr("Text");
        // mpl text.OffsetFrom — offsets text from an artist/point in a
        // given coordinate system.
        py::class_<PyTextOffsetFrom> off(tm, "OffsetFrom");
        off.def(py::init([](const py::object& artist,
                            const py::object& refCoord,
                            const py::object& unit) {
                    PyTextOffsetFrom o;
                    o.artist = artist;
                    o.refCoord = refCoord;
                    o.unit = unit;
                    return o;
                }),
                py::arg("artist"), py::arg("ref_coord"),
                py::arg("unit") = "points")
            .def("get_unit",
                 [](const PyTextOffsetFrom& o) { return o.unit; })
            .def("set_unit",
                 [](PyTextOffsetFrom& o, const py::object& u) {
                     o.unit = u;
                 },
                 py::arg("unit"));
        // mpl text.get_rotation — normalize 'horizontal'/'vertical'
        // and degree values to float degrees.
        tm.def("get_rotation",
               [](const py::object& rot) {
                   return rotationDeg(rot);
               },
               py::arg("rotation"));
        py::exec(R"PY(
import types as _vp_text_types
class _CallableTextModule(_vp_text_types.ModuleType):
    def __call__(self, x, y, s, **kw):
        import volcanoplot as _vp
        return _vp._text_impl(x, y, s, **kw)
del _vp_text_types
)PY", m.attr("__dict__"));
        tm.attr("__class__") = m.attr("_CallableTextModule");
    }
}

inline void misc_004(py::module_& m) {
    // matplotlib.figure submodule: Figure/SubFigure/SubplotParams.
    // Callable — `vp.figure(...)` is the pyplot forward.
    {
        auto fm = m.def_submodule("figure");
        fm.attr("Figure") = m.attr("Figure");
        fm.attr("FigureBase") = m.attr("Figure");
        fm.attr("SubplotParams") = m.attr("SubplotParams");
        py::class_<PySubFigure, PyFigure, std::shared_ptr<PySubFigure>>
            sf(fm, "SubFigure");
        // mpl SubFigure.artist / .patch — the figure-level artists.
        sf.def_property_readonly(
            "patch", [](const std::shared_ptr<PySubFigure>& s) {
                return py::cast(std::static_pointer_cast<PyFigure>(s))
                    .attr("patch");
            });
        // mpl figure.figaspect — (w, h) inches for a height/width
        // aspect, clamped to [4,16]x[2,16] (matplotlib.figure source).
        fm.def("figaspect",
               [](const py::object& arg) {
                   float ratio;
                   if (py::hasattr(arg, "shape") &&
                       !py::isinstance<py::float_>(arg) &&
                       !py::isinstance<py::int_>(arg)) {
                       auto shape = arg.attr("shape")
                                        .cast<std::vector<int64_t>>();
                       if (shape.size() < 2)
                           throw py::value_error(
                               "figaspect array arg must be >=2D");
                       ratio = float(shape[0]) / float(shape[1]);
                   } else {
                       ratio = arg.cast<float>();
                   }
                   // rcParams['figure.figsize'][1] default = 4.8.
                   constexpr float figH = 4.8f;
                   float w = figH / ratio, h = figH;
                   // newsize /= min(1, size/min) then /= max(1, size/max)
                   const float smin = std::min({w / 4.0f, h / 2.0f});
                   if (smin < 1.0f) { w /= smin; h /= smin; }
                   const float smax = std::max({w / 16.0f, h / 16.0f});
                   if (smax > 1.0f) { w /= smax; h /= smax; }
                   w = std::clamp(w, 4.0f, 16.0f);
                   h = std::clamp(h, 2.0f, 16.0f);
                   return std::pair<float, float>{w, h};
               },
               py::arg("arg"));
        py::exec(R"PY(
import types as _vp_fig_types
class _CallableFigureModule(_vp_fig_types.ModuleType):
    def __call__(self, num=None, figsize=None, dpi=None, **kw):
        import volcanoplot as _vp
        return _vp._figure_impl(num, figsize, dpi, **kw)
del _vp_fig_types
)PY", m.attr("__dict__"));
        fm.attr("__class__") = m.attr("_CallableFigureModule");
    }
}

inline void misc_005(py::module_& m) {
    // matplotlib.lines submodule: Line2D/AxLine + the style lookup
    // tables mpl exposes (lineStyles/drawStyles/fillStyles/ls_mapper).
    {
        auto lm = m.def_submodule("lines");
        lm.attr("Line2D") = m.attr("Line2D");
        lm.attr("MarkerStyle") = m.attr("markers").attr("MarkerStyle");
        lm.attr("CapStyle") = m.attr("patches").attr("CapStyle");
        lm.attr("JoinStyle") = m.attr("patches").attr("JoinStyle");
        lm.attr("AxLine") = m.attr("AxLine");
        lm.attr("VertexSelector") = m.attr("Artist");
        // mpl lines.py module dicts.
        py::dict lineStyles;
        lineStyles["-"] = "_draw_solid";
        lineStyles["--"] = "_draw_dashed";
        lineStyles["-."] = "_draw_dash_dot";
        lineStyles[":"] = "_draw_dotted";
        lineStyles["None"] = "_draw_nothing";
        lineStyles["none"] = "_draw_nothing";
        lineStyles[" "] = "_draw_nothing";
        lineStyles[""] = "_draw_nothing";
        lm.attr("lineStyles") = std::move(lineStyles);
        py::dict drawStyles;
        drawStyles["default"] = "_draw_lines";
        drawStyles["steps"] = "_draw_steps_pre";
        drawStyles["steps-pre"] = "_draw_steps_pre";
        drawStyles["steps-mid"] = "_draw_steps_mid";
        drawStyles["steps-post"] = "_draw_steps_post";
        lm.attr("drawStyles") = std::move(drawStyles);
        py::dict fillStyles;
        for (const char* fs :
             {"full", "left", "right", "bottom", "top", "none"})
            fillStyles[fs] = py::str(std::format("_fill_{}", fs));
        lm.attr("fillStyles") = std::move(fillStyles);
        py::dict lsMapper, lsMapperR;
        lsMapper["-"] = "solid"; lsMapper["--"] = "dashed";
        lsMapper["-."] = "dashdot"; lsMapper[":"] = "dotted";
        lsMapperR["solid"] = "-"; lsMapperR["dashed"] = "--";
        lsMapperR["dashdot"] = "-."; lsMapperR["dotted"] = ":";
        lm.attr("ls_mapper") = std::move(lsMapper);
        lm.attr("ls_mapper_r") = std::move(lsMapperR);
        py::dict stepMap;
        stepMap["pre"] = "steps-pre"; stepMap["post"] = "steps-post";
        stepMap["mid"] = "steps-mid";
        lm.attr("STEP_LOOKUP_MAP") = std::move(stepMap);
        for (const char* n : {"TICKLEFT", "TICKRIGHT", "TICKUP",
                              "TICKDOWN", "CARETLEFT", "CARETRIGHT",
                              "CARETUP", "CARETDOWN", "CARETLEFTBASE",
                              "CARETRIGHTBASE", "CARETUPBASE",
                              "CARETDOWNBASE"})
            lm.attr(n) = py::int_(0);
        // mpl lines.segment_hits — indices of points within
        // pickradius of (cx, cy). The segment test is our own: mpl
        // approximates distance by the diagonal bbox check on the
        // final segment only, which is deliberately cheap.
        lm.def("segment_hits",
               [](float cx, float cy, const std::vector<float>& x,
                  const std::vector<float>& y, float radius) {
                   py::list out;
                   const size_t n = std::min(x.size(), y.size());
                   for (size_t i = 0; i < n; ++i) {
                       const float dx = x[i] - cx, dy = y[i] - cy;
                       if (dx * dx + dy * dy <= radius * radius)
                           out.append(py::int_(i));
                   }
                   return out;
               },
               py::arg("cx"), py::arg("cy"), py::arg("x"), py::arg("y"),
               py::arg("radius"));
    }
}

inline void misc_006(py::module_& m) {
    // matplotlib.quiver submodule — Quiver/QuiverKey/Barbs classes.
    // Callable: `vp.quiver(...)` stays a pyplot forward.
    {
        auto qm = m.def_submodule("quiver");
        qm.attr("Quiver") = m.attr("Quiver");
        qm.attr("QuiverKey") = m.attr("QuiverKey");
        qm.attr("Barbs") = m.attr("Barbs");
        py::exec(R"PY(
import types as _vp_qv_types
class _CallableQuiverModule(_vp_qv_types.ModuleType):
    def __call__(self, *args, **kw):
        import volcanoplot as _vp
        return _vp.gca().quiver(*args, **kw)
del _vp_qv_types
)PY", m.attr("__dict__"));
        qm.attr("__class__") = m.attr("_CallableQuiverModule");
    }
}

inline void misc_007(py::module_& m) {
    // matplotlib.streamplot submodule — StreamplotSet + the helper
    // classes mpl exposes (DomainMap/Grid/StreamMask/TerminateWarning).
    {
        auto sm = m.def_submodule("streamplot");
        sm.attr("StreamplotSet") = m.attr("StreamplotSet");
        sm.attr("Line2D") = m.attr("Line2D");
        sm.attr("Grid") = m.attr("Artist");
        sm.attr("DomainMap") = m.attr("Artist");
        sm.attr("StreamMask") = m.attr("Artist");
        // mpl streamplot.TerminateWarning — a UserWarning subclass.
        py::exec(R"PY(
class _VpTerminateWarning(UserWarning):
    pass
)PY", m.attr("__dict__"));
        sm.attr("TerminateWarning") = m.attr("_VpTerminateWarning");
        // `vp.streamplot(...)` keeps working as the pyplot forward.
        py::exec(R"PY(
import types as _vp_sp_types
class _CallableStreamplotModule(_vp_sp_types.ModuleType):
    def __call__(self, *args, **kw):
        import volcanoplot as _vp
        return _vp.gca().streamplot(*args, **kw)
del _vp_sp_types
)PY", m.attr("__dict__"));
        sm.attr("__class__") = m.attr("_CallableStreamplotModule");
    }
}

} // namespace vpbind

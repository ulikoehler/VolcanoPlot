// legend bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void legend_001(py::class_<PyLegendText>& cls_legend_1) {
    cls_legend_1.def("get_text", [](const PyLegendText& t) { return t.label; });
    cls_legend_1.def("set_text",
             [](PyLegendText& t, const std::string& s) {
                 t.label = s;
                 auto& ls = t.ls();
                 if (t.writable && ls.explicitHandles &&
                     t.index < ls.explicitHandles->size())
                     (*ls.explicitHandles)[t.index].label = s;
                 if (t.index < ls.explicitLabels.size())
                     ls.explicitLabels[t.index] = s;
                 t.touch();
             },
             py::arg("s"));
    cls_legend_1.def("__repr__",
             [](const PyLegendText& t) {
                 return std::format("Text('{}')", t.label);
             });
    cls_legend_1.def("get_position", [](const PyLegendText&) {
            return std::pair{0.0f, 0.0f};
        });
    cls_legend_1.def_property("text",
                      [](const PyLegendText& t) { return t.label; },
                      [](PyLegendText& t, const std::string& s) {
                          t.label = s; t.touch();
                      });
}

inline void legend_002(py::class_<PyLegend>& cls_legend_2, py::module_& m) {
    cls_legend_2.def("set_visible",
             [](PyLegend& l, bool v) { l.ls().visible = v; l.touch(); });
    cls_legend_2.def("get_visible",
             [](const PyLegend& l) {
                 return const_cast<PyLegend&>(l).ls().visible;
             });
    cls_legend_2.def("remove",
             [](PyLegend& l) { l.ls().visible = false; l.touch(); });
    cls_legend_2.def("set_draggable",
             [](PyLegend& l, bool state) {
                 l.ls().draggable = state; l.touch();
             },
             py::arg("state") = true,
             "mpl Legend.set_draggable / draggable().");
    cls_legend_2.def("draggable",
             [](PyLegend& l, bool state) {
                 l.ls().draggable = state; l.touch();
             },
             py::arg("state") = true);
    cls_legend_2.def("get_draggable",
             [](PyLegend& l) { return l.ls().draggable; });
    cls_legend_2.def("set_title",
             [](PyLegend& l, const std::string& t) {
                 l.ls().title = t; l.touch();
             },
             py::arg("title"));
    cls_legend_2.def("get_title",
             [](PyLegend& l) { return l.ls().title; });
    cls_legend_2.def("get_texts",
             [](PyLegend& l) {
                 // mpl legend.get_texts() → Text artists over the labels.
                 py::list out;
                 auto& ls = l.ls();
                 size_t i = 0;
                 auto append = [&](const std::string& s, bool writable) {
                     const std::string& lab =
                         i < ls.explicitLabels.size() ? ls.explicitLabels[i] : s;
                     out.append(PyLegendText{l.owner, l.ax, i++, lab, writable});
                 };
                 if (ls.explicitHandles)
                     for (auto& h : *ls.explicitHandles)
                         append(h.label, true);
                 else if (l.ax)
                     for (auto& p : l.ax->plots())
                         for (auto& h : p->legendEntries())
                             append(h.label, false);
                 return out;
             });
    cls_legend_2.def("set_loc",
             [](PyLegend& l, const py::object& loc) {
                 if (py::isinstance<py::int_>(loc))
                     l.ls().location = std::to_string(loc.cast<int>());
                 else
                     l.ls().location = loc.cast<std::string>();
                 l.touch();
             },
             py::arg("loc"));
    cls_legend_2.def("get_loc",
             [](PyLegend& l) { return l.ls().location; });
    cls_legend_2.def("set_bbox_to_anchor",
             [](PyLegend& l, const py::object& bbox) {
                 auto& ls = l.ls();
                 if (bbox.is_none()) {
                     ls.anchorX = ls.anchorY = ls.anchorW = ls.anchorH =
                         -1.0f;
                 } else {
                     auto t = bbox.cast<std::vector<float>>();
                     ls.anchorX = t[0]; ls.anchorY = t[1];
                     if (t.size() >= 4) {
                         ls.anchorW = t[2]; ls.anchorH = t[3];
                     }
                 }
                 l.touch();
             },
             py::arg("bbox"));
    cls_legend_2.def("get_bbox_to_anchor",
             [](PyLegend& l) {
                 auto& ls = l.ls();
                 return PyBbox{ls.anchorX < 0 ? 0.0 : ls.anchorX,
                               ls.anchorY < 0 ? 0.0 : ls.anchorY,
                               1.0, 1.0};
             });
    cls_legend_2.def("set_frame_on",
             [](PyLegend& l, bool b) { l.ls().frameOn = b; l.touch(); },
             py::arg("b"));
    cls_legend_2.def("get_frame_on",
             [](PyLegend& l) { return l.ls().frameOn; });
    cls_legend_2.def("get_frame",
             [](PyLegend& l) { return PyLegendFrame{l}; });
    cls_legend_2.def("get_window_extent",
             [](PyLegend& l) {
                 // mpl Legend.get_window_extent → display-space Bbox.
                 if (l.ax) {
                     ensureLayout(*l.owner);
                     auto b = l.ax->legendBox();
                     return PyBbox{double(b.x), double(b.y),
                                   double(b.x) + double(b.width),
                                   double(b.y) + double(b.height)};
                 }
                 return PyBbox{};
             });
        // mpl legend.legendHandles — the source artist handles.
    cls_legend_2.def_property_readonly("legendHandles",
             [](PyLegend& l) { return l.origHandles; });
    cls_legend_2.def_property_readonly("legend_handles",
             [](PyLegend& l) { return l.origHandles; });
    cls_legend_2.def_property_readonly("legendPatch",
             [](PyLegend& l) { return py::cast(PyLegendFrame{l}); });
    cls_legend_2.def_property_readonly("axes",
             [](PyLegend& l) -> py::object {
                 return l.ax ? py::cast(PyAxes{l.owner, l.ax}) : py::none();
             });
    cls_legend_2.def_property_readonly("figure",
             [](PyLegend& l) { return l.owner; });
    cls_legend_2.def("get_children",
             [](PyLegend& l) {
                 py::list out;
                 out.append(py::cast(PyLegendFrame{l}));
                 for (auto t : l.origHandles) out.append(t);
                 return out;
             });
        // mpl Legend.get_lines/get_patches — legend_handles filtered
        // by artist type.
    cls_legend_2.def("get_lines",
             [](PyLegend& l) {
                 py::list out;
                 for (auto h : l.origHandles)
                     if (py::isinstance<PyLine2D>(h)) out.append(h);
                 return out;
             });
    cls_legend_2.def("get_patches",
             [](PyLegend& l) {
                 py::list out;
                 for (auto h : l.origHandles)
                     if (py::isinstance<PyPatch>(h)) out.append(h);
                 return out;
             });
        // mpl Legend handler-map surface.
    cls_legend_2.def("get_legend_handler_map",
             [](PyLegend& l) -> py::object {
                 // mpl: {**default, **custom} if custom else default.
                 if (l.handlerMapObj.is_none())
                     return legendDefaultHandlerMap();
                 py::dict merged(legendDefaultHandlerMap());
                 merged.attr("update")(l.handlerMapObj);
                 return merged;
             });
    cls_legend_2.def("set_legend_handler_map",
             [](PyLegend& l, const py::object& hm) {
                 l.handlerMapObj = hm;
                 auto& ls = l.ls();
                 ls.handlerMap.clear();
                 if (!hm.is_none())
                     for (auto [k, h] : hm.cast<py::dict>()) {
                         auto fn = legendHandlerFn(
                             py::reinterpret_borrow<py::object>(h),
                             l.owner);
                         for (auto t : legendKeyTypes(
                                  py::reinterpret_borrow<py::object>(k)))
                             ls.handlerMap[t] = fn;
                     }
                 l.touch();
             }, py::arg("handler_map"));
    cls_legend_2.def_static("get_legend_handler",
             [](const py::dict& map, const py::object& orig)
                 -> py::object {
                 // mpl: exact key, then per-MRO lookup.
                 if (map.contains(orig)) return map[orig];
                 for (auto t : py::list(
                          orig.attr("__class__").attr("mro")()))
                     if (map.contains(t))
                         return map[t];
                 return py::none();
             },
             py::arg("legend_handler_map"), py::arg("orig_handle"));
    cls_legend_2.def_static("get_default_handler_map",
             []() { return legendDefaultHandlerMap(); });
    cls_legend_2.def_static("set_default_handler_map",
             [](const py::dict& hm) {
                 // mpl replaces the map reference outright.
                 auto& m = legendDefaultHandlerMap();
                 m.attr("clear")();
                 m.attr("update")(hm);
             }, py::arg("handler_map"));
    cls_legend_2.def_static("update_default_handler_map",
             [](const py::dict& hm) {
                 legendDefaultHandlerMap().attr("update")(hm);
             }, py::arg("handler_map"));
}

inline void legend_003(py::module_& m) {
    {
        py::dict codes;
        codes["best"] = 0; codes["upper right"] = 1;
        codes["upper left"] = 2; codes["lower left"] = 3;
        codes["lower right"] = 4; codes["right"] = 5;
        codes["center left"] = 6; codes["center right"] = 7;
        codes["lower center"] = 8; codes["upper center"] = 9;
        codes["center"] = 10;
        m.attr("Legend").attr("codes") = codes;
    }
}

inline void legend_004(py::class_<PyLegendFrame>& cls_legend_3) {
    cls_legend_3.def("set_facecolor",
             [](PyLegendFrame& f, const py::object& c) {
                 f.ls().faceColor = parseColor(c); f.touch();
             }, py::arg("color"));
    cls_legend_3.def("get_facecolor",
             [](PyLegendFrame& f) -> py::object {
                 py::list cs = colorsToPy({f.ls().faceColor});
                 return py::reinterpret_borrow<py::object>(cs[0]);
             });
    cls_legend_3.def("set_fc",
             [](PyLegendFrame& f, const py::object& c) {
                 f.ls().faceColor = parseColor(c); f.touch();
             }, py::arg("color"));
    cls_legend_3.def("set_facecolors",
             [](PyLegendFrame& f, const py::object& c) {
                 f.ls().faceColor = parseColor(c); f.touch();
             }, py::arg("c"));
    cls_legend_3.def("set_edgecolor",
             [](PyLegendFrame& f, const py::object& c) {
                 f.ls().edgeColor = parseColor(c); f.touch();
             }, py::arg("color"));
    cls_legend_3.def("get_edgecolor",
             [](PyLegendFrame& f) -> py::object {
                 py::list cs = colorsToPy({f.ls().edgeColor});
                 return py::reinterpret_borrow<py::object>(cs[0]);
             });
    cls_legend_3.def("set_ec",
             [](PyLegendFrame& f, const py::object& c) {
                 f.ls().edgeColor = parseColor(c); f.touch();
             }, py::arg("color"));
    cls_legend_3.def("set_alpha",
             [](PyLegendFrame& f, const py::object& a) {
                 f.ls().frameAlpha = a.is_none() ? 1.0f : a.cast<float>();
                 f.touch();
             }, py::arg("alpha"));
    cls_legend_3.def("set_visible",
             [](PyLegendFrame& f, bool v) {
                 f.ls().frameOn = v; f.touch();
             }, py::arg("b"));
    cls_legend_3.def("get_visible",
             [](PyLegendFrame& f) { return f.ls().frameOn; });
    cls_legend_3.def("set_linewidth",
             [](PyLegendFrame& f, float w) {
                 f.props_["linewidth"] = py::float_(w);
             }, py::arg("w"));
    cls_legend_3.def("get_linewidth",
             [](const PyLegendFrame& f) {
                 return f.props_.contains("linewidth")
                     ? f.props_["linewidth"].cast<float>() : 1.0f;
             });
    cls_legend_3.def("set_boxstyle",
             [](PyLegendFrame& f, const py::object& s) {
                 // mpl accepts boxstyle strings or BoxStyle instances.
                 std::string name;
                 if (py::isinstance<PyBoxStyle>(s))
                     name = "custom";
                 else
                     name = s.cast<std::string>();
                 f.ls().fancyBox = name != "square";
                 f.touch();
             }, py::arg("boxstyle"));
    cls_legend_3.def("set_figure", [](PyLegendFrame&) {});
    cls_legend_3.def("set_clip_box", [](PyLegendFrame&, const py::object&) {},
             py::arg("clipbox"));
    cls_legend_3.def("set_clip_path",
             [](PyLegendFrame&, const py::object& a,
                const py::object& b) {},
             py::arg("path"), py::arg("transform") = py::none());
    cls_legend_3.def("set_transform", [](PyLegendFrame&, const py::object&) {},
             py::arg("t"));
    cls_legend_3.def("remove", [](PyLegendFrame& f) { f.ls().visible = false; });
    cls_legend_3.def("get_window_extent",
             [](PyLegendFrame& f) {
                 if (f.leg.ax) {
                     ensureLayout(*f.leg.owner);
                     auto b = f.leg.ax->legendBox();
                     if (b.width <= 0) {
                         // mpl needs a draw for extents; legendBox is
                         // populated during drawLegend.
                         f.leg.owner->renderer()->renderFrame(
                             f.leg.owner->fig());
                         b = f.leg.ax->legendBox();
                     }
                     return PyBbox{double(b.x), double(b.y),
                                   double(b.x) + double(b.width),
                                   double(b.y) + double(b.height)};
                 }
                 return PyBbox{};
             });
}

inline void legend_005(py::class_<PyDraggableLegend>& cls_legend_4) {
    cls_legend_4.def(py::init([](const py::object& legend, bool use_blit,
                         const std::string& update) {
                 return PyDraggableLegend{legend, use_blit, update};
             }),
             py::arg("legend"), py::arg("use_blit") = false,
             py::arg("update") = "loc");
    cls_legend_4.def_readonly("ref_legend", &PyDraggableLegend::legend);
    cls_legend_4.def_readonly("use_blit", &PyDraggableLegend::useBlit);
    cls_legend_4.def_readonly("update", &PyDraggableLegend::update);
    cls_legend_4.def_readonly("got_artist", &PyDraggableLegend::gotArtist);
    cls_legend_4.def("finalize_offset", [](PyDraggableLegend&) {
            // mpl: apply the accumulated drag displacement to the
            // legend's loc/bbox; our legend().draggable already
            // tracks dragOffset.
        });
}

} // namespace vpbind

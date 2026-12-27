// events bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void events_009(py::class_<PyDrawEvent, PyBbEvent>& cls_events_8) {
    cls_events_8.def(py::init([](const std::string& name,
                         const PyCanvas& canvas,
                         const PyRendererBase& renderer) {
                 PyDrawEvent e;
                 e.name = name;
                 e.fig = canvas.owner;
                 e.renderer = py::cast(renderer);
                 return e;
             }),
             py::arg("name"), py::arg("canvas"), py::arg("renderer"));
    cls_events_8.def_readonly("renderer", &PyDrawEvent::renderer);
}

inline void events_010(py::class_<PyCloseEvent, PyBbEvent>& cls_events_9) {
    cls_events_9.def(py::init([](const std::string& name,
                         const PyCanvas& canvas,
                         const py::object& guiEvent) {
                 PyCloseEvent e;
                 e.name = name;
                 e.fig = canvas.owner;
                 e.guiEvent = guiEvent;
                 return e;
             }),
             py::arg("name"), py::arg("canvas"),
             py::arg("guiEvent") = py::none());
}

inline void events_011(py::enum_<PyMouseButton>& cls_events_10) {
    cls_events_10.value("LEFT", PyMouseButton::Left);
    cls_events_10.value("MIDDLE", PyMouseButton::Middle);
    cls_events_10.value("RIGHT", PyMouseButton::Right);
    cls_events_10.value("BACK", PyMouseButton::Back);
    cls_events_10.value("FORWARD", PyMouseButton::Forward);
}

inline void events_012(py::class_<PyTimer, std::shared_ptr<PyTimer>>& cls_events_11) {
    cls_events_11.def(py::init([](const py::object& interval,
                         const py::object& callbacks) {
                 auto t = std::make_shared<PyTimer>();
                 if (!interval.is_none())
                     t->interval = interval.cast<float>();
                 if (!callbacks.is_none())
                     for (auto cb : callbacks)
                         t->callbacks.emplace_back(
                             py::reinterpret_borrow<py::object>(cb),
                             py::tuple(), py::dict());
                 return t;
             }),
             py::arg("interval") = py::none(),
             py::arg("callbacks") = py::none());
    cls_events_11.def_property("interval",
                      [](const PyTimer& t) { return t.interval; },
                      [](PyTimer& t, float v) { t.interval = v; });
    cls_events_11.def_property("single_shot",
                      [](const PyTimer& t) { return t.singleShot; },
                      [](PyTimer& t, bool v) { t.singleShot = v; });
    cls_events_11.def_property_readonly(
            "callbacks",
            [](PyTimer& t) {
                py::list out;
                for (auto& [f, a, k] : t.callbacks)
                    out.append(py::make_tuple(f, a, k));
                return out;
            });
    cls_events_11.def("add_callback",
             [](PyTimer& t, const py::object& func,
                const py::args& args, const py::kwargs& kw) {
                 t.callbacks.emplace_back(
                     func, py::tuple(args), py::dict(kw));
             });
    cls_events_11.def("remove_callback",
             [](PyTimer& t, const py::object& func,
                const py::args&) {
                 std::erase_if(t.callbacks,
                               [&](const auto& cb) {
                                   return std::get<0>(cb).is(func);
                               });
             });
    cls_events_11.def("start",
             [](PyTimer& t, const py::object& interval) {
                 if (!interval.is_none())
                     t.interval = interval.cast<float>();
                 t.start();
             },
             py::arg("interval") = py::none());
    cls_events_11.def("stop", [](PyTimer& t) { t.stop(); });
    cls_events_11.def("_timer_start", [](PyTimer&) {});
    cls_events_11.def("_timer_stop", [](PyTimer&) {});
}

inline void events_013(py::class_<PyFigureManager>& cls_events_12, py::module_& m) {
    cls_events_12.def(py::init([](const PyCanvas& canvas, int num) {
                 return PyFigureManager{canvas.owner, num};
             }),
             py::arg("canvas"), py::arg("num"));
    cls_events_12.def_property_readonly("canvas",
                               [](const PyFigureManager& m) {
                                   return PyCanvas{m.fig};
                               });
    cls_events_12.def_readonly("num", &PyFigureManager::num);
    cls_events_12.def("get_window_title",
             [](const PyFigureManager& m) {
                 return m.windowTitle.empty()
                     ? std::format("Figure {}", m.num)
                     : m.windowTitle;
             });
    cls_events_12.def("set_window_title",
             [](PyFigureManager& m, const std::string& t) {
                 m.windowTitle = t;
             },
             py::arg("title"));
    cls_events_12.def("show", [](PyFigureManager&) {});
    cls_events_12.def("destroy", [](PyFigureManager&) {});
    cls_events_12.def("full_screen_toggle", [](PyFigureManager&) {});
    cls_events_12.def("resize",
             [](PyFigureManager& m, int w, int h) {
                 if (m.fig) {
                     m.fig->resizeBackend(uint32_t(w), uint32_t(h));
                     m.fig->fig().markStale();
                 }
             },
             py::arg("w"), py::arg("h"));
}

inline void events_014(py::class_<PyNavToolbar>& cls_events_13) {
    cls_events_13.def(py::init([](const PyCanvas& canvas) {
                 PyNavToolbar t;
                 t.fig = canvas.owner;
                 t.canvas = py::cast(canvas);
                 return t;
             }),
             py::arg("canvas"));
    cls_events_13.def_readonly("canvas", &PyNavToolbar::canvas);
    cls_events_13.def_property_readonly(
            "toolitems",
            [] {
                return py::make_tuple(
                    py::make_tuple("Home", "Reset original view",
                                   "home", "home"),
                    py::make_tuple("Back", "Back to previous view",
                                   "back", "back"),
                    py::make_tuple("Forward", "Forward to next view",
                                   "forward", "forward"),
                    py::none(), py::none(), py::none(), py::none(),
                    py::make_tuple("Pan", "Left button pans, right "
                                   "button zooms", "move", "pan"),
                    py::make_tuple("Zoom", "Zoom to rectangle",
                                   "zoom_to_rect", "zoom"),
                    py::make_tuple("Subplots", "Configure subplots",
                                   "subplots", "configure_subplots"),
                    py::none(),
                    py::make_tuple("Save", "Save the figure",
                                   "filesave", "save_figure"));
            });
    cls_events_13.def("set_message",
             [](PyNavToolbar& t, const std::string& s) {
                 t.message = s;
             },
             py::arg("s"));
    cls_events_13.def("draw_rubberband",
             [](PyNavToolbar&, const py::object&, const py::object&,
                const py::object&, const py::object&,
                const py::object&) {},
             py::arg("event"), py::arg("x0"), py::arg("y0"),
             py::arg("x1"), py::arg("y1"));
    cls_events_13.def("press_zoom", [](PyNavToolbar&, const py::object&) {},
             py::arg("event"));
    cls_events_13.def("release_zoom", [](PyNavToolbar&, const py::object&) {},
             py::arg("event"));
    cls_events_13.def("press_pan", [](PyNavToolbar&, const py::object&) {},
             py::arg("event"));
    cls_events_13.def("release_pan", [](PyNavToolbar&, const py::object&) {},
             py::arg("event"));
    cls_events_13.def("push_current", [](PyNavToolbar&) {});
    cls_events_13.def("update", [](PyNavToolbar&) {});
    cls_events_13.def("home", [](PyNavToolbar&) {});
    cls_events_13.def("back", [](PyNavToolbar&) {});
    cls_events_13.def("forward", [](PyNavToolbar&) {});
    cls_events_13.def("zoom", [](PyNavToolbar&) {});
    cls_events_13.def("pan", [](PyNavToolbar&) {});
    cls_events_13.def("save_figure", [](PyNavToolbar&) {});
    cls_events_13.def("set_cursor", [](PyNavToolbar&, const py::object&) {},
             py::arg("cursor"));
    cls_events_13.def("mouse_move", [](PyNavToolbar&, const py::object&) {},
             py::arg("event"));
}

inline void events_015(py::class_<PyRendererBase>& cls_events_14) {
    cls_events_14.def("open_group",
             [](PyRendererBase&, const std::string&,
                const py::object&) {},
             py::arg("s"), py::arg("gid") = py::none());
    cls_events_14.def("close_group", [](PyRendererBase&, const std::string&) {},
             py::arg("s"));
    cls_events_14.def("points_to_pixels",
             [](PyRendererBase& r, const py::object& points) {
                 const float dpi = r.fig ? r.fig->fig().dpi() : 100.f;
                 if (py::isinstance<py::sequence>(points)) {
                     std::vector<float> out;
                     for (auto p : points)
                         out.push_back(p.cast<float>() * dpi / 72.f);
                     return py::cast(out);
                 }
                 return py::cast(points.cast<float>() * dpi / 72.f);
             },
             py::arg("points"));
    cls_events_14.def("start_rasterizing", [](PyRendererBase&) {});
    cls_events_14.def("stop_rasterizing",
             [](PyRendererBase&) { return py::none(); });
    cls_events_14.def("option_image_nocomposite",
             [](PyRendererBase&) { return false; });
    cls_events_14.def("option_scale_image",
             [](PyRendererBase&) { return false; });
}

inline void events_016(py::class_<PyToolContainer>& cls_events_15) {
    cls_events_15.def(py::init([](const py::object& toolmanager) {
                 PyToolContainer t;
                 t.toolmanager = toolmanager;
                 return t;
             }),
             py::arg("toolmanager") = py::none());
    cls_events_15.def_readonly("toolmanager", &PyToolContainer::toolmanager);
    cls_events_15.def("add_tool", [](PyToolContainer&, const py::object&,
                            const py::object&, const py::args&,
                            const py::kwargs&) {},
             py::arg("tool"), py::arg("group"));
    cls_events_15.def("trigger_tool",
             [](PyToolContainer&, const py::object&) {},
             py::arg("name"));
    cls_events_15.def("add_toolitem",
             [](PyToolContainer&, const py::object&,
                const py::object&, const py::object&,
                const py::object&, const py::object&) {},
             py::arg("name"), py::arg("group"), py::arg("position"),
             py::arg("image_file"), py::arg("description"));
    cls_events_15.def("toggle_toolitem",
             [](PyToolContainer&, const py::object&, bool) {},
             py::arg("name"), py::arg("toggled") = true);
    cls_events_15.def("remove_toolitem",
             [](PyToolContainer&, const py::object&) {},
             py::arg("name"));
    cls_events_15.def("set_message",
             [](PyToolContainer&, const std::string&) {},
             py::arg("s"));
}

inline void events_017(py::class_<PyStatusbar>& cls_events_16, py::module_& m) {
    cls_events_16.def(py::init([](const py::object& toolmanager) {
                 PyStatusbar s;
                 s.toolmanager = toolmanager;
                 return s;
             }),
             py::arg("toolmanager") = py::none());
    cls_events_16.def_readonly("toolmanager", &PyStatusbar::toolmanager);
    cls_events_16.def("set_message",
             [](PyStatusbar& s, const std::string& m) {
                 s.lastMessage = m;
             },
             py::arg("s"));
}

} // namespace vpbind

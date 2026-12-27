// events bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void events_001(py::class_<plot::Event>& cls_events_1) {
    cls_events_1.def_readonly("x", &plot::Event::x);
    cls_events_1.def_readonly("y", &plot::Event::y);
    cls_events_1.def_readonly("button", &plot::Event::button);
    cls_events_1.def_readonly("dblclick", &plot::Event::dblclick);
    cls_events_1.def_readonly("step", &plot::Event::step);
    cls_events_1.def_readonly("key", &plot::Event::key);
    cls_events_1.def_readonly("shift", &plot::Event::shift);
    cls_events_1.def_readonly("ctrl", &plot::Event::ctrl);
    cls_events_1.def_readonly("alt", &plot::Event::alt);
    cls_events_1.def_property_readonly("xdata",
            [](const plot::Event& e) { return e.dataPos.x; });
    cls_events_1.def_property_readonly("ydata",
            [](const plot::Event& e) { return e.dataPos.y; });
    cls_events_1.def_property_readonly("name",
            [](const plot::Event& e) { return std::string(e.name()); });
}

inline void events_002(py::class_<PyCanvas>& cls_events_2, auto&& wrapCanvasEvent) {
    cls_events_2.def("mpl_connect",
             [wrapCanvasEvent](PyCanvas& c, const std::string& name,
                               py::function cb) {
                 // mpl callbacks receive typed backend_bases events
                 // (MouseEvent/KeyEvent/…) — wrap the raw event.
                 return c.owner->fig().canvas().connect(
                     name, [owner = c.owner, cb, wrapCanvasEvent](
                               const plot::Event& e) {
                         py::gil_scoped_acquire gil;
                         cb(wrapCanvasEvent(owner, e));
                     });
             },
             py::arg("name"), py::arg("func"));
    cls_events_2.def("mpl_disconnect",
             [](PyCanvas& c, int cid) {
                 c.owner->fig().canvas().disconnect(cid);
             },
             py::arg("cid"));
        // ── mpl FigureCanvasBase surface ──────────────────────────
    cls_events_2.def_property_readonly("figure",
                               [](PyCanvas& c) {
                                   return py::cast(c.owner);
                               });
    cls_events_2.def_readwrite("callbacks", &PyCanvas::callbacks);
    cls_events_2.def_readonly("events", &PyCanvas::events);
    cls_events_2.def_readwrite("button_pick_id", &PyCanvas::buttonPickId);
    cls_events_2.def_readwrite("scroll_pick_id", &PyCanvas::scrollPickId);
    cls_events_2.def_property_readonly(
            "manager",
            [](PyCanvas& c) {
                return PyFigureManager{c.owner,
                                       c.owner ? c.owner->num_ : 0};
            });
    cls_events_2.def("draw",
             [](PyCanvas& c) {
                 // mpl Canvas.draw → render the figure once.
                 c.owner->renderer()->renderFrame(c.owner->fig());
             });
    cls_events_2.def("draw_idle",
             [](PyCanvas& c) { c.owner->fig().markStale(); });
    cls_events_2.def("blit", [](PyCanvas&, const py::object&) {},
             py::arg("bbox") = py::none());
    cls_events_2.def("flush_events", [](PyCanvas&) {});
    cls_events_2.def("start_event_loop", [](PyCanvas&, float) {},
             py::arg("timeout") = 0);
    cls_events_2.def("stop_event_loop", [](PyCanvas&) {});
    cls_events_2.def("start_rasterizing", [](PyCanvas&) {});
    cls_events_2.def("stop_rasterizing",
             [](PyCanvas&) { return py::none(); });
    cls_events_2.def("pick", [](PyCanvas&, const py::object&) {},
             py::arg("mouseevent"));
    cls_events_2.def("set_cursor", [](PyCanvas&, const py::object&) {},
             py::arg("cursor"));
    cls_events_2.def("draw_cursor", [](PyCanvas&, const py::object&) {},
             py::arg("event"));
    cls_events_2.def("grab_mouse", [](PyCanvas&, const py::object&) {},
             py::arg("ax"));
    cls_events_2.def("release_mouse", [](PyCanvas&, const py::object&) {},
             py::arg("ax"));
    cls_events_2.def("inaxes",
             [](PyCanvas& c, const py::object& xy) {
                 auto p = xy.cast<std::pair<float, float>>();
                 ensureLayout(*c.owner);
                 for (auto* ax : c.owner->fig().allAxes()) {
                     const auto r = ax->rect;
                     if (p.first >= r.x && p.first <= r.x + r.width &&
                         p.second >= r.y &&
                         p.second <= r.y + r.height)
                         return py::cast(PyAxes{c.owner, ax});
                 }
                 return py::cast<py::object>(py::none());
             },
             py::arg("xy"));
    cls_events_2.def("new_timer",
             [](PyCanvas&, const py::object& interval) {
                 auto t = std::make_shared<PyTimer>();
                 if (!interval.is_none())
                     t->interval = interval.cast<float>();
                 return t;
             },
             py::arg("interval") = py::none());
    cls_events_2.def_property_readonly(
            "device_pixel_ratio",
            [](PyCanvas&) { return 1.0; });
    cls_events_2.def("get_width_height",
             [](PyCanvas& c) {
                 const auto e = c.owner->backend()->extent();
                 return std::pair<int, int>{int(e.width),
                                            int(e.height)};
             });
    cls_events_2.def("get_default_filename",
             [](PyCanvas&) { return "image.png"; });
        // mpl FigureCanvasBase.filetypes + grouped getters.
    cls_events_2.def_property_readonly("filetypes",
                               [] {
                                   py::dict d;
                                   d["png"] = "Portable Network Graphics";
                                   d["webp"] = "WebP";
                                   d["svg"] = "Scalable Vector Graphics";
                                   d["svgz"] = "Scalable Vector Graphics";
                                   d["pdf"] = "Portable Document Format";
                                   d["ps"] = "Postscript";
                                   d["eps"] = "Encapsulated Postscript";
                                   return d;
                               });
    cls_events_2.def("get_supported_filetypes",
             [](PyCanvas&) {
                 py::dict d;
                 d["png"] = "Portable Network Graphics";
                 d["webp"] = "WebP";
                 d["svg"] = "Scalable Vector Graphics";
                 d["svgz"] = "Scalable Vector Graphics";
                 d["pdf"] = "Portable Document Format";
                 d["ps"] = "Postscript";
                 d["eps"] = "Encapsulated Postscript";
                 return d;
             });
    cls_events_2.def("get_supported_filetypes_grouped",
             [](PyCanvas&) {
                 py::dict g;
                 g["Joint Photographic Experts Group"] =
                     py::make_tuple();
                 g["Portable Network Graphics"] =
                     py::make_tuple("png");
                 g["WebP"] = py::make_tuple("webp");
                 g["Scalable Vector Graphics"] =
                     py::make_tuple("svg", "svgz");
                 g["Postscript"] = py::make_tuple("ps", "eps");
                 g["Portable Document Format"] =
                     py::make_tuple("pdf");
                 return g;
             });
    cls_events_2.def("print_figure",
             [](PyCanvas& c, const py::object& filename,
                const py::object& dpi, const py::object& facecolor,
                const py::object& edgecolor,
                const py::object& orientation,
                const py::object& format,
                const py::object& bbox_inches,
                const py::kwargs& kw) {
                 encode::SaveOptions opts;
                 if (!dpi.is_none()) opts.dpi = dpi.cast<float>();
                 if (!facecolor.is_none()) {
                     const auto c = parseColor(facecolor);
                     opts.facecolor = {c.r, c.g, c.b, c.a};
                 }
                 if (!edgecolor.is_none()) {
                     const auto c = parseColor(edgecolor);
                     opts.edgecolor = {c.r, c.g, c.b, c.a};
                 }
                 if (!format.is_none())
                     opts.format = encode::formatFromPath(
                         "." + format.cast<std::string>());
                 std::string fn =
                     py::isinstance<py::str>(filename)
                         ? filename.cast<std::string>()
                         : filename.attr("name")
                               .cast<std::string>();
                 c.owner->savefig(fn, opts);
             },
             py::arg("filename"), py::arg("dpi") = py::none(),
             py::arg("facecolor") = py::none(),
             py::arg("edgecolor") = py::none(),
             py::arg("orientation") = "landscape",
             py::arg("format") = py::none(),
             py::arg("bbox_inches") = py::none());
    cls_events_2.def("switch_backends",
             [](PyCanvas&, const py::object&) {},
             py::arg("FigureCanvasClass"));
    cls_events_2.def("get_renderer",
             [](PyCanvas& c, bool) {
                 return PyRendererBase{c.owner};
             },
             py::arg("_cleared") = false);
        /// Headless testing hook: synthesize and dispatch a raw event
        /// (button_press_event etc.) at canvas pixel (x, y).
    cls_events_2.def("dispatch",
             [](PyCanvas& c, const std::string& name, float x, float y,
                int button, const std::string& key, float step) {
                 plot::Event e;
                 static const std::unordered_map<std::string,
                     plot::Event::Type> kTypes = {
                     {"button_press_event", plot::Event::Type::ButtonPress},
                     {"button_release_event",
                      plot::Event::Type::ButtonRelease},
                     {"motion_notify_event",
                      plot::Event::Type::MotionNotify},
                     {"scroll_event", plot::Event::Type::Scroll},
                     {"key_press_event", plot::Event::Type::KeyPress},
                     {"key_release_event", plot::Event::Type::KeyRelease},
                     {"resize_event", plot::Event::Type::Resize},
                     {"draw_event", plot::Event::Type::Draw},
                     {"figure_enter_event",
                      plot::Event::Type::FigureEnter},
                     {"figure_leave_event",
                      plot::Event::Type::FigureLeave},
                     {"axes_enter_event", plot::Event::Type::AxesEnter},
                     {"axes_leave_event", plot::Event::Type::AxesLeave},
                 };
                 auto it = kTypes.find(name);
                 if (it == kTypes.end())
                     throw std::invalid_argument(
                         "unknown event name '" + name + "'");
                 e.type = it->second;
                 e.x = x; e.y = y; e.button = button;
                 e.key = key; e.step = step;
                 c.owner->fig().layout(figExtentPx(c.owner));
                 c.owner->fig().dispatch(e);
             },
             py::arg("name"), py::arg("x") = 0.0f, py::arg("y") = 0.0f,
             py::arg("button") = 0, py::arg("key") = "",
             py::arg("step") = 0.0f);
}

inline void events_003(py::class_<PyBbEvent>& bbEvent, auto&& eventCanvas) {
    bbEvent.def(py::init([](const std::string& name,
                         const PyCanvas& canvas,
                         const py::object& guiEvent) {
                 PyBbEvent e;
                 e.name = name;
                 e.fig = canvas.owner;
                 e.guiEvent = guiEvent;
                 return e;
             }),
             py::arg("name"), py::arg("canvas"),
             py::arg("guiEvent") = py::none());
    bbEvent.def_readonly("name", &PyBbEvent::name);
    bbEvent.def_property_readonly("canvas", eventCanvas);
    bbEvent.def_readwrite("guiEvent", &PyBbEvent::guiEvent);
}

inline void events_004(py::class_<PyLocationEvent, PyBbEvent>& cls_events_3, auto&& eventInaxes) {
    cls_events_3.def(py::init([](const std::string& name,
                         const PyCanvas& canvas, float x, float y,
                         const py::object& guiEvent) {
                 PyLocationEvent e;
                 e.name = name;
                 e.fig = canvas.owner;
                 e.x = x; e.y = y;
                 e.guiEvent = guiEvent;
                 return e;
             }),
             py::arg("name"), py::arg("canvas"), py::arg("x"),
             py::arg("y"), py::arg("guiEvent") = py::none());
    cls_events_3.def_readwrite("x", &PyLocationEvent::x);
    cls_events_3.def_readwrite("y", &PyLocationEvent::y);
    cls_events_3.def_property_readonly("inaxes", eventInaxes);
    cls_events_3.def_property_readonly(
            "xdata",
            [](const PyLocationEvent& e) -> py::object {
                return e.hasData ? py::cast(e.xdata) : py::none();
            });
    cls_events_3.def_property_readonly(
            "ydata",
            [](const PyLocationEvent& e) -> py::object {
                return e.hasData ? py::cast(e.ydata) : py::none();
            });
}

inline void events_005(py::class_<PyMouseEvent, PyLocationEvent>& cls_events_4) {
    cls_events_4.def(py::init([](const std::string& name,
                         const PyCanvas& canvas, float x, float y,
                         const py::object& button,
                         const py::object& key, float step,
                         bool dblclick, const py::object& guiEvent) {
                 PyMouseEvent e;
                 e.name = name;
                 e.fig = canvas.owner;
                 e.x = x; e.y = y;
                 if (!button.is_none()) e.button = button.cast<int>();
                 if (!key.is_none()) e.key = key.cast<std::string>();
                 e.step = step;
                 e.dblclick = dblclick;
                 e.guiEvent = guiEvent;
                 return e;
             }),
             py::arg("name"), py::arg("canvas"), py::arg("x"),
             py::arg("y"), py::arg("button") = py::none(),
             py::arg("key") = py::none(), py::arg("step") = 0,
             py::arg("dblclick") = false,
             py::arg("guiEvent") = py::none());
    cls_events_4.def_property_readonly(
            "button",
            [](const PyMouseEvent& e) -> py::object {
                return e.button ? py::cast(e.button) : py::none();
            });
    cls_events_4.def_readwrite("step", &PyMouseEvent::step);
    cls_events_4.def_readwrite("dblclick", &PyMouseEvent::dblclick);
    cls_events_4.def_property_readonly(
            "key",
            [](const PyMouseEvent& e) -> py::object {
                return e.key.empty() ? py::none() : py::cast(e.key);
            });
}

inline void events_006(py::class_<PyKeyEvent, PyLocationEvent>& cls_events_5) {
    cls_events_5.def(py::init([](const std::string& name,
                         const PyCanvas& canvas,
                         const std::string& key, float x, float y,
                         const py::object& guiEvent) {
                 PyKeyEvent e;
                 e.name = name;
                 e.fig = canvas.owner;
                 e.key = key;
                 e.x = x; e.y = y;
                 e.guiEvent = guiEvent;
                 return e;
             }),
             py::arg("name"), py::arg("canvas"), py::arg("key"),
             py::arg("x") = 0.0f, py::arg("y") = 0.0f,
             py::arg("guiEvent") = py::none());
    cls_events_5.def_readwrite("key", &PyKeyEvent::key);
}

inline void events_007(py::class_<PyPickEvent, PyBbEvent>& cls_events_6) {
    cls_events_6.def(py::init([](const std::string& name,
                         const PyCanvas& canvas,
                         const py::object& mouseevent,
                         const py::object& artist,
                         const py::object& guiEvent) {
                 PyPickEvent e;
                 e.name = name;
                 e.fig = canvas.owner;
                 e.mouseevent = mouseevent;
                 e.artist = artist;
                 e.guiEvent = guiEvent;
                 return e;
             }),
             py::arg("name"), py::arg("canvas"), py::arg("mouseevent"),
             py::arg("artist"), py::arg("guiEvent") = py::none());
    cls_events_6.def_readwrite("mouseevent", &PyPickEvent::mouseevent);
    cls_events_6.def_readwrite("artist", &PyPickEvent::artist);
}

inline void events_008(py::class_<PyResizeEvent, PyBbEvent>& cls_events_7) {
    cls_events_7.def(py::init([](const std::string& name,
                         const PyCanvas& canvas) {
                 PyResizeEvent e;
                 e.name = name;
                 e.fig = canvas.owner;
                 const auto ext = canvas.owner->backend()->extent();
                 e.width = int(ext.width);
                 e.height = int(ext.height);
                 return e;
             }),
             py::arg("name"), py::arg("canvas"));
    cls_events_7.def_readonly("width", &PyResizeEvent::width);
    cls_events_7.def_readonly("height", &PyResizeEvent::height);
}

} // namespace vpbind

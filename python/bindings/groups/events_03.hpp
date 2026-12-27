// events bindings — generated part 03
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void events_018(py::class_<PyWidget>& cls_events_17) {
    cls_events_17.def("set_active",
             [](PyWidget& w, bool a) {
                 w.w->active = a;
                 w.owner->fig().markStale();
             },
             py::arg("active"));
    cls_events_17.def_property_readonly("active",
             [](const PyWidget& w) { return w.w->active; });
        /// mpl Slider.val (also RangeSlider → tuple, RadioButtons →
        /// label, CheckButtons → status list, TextBox → text).
    cls_events_17.def_property_readonly("val",
             [](const PyWidget& w) -> py::object {
                 if (auto* s = dynamic_cast<plot::Slider*>(w.w))
                     return py::float_(s->val());
                 if (auto* r = dynamic_cast<plot::RangeSlider*>(w.w)) {
                     auto [lo, hi] = r->val();
                     return py::make_tuple(lo, hi);
                 }
                 if (auto* rb = dynamic_cast<plot::RadioButtons*>(w.w))
                     return py::cast(rb->labels[size_t(
                         rb->activeIndex())]);
                 if (auto* tb = dynamic_cast<plot::TextBox*>(w.w))
                     return py::str(tb->text());
                 return py::none();
             });
    cls_events_17.def("set_val",
             [](PyWidget& w, const py::object& v) {
                 if (auto* s = dynamic_cast<plot::Slider*>(w.w)) {
                     s->setVal(v.cast<float>());
                 } else if (auto* r =
                                dynamic_cast<plot::RangeSlider*>(w.w)) {
                     auto t = v.cast<std::pair<float, float>>();
                     r->setVal(t.first, t.second);
                 } else if (auto* r =
                                dynamic_cast<plot::RadioButtons*>(w.w)) {
                     if (py::isinstance<py::str>(v)) {
                         auto s = v.cast<std::string>();
                         for (size_t i = 0; i < r->labels.size(); ++i)
                             if (r->labels[i] == s)
                                 r->setActive(int(i));
                     } else r->setActive(v.cast<int>());
                 }
                 w.owner->fig().markStale();
             },
             py::arg("val"));
        /// mpl CheckButtons.set_active(i) / RadioButtons.set_active(i) —
        /// label strings accepted too.
    cls_events_17.def("set_active",
             [](PyWidget& w, const py::object& v) {
                 if (auto* c =
                         dynamic_cast<plot::CheckButtons*>(w.w)) {
                     if (py::isinstance<py::str>(v)) {
                         auto s = v.cast<std::string>();
                         for (size_t i = 0; i < c->labels.size(); ++i)
                             if (c->labels[i] == s) c->setActive(i);
                     } else c->setActive(v.cast<size_t>());
                 } else if (auto* r =
                                dynamic_cast<plot::RadioButtons*>(w.w)) {
                     if (py::isinstance<py::str>(v)) {
                         auto s = v.cast<std::string>();
                         for (size_t i = 0; i < r->labels.size(); ++i)
                             if (r->labels[i] == s)
                                 r->setActive(int(i));
                     } else r->setActive(v.cast<int>());
                 } else throw std::invalid_argument(
                     "set_active is only valid on CheckButtons/"
                     "RadioButtons");
                 w.owner->fig().markStale();
             },
             py::arg("index"));
        /// mpl Slider.on_changed — fires on drag/set_val.
    cls_events_17.def("on_changed",
             [](PyWidget& w, py::function cb) {
                 w.callbacks.push_back(cb);
                 if (auto* s = dynamic_cast<plot::Slider*>(w.w))
                     s->onChanged = [cb](float v) {
                         py::gil_scoped_acquire gil; cb(v);
                     };
                 else if (auto* r =
                              dynamic_cast<plot::RangeSlider*>(w.w))
                     r->onChanged = [cb](float lo, float hi) {
                         py::gil_scoped_acquire gil;
                         cb(py::make_tuple(lo, hi));
                     };
                 else if (auto* c =
                              dynamic_cast<plot::CheckButtons*>(w.w))
                     c->onChanged = [cb](size_t i, bool on) {
                         py::gil_scoped_acquire gil; cb(i, on);
                     };
                 else if (auto* r =
                              dynamic_cast<plot::RadioButtons*>(w.w))
                     r->onChanged = [cb](size_t i) {
                         py::gil_scoped_acquire gil; cb(i);
                     };
                 else throw std::invalid_argument(
                     "on_changed is only valid on Slider/RangeSlider/"
                     "CheckButtons/RadioButtons");
             },
             py::arg("func"));
        /// mpl Button.on_clicked(event) /
        /// CheckButtons.on_clicked(label) / RadioButtons.on_clicked(label).
    cls_events_17.def("on_clicked",
             [](PyWidget& w, py::function cb) {
                 w.callbacks.push_back(cb);
                 if (auto* b = dynamic_cast<plot::Button*>(w.w))
                     // mpl passes the MouseEvent; the C++ onClick carries
                     // none — deliver None.
                     b->onClick = [cb]() {
                         py::gil_scoped_acquire gil; cb(py::none());
                     };
                 else if (auto* c =
                              dynamic_cast<plot::CheckButtons*>(w.w))
                     c->onChanged = [cb, labels = w.labels](size_t i,
                                                            bool) {
                         py::gil_scoped_acquire gil;
                         cb(i < labels.size() ? labels[i] : "");
                     };
                 else if (auto* r =
                              dynamic_cast<plot::RadioButtons*>(w.w))
                     r->onChanged = [cb, labels = w.labels](size_t i) {
                         py::gil_scoped_acquire gil;
                         cb(i < labels.size() ? labels[i] : "");
                     };
                 else throw std::invalid_argument(
                     "on_clicked is only valid on Button/CheckButtons/"
                     "RadioButtons");
             },
             py::arg("func"));
        /// mpl TextBox.on_submit.
    cls_events_17.def("on_submit",
             [](PyWidget& w, py::function cb) {
                 auto* t = dynamic_cast<plot::TextBox*>(w.w);
                 if (!t)
                     throw std::invalid_argument(
                         "on_submit is only valid on TextBox");
                 w.callbacks.push_back(cb);
                 t->onSubmit = [cb](std::string_view s) {
                     py::gil_scoped_acquire gil;
                     cb(std::string(s));
                 };
             },
             py::arg("func"));
    cls_events_17.def_property_readonly("rect",
             [](const PyWidget& w) {
                 return py::make_tuple(w.w->rect.x, w.w->rect.y,
                                       w.w->rect.width,
                                       w.w->rect.height);
             });
}

inline void events_019(py::module_& m) {
    // mpl matplotlib.widgets submodule.
    {
        auto wm = m.def_submodule("widgets");
        wm.def("Slider",
            [](PyAxes& a, const std::string& label, float valmin,
               float valmax, const py::object& valinit,
               const py::object& valstep) {
                auto r = axesRectPx(a);
                auto* s = a.owner->fig().addWidget<plot::Slider>(
                    r, label, valmin, valmax);
                if (!valinit.is_none()) s->setVal(valinit.cast<float>());
                if (!valstep.is_none()) s->valstep = valstep.cast<float>();
                PyWidget w;
                w.owner = a.owner; w.w = s; w.ax = a;
                return w;
            },
            py::arg("ax"), py::arg("label"), py::arg("valmin"),
            py::arg("valmax"), py::arg("valinit") = py::none(),
            py::arg("valstep") = py::none());
        wm.def("RangeSlider",
            [](PyAxes& a, const std::string& label, float valmin,
               float valmax, std::pair<float,float> valinit) {
                auto r = axesRectPx(a);
                auto* s = a.owner->fig().addWidget<plot::RangeSlider>(
                    r, label, valmin, valmax, valinit.first,
                    valinit.second);
                PyWidget w;
                w.owner = a.owner; w.w = s; w.ax = a;
                return w;
            },
            py::arg("ax"), py::arg("label"), py::arg("valmin"),
            py::arg("valmax"), py::arg("valinit"));
        wm.def("Button",
            [](PyAxes& a, const std::string& label) {
                auto r = axesRectPx(a);
                auto* b = a.owner->fig().addWidget<plot::Button>(r,
                                                                   label);
                PyWidget w;
                w.owner = a.owner; w.w = b; w.ax = a;
                return w;
            },
            py::arg("ax"), py::arg("label"));
        wm.def("CheckButtons",
            [](PyAxes& a, const std::vector<std::string>& labels,
               const py::object& actives) {
                auto r = axesRectPx(a);
                std::vector<bool> checked;
                if (!actives.is_none())
                    checked = actives.cast<std::vector<bool>>();
                auto* c =
                    a.owner->fig().addWidget<plot::CheckButtons>(
                        r, labels, std::move(checked));
                PyWidget w;
                w.owner = a.owner; w.w = c; w.ax = a;
                w.labels = labels;
                return w;
            },
            py::arg("ax"), py::arg("labels"),
            py::arg("actives") = py::none());
        wm.def("RadioButtons",
            [](PyAxes& a, const std::vector<std::string>& labels,
               int active) {
                auto r = axesRectPx(a);
                auto* rb =
                    a.owner->fig().addWidget<plot::RadioButtons>(
                        r, labels, active);
                PyWidget w;
                w.owner = a.owner; w.w = rb; w.ax = a;
                w.labels = labels;
                return w;
            },
            py::arg("ax"), py::arg("labels"), py::arg("active") = 0);
        wm.def("TextBox",
            [](PyAxes& a, const std::string& label,
               const std::string& initial) {
                auto r = axesRectPx(a);
                auto* t = a.owner->fig().addWidget<plot::TextBox>(
                    r, label, initial);
                PyWidget w;
                w.owner = a.owner; w.w = t; w.ax = a;
                return w;
            },
            py::arg("ax"), py::arg("label"),
            py::arg("initial") = "");
        wm.def("Cursor",
            [](PyAxes& a, const py::object& color, float linewidth) {
                auto* c = a.owner->fig().addWidget<plot::Cursor>(a.ax);
                if (auto cc = parseColor(color); cc.a > 0) c->color = cc;
                if (linewidth > 0) c->lineWidth = linewidth * pt2px(*a.ax);
                PyWidget w;
                w.owner = a.owner; w.w = c; w.ax = a;
                return w;
            },
            py::arg("ax"), py::arg("color") = py::none(),
            py::arg("linewidth") = 1.0f);
        wm.def("MultiCursor",
            [](std::shared_ptr<PyFigure> f, const std::vector<PyAxes>& axes,
               const py::object& color) {
                std::vector<plot::Axes*> as;
                for (auto& a : axes) as.push_back(a.ax);
                auto* c =
                    f->fig().addWidget<plot::MultiCursor>(
                        std::move(as));
                if (auto cc = parseColor(color); cc.a > 0) c->color = cc;
                PyWidget w;
                w.owner = f; w.w = c;
                return w;
            },
            py::arg("fig"), py::arg("axes"),
            py::arg("color") = py::none());
        wm.def("SpanSelector",
            [](PyAxes& a, py::function onselect,
               const std::string& direction) {
                auto* s =
                    a.owner->fig().addWidget<plot::SpanSelector>(
                        a.ax, direction);
                s->onSelect = [onselect](float lo, float hi) {
                    py::gil_scoped_acquire gil; onselect(lo, hi);
                };
                PyWidget w;
                w.owner = a.owner; w.w = s; w.ax = a;
                w.callbacks.push_back(onselect);
                return w;
            },
            py::arg("ax"), py::arg("onselect"),
            py::arg("direction") = "x");
        wm.def("RectangleSelector",
            [](PyAxes& a, py::function onselect) {
                auto* s = a.owner->fig().addWidget<
                    plot::RectangleSelector>(a.ax);
                s->onSelect = [onselect](float x0, float y0, float x1,
                                         float y1) {
                    py::gil_scoped_acquire gil;
                    onselect(x0, y0, x1, y1);
                };
                PyWidget w;
                w.owner = a.owner; w.w = s; w.ax = a;
                w.callbacks.push_back(onselect);
                return w;
            },
            py::arg("ax"), py::arg("onselect"));
        wm.def("EllipseSelector",
            [](PyAxes& a, py::function onselect) {
                auto* s = a.owner->fig().addWidget<
                    plot::EllipseSelector>(a.ax);
                s->onSelect = [onselect](float x0, float y0, float x1,
                                         float y1) {
                    py::gil_scoped_acquire gil;
                    onselect(x0, y0, x1, y1);
                };
                PyWidget w;
                w.owner = a.owner; w.w = s; w.ax = a;
                w.callbacks.push_back(onselect);
                return w;
            },
            py::arg("ax"), py::arg("onselect"));
        wm.def("PolygonSelector",
            [](PyAxes& a, py::function onselect) {
                auto* s = a.owner->fig().addWidget<
                    plot::PolygonSelector>(a.ax);
                s->onSelect = [onselect](std::span<const plot::Point2D> v) {
                    py::gil_scoped_acquire gil;
                    py::list out;
                    for (auto p : v) out.append(py::make_tuple(p.x, p.y));
                    onselect(out);
                };
                PyWidget w;
                w.owner = a.owner; w.w = s; w.ax = a;
                w.callbacks.push_back(onselect);
                return w;
            },
            py::arg("ax"), py::arg("onselect"));
        wm.def("LassoSelector",
            [](PyAxes& a, py::function onselect) {
                auto* s = a.owner->fig().addWidget<
                    plot::LassoSelector>(a.ax);
                s->onSelect = [onselect](std::span<const plot::Point2D> v) {
                    py::gil_scoped_acquire gil;
                    py::list out;
                    for (auto p : v) out.append(py::make_tuple(p.x, p.y));
                    onselect(out);
                };
                PyWidget w;
                w.owner = a.owner; w.w = s; w.ax = a;
                w.callbacks.push_back(onselect);
                return w;
            },
            py::arg("ax"), py::arg("onselect"));
        wm.def("SubplotTool",
            [](std::shared_ptr<PyFigure> f) {
                auto* t = f->fig().addWidget<plot::SubplotTool>(
                    &f->fig());
                PyWidget w;
                w.owner = f; w.w = t;
                return w;
            },
            py::arg("fig"));
    }
}

} // namespace vpbind

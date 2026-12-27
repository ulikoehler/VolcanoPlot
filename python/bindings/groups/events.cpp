// events bindings — module registration (generated)
#include "../common.hpp"
#include "events_01.hpp"
#include "events_02.hpp"
#include "events_03.hpp"

namespace vpbind {

void register_events(py::module_& m) {
    auto cls_events_1 = py::class_<plot::Event>(m, "Event");
    // ── mpl canvas Event (MouseEvent/KeyEvent fields) ────────────
    events_001(cls_events_1);
    // mpl fig.canvas — mpl_connect / mpl_disconnect.
    // Wrap a raw plot::Event into the typed backend_bases event class
    // mpl callbacks receive (MouseEvent for button/motion/scroll,
    // KeyEvent for keys, LocationEvent for enter/leave, …).
    auto wrapCanvasEvent = [](const std::shared_ptr<PyFigure>& fig,
                              const plot::Event& e) -> py::object {
        using T = plot::Event::Type;
        PyBbEvent base;
        base.name = std::string(e.name());
        base.fig = fig;
        base.x = e.x; base.y = e.y;
        base.button = e.button;
        base.dblclick = e.dblclick;
        base.step = e.step;
        base.key = e.key;
        base.inaxes = e.inaxes;
        if (e.inaxes) {
            base.xdata = e.dataPos.x;
            base.ydata = e.dataPos.y;
            base.hasData = true;
        }
        switch (e.type) {
        case T::ButtonPress:
        case T::ButtonRelease:
        case T::MotionNotify:
        case T::Scroll: {
            PyMouseEvent ev;
            static_cast<PyBbEvent&>(ev) = base;
            return py::cast(ev);
        }
        case T::KeyPress:
        case T::KeyRelease: {
            PyKeyEvent ev;
            static_cast<PyBbEvent&>(ev) = base;
            return py::cast(ev);
        }
        case T::Pick: {
            PyPickEvent ev;
            static_cast<PyBbEvent&>(ev) = base;
            return py::cast(ev);
        }
        case T::Resize: {
            PyResizeEvent ev;
            static_cast<PyBbEvent&>(ev) = base;
            const auto ext = fig->backend()->extent();
            ev.width = int(ext.width);
            ev.height = int(ext.height);
            return py::cast(ev);
        }
        case T::Draw: {
            PyDrawEvent ev;
            static_cast<PyBbEvent&>(ev) = base;
            ev.renderer = py::cast(PyRendererBase{fig});
            return py::cast(ev);
        }
        default: {
            PyLocationEvent ev;
            static_cast<PyBbEvent&>(ev) = base;
            return py::cast(ev);
        }
        }
    };
    auto cls_events_2 = py::class_<PyCanvas>(m, "Canvas");
    events_002(cls_events_2, wrapCanvasEvent);
    // ── mpl backend_bases submodule ─────────────────────────────
    auto bb = m.def_submodule("backend_bases");
    // ── mpl backend_bases event hierarchy ─────────────────────────
    // mpl Event(name, canvas, guiEvent=None).
    auto eventCanvas = [](const PyBbEvent& e) -> py::object {
        return e.fig ? canvasFor(e.fig) : py::none();
    };
    auto eventInaxes = [](const PyBbEvent& e) -> py::object {
        if (e.fig && e.inaxes) {
            ensureLayout(*e.fig);
            for (auto* ax : e.fig->fig().allAxes())
                if (ax == e.inaxes)
                    return py::cast(PyAxes{e.fig, ax});
        }
        return py::none();
    };
    py::class_<PyBbEvent> bbEvent(bb, "Event");
    events_003(bbEvent, eventCanvas);
    auto cls_events_3 = py::class_<PyLocationEvent, PyBbEvent>(bb, "LocationEvent");
    // mpl LocationEvent(name, canvas, x, y, guiEvent=None).
    events_004(cls_events_3, eventInaxes);
    auto cls_events_4 = py::class_<PyMouseEvent, PyLocationEvent>(bb, "MouseEvent");
    // mpl MouseEvent(name, canvas, x, y, button=None, *, key=None,
    //                step=0, dblclick=False, guiEvent=None).
    events_005(cls_events_4);
    auto cls_events_5 = py::class_<PyKeyEvent, PyLocationEvent>(bb, "KeyEvent");
    // mpl KeyEvent(name, canvas, key, x=0, y=0, guiEvent=None).
    events_006(cls_events_5);
    auto cls_events_6 = py::class_<PyPickEvent, PyBbEvent>(bb, "PickEvent");
    // mpl PickEvent(name, canvas, mouseevent, artist, guiEvent=None).
    events_007(cls_events_6);
    auto cls_events_7 = py::class_<PyResizeEvent, PyBbEvent>(bb, "ResizeEvent");
    // mpl ResizeEvent(name, canvas) → width/height from the canvas.
    events_008(cls_events_7);
    auto cls_events_8 = py::class_<PyDrawEvent, PyBbEvent>(bb, "DrawEvent");
    // mpl DrawEvent(name, canvas, renderer).
    events_009(cls_events_8);
    auto cls_events_9 = py::class_<PyCloseEvent, PyBbEvent>(bb, "CloseEvent");
    // mpl CloseEvent(name, canvas, guiEvent=None).
    events_010(cls_events_9);
    auto cls_events_10 = py::enum_<PyMouseButton>(bb, "MouseButton");
    // mpl backend_bases.MouseButton (IntEnum: LEFT=1 … FORWARD=9).
    events_011(cls_events_10);
    auto cls_events_11 = py::class_<PyTimer, std::shared_ptr<PyTimer>>(bb, "TimerBase");
    // mpl TimerBase(interval=None, callbacks=None).
    events_012(cls_events_11);
    auto cls_events_12 = py::class_<PyFigureManager>(bb, "FigureManagerBase");
    // mpl FigureManagerBase(canvas, num).
    events_013(cls_events_12, m);
    auto cls_events_13 = py::class_<PyNavToolbar>(bb, "NavigationToolbar2");
    // mpl NavigationToolbar2(canvas) — headless facade.
    events_014(cls_events_13);
    auto cls_events_14 = py::class_<PyRendererBase>(bb, "RendererBase");
    // mpl RendererBase — headless drawing facade.
    events_015(cls_events_14);
    auto cls_events_15 = py::class_<PyToolContainer>(bb, "ToolContainerBase");
    // mpl ToolContainerBase(toolmanager=None) + StatusbarBase.
    events_016(cls_events_15);
    auto cls_events_16 = py::class_<PyStatusbar>(bb, "StatusbarBase");
    events_017(cls_events_16, m);
    auto cls_events_17 = py::class_<PyWidget>(m, "Widget");
    // ── mpl Widget base ──────────────────────────────────────────
    events_018(cls_events_17);
    events_019(m);
}

} // namespace vpbind

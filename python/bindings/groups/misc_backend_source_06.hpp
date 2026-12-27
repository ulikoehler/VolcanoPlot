// Embedded mpl backend Python source — part 06
#pragma once
namespace vpbind {
inline const char* kMplBackendSource_06 = R"PY(        # mpl's base __init__ calls set_window_title — window must exist.
        self.window = None
        super().__init__(canvas, num)
        self._shown = False
        try:
            self.toolbar = NavigationToolbar2(canvas)
            self.toolbar.set_message = lambda *a, **k: None
        except Exception:
            self.toolbar = None

    def show(self):
        if self._shown:
            return
        self._shown = True
        w, h = self.canvas.get_width_height()
        cv = _vmpl.Canvas.windowed(int(w), int(h),
                                   f'Figure {self.num}')
        if cv is None:
            raise NonGuiException(
                'VolcanoPlot backend: cannot open a window '
                '(no display / GLFW unavailable)')
        self.canvas._cvw = cv
        self.window = cv
        _register(self)
        self.canvas.draw()

    def destroy(self, *args):
        _unregister(self)
        if self.canvas is not None:
            self.canvas._cvw = None
        self.window = None

    def _window_closed(self):
        self.canvas.callbacks.process(
            'close_event', CloseEvent('close_event', self.canvas))
        try:
            Gcf.destroy(self.num)
        except Exception:
            self.destroy()

    def _step(self):
        if self.window is None:
            return
        if not self.window.poll_events():
            self._window_closed()
            return
        self.canvas._dispatch_events()
        if (self.canvas._force_redraw or
                getattr(self.canvas.figure, 'stale', False)):
            self.canvas.draw()

    def resize(self, w, h):
        if self.window is not None:
            self.window.resize(int(w), int(h))

    def full_screen_toggle(self):
        if self.window is not None:
            self.window.toggle_fullscreen()

    def get_window_title(self):
        return f'Figure {self.num}'

    def set_window_title(self, title):
        if self.window is not None:
            self.window.set_title(str(title))

    @classmethod
    def start_main_loop(cls):
        _mainloop()


FigureCanvasVolcano.manager_class = FigureManagerVolcano

_managers = []


def _register(m):
    if m not in _managers:
        _managers.append(m)


def _unregister(m):
    if m in _managers:
        _managers.remove(m)


def _mainloop():
    while _managers:
        for m in list(_managers):
            m._step()
        time.sleep(0.008)


def show(*args, **kwargs):
    """plt.show() entry point: open all figures, then block."""
    block = kwargs.get('block')
    managers = Gcf.get_all_fig_managers()
    if not managers:
        return
    for m in managers:
        m.show()
    if block is None:
        block = not matplotlib.is_interactive()
    if block:
        _mainloop()


def draw_if_interactive():
    if matplotlib.is_interactive():
        m = Gcf.get_active()
        if m is not None:
            m.canvas.draw_idle()


backend_version = 'volcanoplot'
FigureCanvas = FigureCanvasVolcano
FigureManager = FigureManagerVolcano
)PY";
} // namespace vpbind

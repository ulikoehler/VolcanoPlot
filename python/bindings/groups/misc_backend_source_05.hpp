// Embedded mpl backend Python source — part 05
#pragma once
namespace vpbind {
inline const char* kMplBackendSource_05 = R"PY(        return points / 72.0 * self.dpi

    def get_canvas_width_height(self):
        return self.width, self.height

    def get_image_magnification(self):
        return self.dpi / 72.0

    def flipy(self):
        return True

    def option_image_nocomposite(self):
        return True

    def option_scale_image(self):
        # We handle the affine transform ourselves (GPU-side sampling),
        # so mpl can hand us the UNSAMPLED image when interpolation is
        # 'none' — avoids its software resample and shrinks uploads
        # (source-size instead of output-size textures).
        return True

    def new_gc(self):
        return GraphicsContextBase()


class _Timer(TimerBase):
    """threading.Timer-backed mpl TimerBase."""

    def __init__(self, interval=None, callbacks=None):
        super().__init__(interval=interval, callbacks=callbacks)
        self._t = None

    def _timer_start(self):
        self._schedule()

    def _timer_stop(self):
        if self._t is not None:
            self._t.cancel()
            self._t = None

    def _schedule(self):
        self._timer_stop()
        self._t = threading.Timer(max(self.interval, 1) / 1000.0,
                                  self._fire)
        self._t.daemon = True
        self._t.start()

    def _fire(self):
        try:
            TimerBase._on_timer(self)
        finally:
            if self._t is not None:
                self._schedule()


class FigureCanvasVolcano(FigureCanvasBase):
    required_interactive_framework = None
    filetypes = dict(FigureCanvasBase.filetypes)
    filetypes['png'] = 'Portable Network Graphics'
    filetypes['jpg'] = 'Joint Photographic Experts Group'
    filetypes['jpeg'] = 'Joint Photographic Experts Group'
    filetypes['tif'] = 'Tagged Image File Format'
    filetypes['tiff'] = 'Tagged Image File Format'
    filetypes['webp'] = 'WebP Image Format'
    filetypes['raw'] = 'Raw RGBA bitmap'
    filetypes['rgba'] = 'Raw RGBA bitmap'

    def __init__(self, figure=None):
        super().__init__(figure)
        self._cvw = None      # windowed canvas (set by the manager)
        self._rgba = None
        self._rgba_size = None
        self._renderer = None
        self._force_redraw = False
        self._cur_key = None

    # ── rendering ──
    def _canvas_px(self):
        w, h = self.get_width_height()
        return int(w), int(h)

    def _headless(self):
        # Canvases are pooled across figures: a headless canvas owns a
        # whole Vulkan instance+device (~0.8 s init), so allocating one
        # per figure would dominate every savefig. The canvas carries
        # no inter-frame state — begin_frame clears the op list.
        w, h = self._canvas_px()
        cv = _canvas_pool.get((w, h))
        if cv is None:
            cv = _vmpl.Canvas.headless(w, h)
            _canvas_pool[(w, h)] = cv
        return cv

    def _draw_into(self, cv):
        w, h = self._canvas_px()
        face = self.figure.get_facecolor()
        renderer = RendererVolcano(cv, self.figure.dpi, w, h)
        self._renderer = renderer
        cv.begin_frame()
        cv.clear(face if face[3] > 0 else (1, 1, 1, 1))
        self.figure.draw(renderer)
        renderer._flush_pending()
        cv.end_frame()
        rb = cv.readback()
        self._rgba = rb if rb else None
        self._rgba_size = (w, h) if rb else None
        self._force_redraw = False
        self.callbacks.process(
            'draw_event', DrawEvent('draw_event', self, renderer))

    def draw(self):
        cv = self._cvw if self._cvw is not None else self._headless()
        self._draw_into(cv)

    def draw_idle(self):
        self.draw()

    def get_renderer(self, cleared=False):
        w, h = self._canvas_px()
        cv = self._headless()
        return RendererVolcano(cv, self.figure.dpi, w, h)

    def buffer_rgba(self):
        # Reuse the last frame when the figure is unchanged — a render
        # costs ~100 ms, so savefig must not pay it twice (draw() plus
        # print_* both funnel through here).
        w, h = self._canvas_px()
        if (self._rgba is None or self._rgba_size != (w, h)
                or self._force_redraw
                or getattr(self.figure, 'stale', True)):
            self._draw_into(self._headless())
        return np.frombuffer(self._rgba, np.uint8).reshape(h, w, 4)

    # ── hardcopy ──
    def _print_pil(self, filename_or_obj, fmt, pil_kwargs, metadata=None):
        # Mirror FigureCanvasAgg._print_pil: mpl's PIL-based imsave
        # handles the uint8 RGBA buffer, dpi and metadata conventions.
        import matplotlib.image
        matplotlib.image.imsave(
            filename_or_obj, self.buffer_rgba(), format=fmt,
            origin="upper", dpi=self.figure.dpi, metadata=metadata,
            pil_kwargs=pil_kwargs)

    def print_png(self, filename_or_obj, *, metadata=None,
                  pil_kwargs=None, **kwargs):
        # Fast path: libpng in C++ (pHYs dpi + tEXt metadata), skipping
        # the PIL round trip. PIL stays for explicit pil_kwargs.
        if not pil_kwargs:
            self.buffer_rgba()
            if self._rgba is not None:
                data = _vmpl.png_encode(
                    self._rgba, *self._rgba_size,
                    float(self.figure.dpi), metadata)
                if data is not None:
                    if hasattr(filename_or_obj, 'write'):
                        filename_or_obj.write(data)
                    else:
                        with open(filename_or_obj, 'wb') as f:
                            f.write(data)
                    return
        self._print_pil(filename_or_obj, "png", pil_kwargs, metadata)

    def print_jpg(self, filename_or_obj, *, pil_kwargs=None, **kwargs):
        self._print_pil(filename_or_obj, "jpeg", pil_kwargs)

    print_jpeg = print_jpg

    def print_tif(self, filename_or_obj, *, pil_kwargs=None, **kwargs):
        self._print_pil(filename_or_obj, "tiff", pil_kwargs)

    print_tiff = print_tif

    def print_webp(self, filename_or_obj, *, pil_kwargs=None, **kwargs):
        self._print_pil(filename_or_obj, "webp", pil_kwargs)

    def print_raw(self, filename_or_obj, *args, **kwargs):
        self.buffer_rgba()
        if hasattr(filename_or_obj, 'write'):
            filename_or_obj.write(self._rgba)
        else:
            with open(filename_or_obj, 'wb') as f:
                f.write(self._rgba)

    print_rgba = print_raw

    # ── multi-variant hardcopy ──
    def print_vpvariants(self, filename_or_obj, *, variants=None,
                         metadata=None, facecolor=None, edgecolor=None,
                         orientation='portrait', bbox_inches_restore=None,
                         **kwargs):
        # All variants are encoded from this one rendered frame; the
        # filename argument is unused — each result carries 'data' bytes.
        self.buffer_rgba()
        if self._rgba is None or not variants:
            return []
        w, h = self._rgba_size
        return _vmpl.variants_encode(
            self._rgba, w, h, float(self.figure.dpi),
            variants, metadata) or []

    def savefig_variants(self, variants, *, dpi=None, bbox_inches=None,
                         pad_inches=None, metadata=None, **kwargs):
        """mpl-fig.savefig-style multi-variant export.

        ``variants`` accepts the same specs as
        ``volcanoplot.Figure.savefig_variants`` (paths/dicts — here the
        path only selects the format and labels the result). Returns a
        list of result dicts with a ``data`` bytes payload per variant.
        """
        return self.print_figure(
            None, dpi=dpi, format="vpvariants", bbox_inches=bbox_inches,
            pad_inches=pad_inches, variants=variants, metadata=metadata,
            **kwargs)

    # ── events / windowing ──
    def new_timer(self, *args, **kwargs):
        return _Timer(*args, **kwargs)

    def flush_events(self):
        if self._cvw is not None:
            if not self._cvw.poll_events():
                if self.manager is not None:
                    self.manager._window_closed()
            else:
                self._dispatch_events()

    def start_event_loop(self, timeout=0):
        deadline = (None if timeout is None or timeout <= 0
                    else time.monotonic() + timeout)
        while True:
            self.flush_events()
            if self._cvw is None:
                break
            if deadline is not None and time.monotonic() >= deadline:
                break
            time.sleep(0.005)

    def stop_event_loop(self):
        pass

    def resize(self, w, h):
        if self._cvw is not None:
            self._cvw.resize(int(w), int(h))
        self._force_redraw = True
        super().resize(int(w), int(h))

    def _dispatch_events(self):
        cv = self._cvw
        if cv is None:
            return
        fb_h = self.figure.bbox.height
        for (t, x, y, btn, btns, dbl, step, kc, code, text, sh, ct, al,
             ew, eh) in cv.take_events():
            my = fb_h - y
            if t == 'press':
                self._push_mouse('button_press_event', x, my,
                                 button=btn, dblclick=dbl)
            elif t == 'release':
                self._push_mouse('button_release_event', x, my,
                                 button=btn)
            elif t == 'motion':
                b = btn if btn else (
                    1 if btns & 1 else 2 if btns & 2 else
                    3 if btns & 4 else None)
                self._push_mouse('motion_notify_event', x, my,
                                 button=b)
            elif t == 'scroll':
                self._push_mouse('scroll_event', x, my,
                                 button=MouseButton.UP if step > 0
                                 else MouseButton.DOWN, step=step)
            elif t == 'keypress':
                self._cur_key = self._key_name(kc, code, sh, ct, al)
                self.callbacks.process(
                    'key_press_event',
                    KeyEvent('key_press_event', self, self._cur_key,
                             x, my))
            elif t == 'keyrelease':
                key = self._key_name(kc, code, False, False, False)
                self._cur_key = None
                self.callbacks.process(
                    'key_release_event',
                    KeyEvent('key_release_event', self, key, x, my))
            elif t == 'text':
                pass  # folded into keypress (ascii `key`)
            elif t == 'resize':
                self.resize(ew, eh)
            elif t == 'quit':
                if self.manager is not None:
                    self.manager._window_closed()

    def _push_mouse(self, name, x, y, button=None, dblclick=False,
                    step=0):
        b = None
        if button is not None:
            try:
                b = MouseButton(button)
            except (ValueError, TypeError):
                b = button
        ev = MouseEvent(name, self, x, y, button=b,
                        key=self._cur_key, step=step, dblclick=dblclick)
        self.callbacks.process(name, ev)

    @staticmethod
    def _key_name(kc, code, shift, ctrl, alt):
        named = {32: ' ', 256: 'escape', 257: 'enter', 258: 'tab',
                 259: 'backspace', 260: 'insert', 261: 'delete',
                 262: 'right', 263: 'left', 264: 'down', 265: 'up',
                 266: 'pageup', 267: 'pagedown', 268: 'home',
                 269: 'end', 340: 'shift', 341: 'ctrl', 342: 'alt',
                 343: 'super', 344: 'shift', 345: 'ctrl',
                 346: 'alt', 347: 'super'}
        if 290 <= code <= 301:
            name = f'f{code - 289}'
        else:
            name = named.get(code)
        if name is None:
            name = kc if kc and kc != '\x00' else ''
        mods = ''
        if ctrl and name != 'ctrl':
            mods += 'ctrl+'
        if alt and name != 'alt':
            mods += 'alt+'
        if shift and name != 'shift' and len(name) == 1:
            mods += 'shift+'
        return mods + name


class FigureManagerVolcano(FigureManagerBase):
    def __init__(self, canvas, num):
)PY";
} // namespace vpbind

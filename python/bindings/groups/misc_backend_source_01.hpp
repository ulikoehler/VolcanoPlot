// Embedded mpl backend Python source — part 01
#pragma once
namespace vpbind {
inline const char* kMplBackendSource_01 = R"PY(
# volcanoplot.mpl_backend — render real matplotlib through VolcanoPlot.
#
# Activated via matplotlib.use("module://volcanoplot.mpl_backend").
# mpl keeps its full Figure/Artist/layout machinery; this module only
# implements the rasterizer (RendererBase on the Vulkan MplCanvas),
# the offscreen canvas (savefig) and a GLFW window manager (show()).

import math
import sys
import threading
import time

import numpy as np

import matplotlib
from matplotlib import rcParams
from matplotlib._pylab_helpers import Gcf
from matplotlib.backend_bases import (
    CloseEvent, DrawEvent, FigureCanvasBase, FigureManagerBase,
    GraphicsContextBase, KeyEvent, LocationEvent, MouseButton,
    MouseEvent, NavigationToolbar2, NonGuiException, PickEvent,
    RendererBase, ResizeEvent, TimerBase)
from matplotlib.path import Path
from matplotlib.transforms import Affine2D

# `_vmpl` (the volcanoplot._mpl submodule) is injected into this
# module's globals by the extension before exec — `import volcanoplot`
# would re-enter module init because it is not yet in sys.modules.


def _flip_transform(height):
    return Affine2D().scale(1.0, -1.0).translate(0.0, height)


# Headless canvases are pooled by pixel size across all figures —
# each canvas owns a full Vulkan instance+device (~0.8 s to create).
_canvas_pool = {}


def _gv(gc, name, meth=None):
    """Fast gc property read via __dict__ (GraphicsContextBase stores
    all state as _<name> attrs; ~40ns/get vs ~µs per method call).
    Falls back to the getter for foreign gc implementations."""
    d = getattr(gc, '__dict__', None)
    if d is not None and name in d:
        return d[name]
    return getattr(gc, meth or name.lstrip('_'))()


def _gc_colors(gc, rgbFace):
    rgba = _gv(gc, '_rgb', 'get_rgb')
    alpha = _gv(gc, '_alpha', 'get_alpha')
    if alpha is None:
        alpha = 1.0
    if _gv(gc, '_forced_alpha', 'get_forced_alpha'):
        edge = (rgba[0], rgba[1], rgba[2], alpha)
        face = None if rgbFace is None else (
            rgbFace[0], rgbFace[1], rgbFace[2], alpha)
    else:
        edge = rgba
        face = rgbFace
    return face, edge


def _clip(gc, height, cache=None):
    """→ ((x,y,w,h) y-down px scissor | None, flat clip ring | None).
    `cache`: per-frame dict memoizing the scissor computation — mpl
    builds a fresh TransformedBbox per patch but the underlying
    (_bbox, _transform) pair is shared across thousands of calls."""
    clip = None
    rect = _gv(gc, '_cliprect', 'get_clip_rectangle')
    if rect is not None:
        ckey = None
        if cache is not None:
            b = getattr(rect, '_bbox', None)
            if b is not None:
                # TransformedBbox: the inner (bbox, transform) objects
                # are stable mpl objects shared by all patches of an
                # axes — key on their identity.
                ckey = ('t', id(b),
                        id(getattr(rect, '_transform', None)))
            else:
                pts = getattr(rect, '_points', None)
                if pts is not None:
                    ckey = ('b', pts.tobytes())
            if ckey is not None:
                clip = cache.get(ckey)
        if clip is None:
            # One get_points() beats four property accesses — each of
            # x0/y0/x1/y1 re-runs transform_affine internally.
            (x0, y0), (x1, y1) = rect.get_points()
            clip = (max(0, int(x0)), max(0, int(height - y1)),
                    max(1, int(x1 - x0)), max(1, int(y1 - y0)))
            if ckey is not None:
                cache[ckey] = clip
    ring = None
    tp = _gv(gc, '_clippath', 'get_clip_path')
    if tp is not None:
        if isinstance(tp, tuple):
            # (Path | None, Transform | None) pair.
            cp, ct = tp
        else:
            # Raw TransformedPath — same split get_clip_path() does.
            cp, ct = tp.get_transformed_path_and_affine()
            if cp is not None and not np.all(np.isfinite(cp.vertices)):
                cp = None
        if cp is None:
            return clip, None
        p = cp.transformed(
            _flip_transform(height)
            if ct is None else ct + _flip_transform(height))
        codes = p.codes
        verts = p.vertices
        best, cur = [], []
        for i, v in enumerate(verts):
            c = codes[i] if codes is not None else (
                Path.MOVETO if i == 0 else Path.LINETO)
            if c == Path.MOVETO:
                if len(cur) > len(best):
                    best = cur
                cur = [v]
            elif c == Path.CLOSEPOLY:
                if len(cur) > len(best):
                    best = cur
                cur = []
            else:
                cur.append(v)
        if len(cur) > len(best):
            best = cur
        if len(best) >= 3:
            ring = []
            for vx, vy in best:
                ring += [float(vx), float(vy)]
    return clip, ring


def _has_clip_path(gc):
    """True when gc carries a real clip Path (mpl 3.10 may return a
    (None, None) tuple for 'no clip path')."""
    d = getattr(gc, '__dict__', None)
    if d is not None and '_clippath' in d:
        tp = d['_clippath']
        if tp is None:
            return False
        # mpl get_clip_path: non-finite transformed verts → no clip.
        tpath, _ = tp.get_transformed_path_and_affine()
        return bool(np.all(np.isfinite(tpath.vertices)))
    cp = gc.get_clip_path()
    if cp is None:
        return False
    if isinstance(cp, tuple):
        return cp[0] is not None
    return True


def _convex_tris(v, codes):
    """Closed convex LINETO polygon → fan-triangulated (3k,2) verts for
    the tris batch, else None. Accepts the CLOSEPOLY form (n+1 verts,
    last code CLOSEPOLY) or the coincident-vertex form (v[-1]==v[0]).
    Scalar cross products on the small vertex list beat np.roll/np.any
    machinery at these sizes."""
    n = len(v)
    if n < 4 or n > 257:
        return None
    if codes is not None:
        if (len(codes) != n or codes[0] != Path.MOVETO or
                codes[-1] != Path.CLOSEPOLY or
                np.any(codes[1:-1] != Path.LINETO)):
            return None
        pts = v[:-1].tolist()
    else:
        if not (v[0] == v[-1]).all():
            return None
        pts = v[:-1].tolist()
    m = len(pts)
    if m < 3:
        return None
    sign = 0
    for i in range(m):
        x0, y0 = pts[i]
        x1, y1 = pts[(i + 1) % m]
        x2, y2 = pts[(i + 2) % m]
        z = (x1 - x0) * (y2 - y1) - (y1 - y0) * (x2 - x1)
        if z != 0:
            s = 1 if z > 0 else -1
            if sign == 0:
                sign = s
            elif s != sign:
                return None
    out = np.empty((3 * (m - 2), 2))
    for i in range(1, m - 1):
        out[3 * i - 3:3 * i] = (pts[0], pts[i], pts[i + 1])
    return out


# ── marker sprite classification ──────────────────────────────────
# mpl hands markers to the renderer as Path objects; the GPU
# point-sprite path needs a plot::MarkerStyle code. Classify by
# (nverts, codes, verts) signature against mpl's canonical marker paths
# (built lazily — half-filled/alt paths simply won't match and fall
# back to instanced polygon rendering).
_MARKER_SDF_CODES = {
    '.': 0, 'o': 1, 's': 2, 'D': 3, 'd': 4, '^': 5, 'v': 6, '<': 7,
    '>': 8, '1': 9, '2': 10, '3': 11, '4': 12, '+': 13, 'x': 14,
    'P': 15, 'X': 16, '*': 17, 'p': 18, 'h': 19, 'H': 20, '8': 21,
    '|': 22, '_': 23,
    # NOTE: ',' (pixel) is intentionally absent — its transformed path
    # is a unit square identical to 's' after normalisation. Mapping it
    # to the Square SDF is also more correct: mpl never scales ',' by
    # markersize, so its silhouette stays ~1px either way.
}
_marker_sigs = None


def _marker_sig(path):
    v = np.asarray(path.vertices, dtype=np.float64)
    if len(v):
        # mpl scales marker paths before handing them to the renderer
        # (e.g. scatter bakes the 0.5 unit transform into the path) —
        # normalize to a centred unit box so only the SHAPE matters.
        lo = v.min(axis=0)
        ext = np.maximum(v.max(axis=0) - lo, 1e-12)
        v = (v - (lo + 0.5 * ext)) / ext.max()
    c = path.codes
    # +0.0 normalises -0.0 which survives np.round and would break
    # the byte-wise comparison.
    return (len(v), c.tobytes() if c is not None else None,
            (np.round(v, 5) + 0.0).tobytes())


def _marker_sdf_code(path):
    """plot::MarkerStyle code for a canonical mpl marker Path, else None."""
    global _marker_sigs
    if _marker_sigs is None:
        from matplotlib.markers import MarkerStyle
        _marker_sigs = {}
        for ch, code in _MARKER_SDF_CODES.items():
            try:
                m = MarkerStyle(ch)
                # get_path() alone is the RAW unit shape ('s' and 'D'
                # share it); get_transform() carries the rotation /
                # scale that makes the real marker silhouette.
                p = m.get_path().transformed(m.get_transform())
                _marker_sigs[_marker_sig(p)] = code
            except Exception:
                pass
    return _marker_sigs.get(_marker_sig(path))


def _marker_rotation(t):
    """Rotation of a marker transform, or None when rotated/sheared —
    the sprite path only handles axis-aligned markers."""
    try:
        m = t.get_matrix()
    except Exception:
        return None
    if abs(m[0, 1]) > 1e-9 or abs(m[1, 0]) > 1e-9:
        return None
    return 0.0


def _family_of(prop):
    fam = prop.get_family()
    if isinstance(fam, (list, tuple)):
        fam = fam[0] if fam else 'sans-serif'
    return str(fam or 'sans-serif')


class RendererVolcano(RendererBase):
    """RendererBase that records mpl draw ops onto a Vulkan canvas."""

    def __init__(self, cv, dpi, width, height):
        super().__init__()
        self._cv = cv
        self.dpi = dpi
        self.width = float(width)
        self.height = float(height)
        self._flip = _flip_transform(height)
        # Deferred small-op batching: mpl issues thousands of individual
        # draw_path/draw_path_collection calls for bar()/eventplot().
        # Pending segments are kept in ARRIVAL ORDER — only consecutive
        # same-kind, same-style ops merge — so the emitted op sequence
        # preserves mpl's strict per-patch draw order exactly.
        self._pendSegs = []   # [kind, key, [verts...], [aux...]]
        self._pendN = 0
        # Per-frame memo for _clip scissor evaluation: bar/eventplot
        # storms hand us a fresh TransformedBbox per patch but the
        # underlying (bbox, transform) pair is shared — thousands of
        # identical get_points() computations become dict hits.
        self._clip_memo = {}

    def _defer(self, kind, key, verts, aux):
        """Accumulate a pure-fill ('t': verts=tris, aux=rgba4) or
        pure-stroke ('s': verts=verts, aux=codes) op. Consecutive
        compatible ops merge into the tail segment; anything else
        opens a new segment so draw order is never reordered."""
        segs = self._pendSegs
        if segs and segs[-1][0] is kind and segs[-1][1] == key:
            segs[-1][2].append(verts)
)PY";
} // namespace vpbind

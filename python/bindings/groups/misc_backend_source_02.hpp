// Embedded mpl backend Python source — part 02
#pragma once
namespace vpbind {
inline const char* kMplBackendSource_02 = R"PY(            segs[-1][3].append(aux)
        else:
            segs.append([kind, key, [verts], [aux]])
        self._pendN += len(verts)
        if self._pendN >= 262144:
            self._flush_pending()

    def _flush_pending(self):
        """Emit pending segments in order: 't' → one tris op per
        segment, 's' → one stroke path op per segment."""
        segs = self._pendSegs
        self._pendSegs = []
        self._pendN = 0
        for kind, key, vl, al in segs:
            verts = np.concatenate(vl)
            if kind == 't':
                self._cv.tris(
                    np.ascontiguousarray(verts, np.float64).ravel(),
                    np.ascontiguousarray(np.concatenate(al),
                                         np.float32), key)
            else:
                edge, lw, join, cap, clip = key
                self._cv.path(
                    np.ascontiguousarray(verts, np.float64).ravel(),
                    np.ascontiguousarray(np.concatenate(al), np.uint8),
                    None, edge, float(lw), None, join, cap, None,
                    None, clip, None)

    def _emit_path_op(self, verts, codes, face, edge, lw, join, cap,
                      clip):
        """Emit a no-dash/no-hatch path op; small stroke-only paths
        defer into the pending batch instead (identical rendering —
        strokes of concatenated subpaths are order-independent)."""
        if face is None or face[3] <= 0:
            v = np.asarray(verts)
            if v.ndim == 1:
                v = v.reshape(-1, 2)
            if len(v) <= 65536:
                self._defer('s', (edge, lw, join, cap, clip), v,
                            np.asarray(codes, np.uint8))
                return
        self._flush_pending()
        self._cv.path(np.asarray(verts, np.float64).ravel(),
                      np.asarray(codes, np.uint8), face, edge,
                      float(lw), None, join, cap, None, None,
                      clip, None)

    # ── abstract surface ──
    def _decimate_polyline(self, path, transform):
        """Per-pixel-column min/max envelope of a path, in pixel space.

        Only valid for x-monotonic open polylines under a near-diagonal
        affine transform — returns None otherwise. The zigzag
        (ymin,ymax)/(ymax,ymin) emission keeps adjacent columns
        connected edge-to-edge, matching stroke coverage."""
        vs = path.vertices
        n = len(vs)
        if path.codes is not None:
            cs = np.asarray(path.codes)
            if np.any((cs != Path.MOVETO) & (cs != Path.LINETO)):
                return None
        try:
            t = (transform + self._flip).frozen()
            p = t.transform(
                np.array([[0.0, 0.0], [1.0, 0.0], [0.0, 1.0]]))
        except Exception:
            return None
        a = p[1, 0] - p[0, 0]   # d(px)/dx
        b = p[2, 0] - p[0, 0]   # d(px)/dy — must be ~0
        c = p[1, 1] - p[0, 1]   # d(py)/dx — must be ~0
        if (not np.isfinite([a, b, c]).all() or a == 0
                or abs(b) > 1e-6 or abs(c) > 1e-6):
            return None
        xs = vs[:, 0]
        ys = vs[:, 1]
        dxs = np.diff(xs)
        if not np.all((dxs >= 0) | ~np.isfinite(dxs)):
            return None
        fin = np.isfinite(xs) & np.isfinite(ys)
        xf = xs[fin]
        yf = ys[fin]
        if len(xf) < 4:
            return None
        # Pixel column per finite point.
        cf = np.floor(a * xf + p[0, 0]).astype(np.int64)
        if a < 0:  # keep group order ascending
            cf = -cf
        span = int(cf.max() - cf.min() + 1)
        if len(xf) <= 4 * span:   # not actually oversampled
            return None
        gs = np.concatenate(
            ([0], np.flatnonzero(np.diff(cf) != 0) + 1))
        cols = cf[gs]
        ymin = np.minimum.reduceat(yf, gs)
        ymax = np.maximum.reduceat(yf, gs)
        # runs of adjacent columns (a missing column breaks the line)
        brk = np.concatenate(
            ([0], np.flatnonzero(np.diff(cols) != 1) + 1,
             [len(cols)]))
        out_v = []
        out_c = []
        e0 = p[0, 0]
        for r in range(len(brk) - 1):
            s, e = brk[r], brk[r + 1]
            rn = e - s
            xcd = (cols[s:e] + 0.5 - e0) / a
            lo = ymin[s:e]
            hi = ymax[s:e]
            evx = np.repeat(xcd, 2)
            evy = np.empty(2 * rn)
            evy[0::2] = lo
            evy[1::2] = hi
            out_v.append(np.column_stack([evx, evy]))
            oc = np.full(2 * rn, Path.LINETO, dtype=np.uint8)
            oc[0] = Path.MOVETO
            out_c.append(oc)
        if not out_v:
            return None
        verts = np.vstack(out_v)
        try:
            verts = t.transform(verts)
        except Exception:
            return None
        return (np.ascontiguousarray(verts, dtype=np.float64),
                np.concatenate(out_c))

    def draw_path(self, gc, path, transform, rgbFace=None):
        face, edge = _gc_colors(gc, rgbFace)
        if face is None and (edge is None or edge[3] <= 0):
            return
        lw = self.points_to_pixels(
            _gv(gc, '_linewidth', 'get_linewidth'))
        dashes = _gv(gc, '_dashes', 'get_dashes')
        # Huge stroked polylines: envelope-decimate in data space BEFORE
        # transforming — a single C++ pass over the vertex list instead
        # of a full transform + stroke of every point. Produces the same
        # per-column coverage at ~2·W verts. The C++ implementation is
        # segment-based (per-segment column coverage), so it also handles
        # non-x-monotonic polylines.
        if (face is None and (dashes[1] is None or len(dashes[1]) == 0)
                and len(path.vertices) > 65536
                and _gv(gc, '_hatch', 'get_hatch') is None
                and not _has_clip_path(gc)):
            try:
                m = (transform + self._flip).frozen().get_matrix()
                dec = _vmpl.decimate_polyline(
                    path.vertices, path.codes,
                    m[0, 0], m[0, 1], m[0, 2],
                    m[1, 0], m[1, 1], m[1, 2], int(self.width))
            except Exception:
                dec = self._decimate_polyline(path, transform)
            if dec is not None:
                verts, codes = dec
                clip, ring = _clip(gc, self.height, self._clip_memo)
                self._flush_pending()
                js = _gv(gc, '_joinstyle', 'get_joinstyle')
                cs = _gv(gc, '_capstyle', 'get_capstyle')
                self._cv.path(
                    verts.ravel(), codes, face, edge, float(lw), None,
                    js.name if hasattr(js, 'name') else js,
                    cs.name if hasattr(cs, 'name') else cs,
                    None, None, clip, ring)
                return
        # Small paths (bar/hist rectangles are emitted one draw_path
        # call per patch): defer same-style strokes and filled convex
        # quads into merged batches.
        nverts = len(path.vertices)
        if nverts <= 64 and _gv(gc, '_hatch', 'get_hatch') is None:
            ds = dashes[1] if dashes else None
            if ds is None or len(ds) == 0:
                clip, ring = _clip(gc, self.height, self._clip_memo)
                if ring is None:
                    hasF = face is not None and face[3] > 0
                    hasS = edge is not None and edge[3] > 0
                    # Only PURE fills and PURE strokes may batch — a
                    # fill+stroke patch must emit fill and edge together
                    # or a later patch's fill could wrongly cover this
                    # patch's edge (draw-order reordering).
                    if hasF != hasS:
                        try:
                            # transform + in-place y-flip: avoids
                            # building a composite Transform per patch.
                            tv = transform.transform(path.vertices)
                            tv[:, 1] = self.height - tv[:, 1]
                        except Exception:
                            return
                        codes = path.codes
                        if hasF:
                            tris = _vmpl.convex_tris(tv, codes)
                            if tris is not None:
                                self._defer(
                                    't', clip, tris,
                                    np.broadcast_to(
                                        np.asarray(face, np.float32),
                                        (len(tris), 4)))
                                return
                        else:
                            if codes is None:
                                codes = np.concatenate(
                                    [np.array([Path.MOVETO],
                                              dtype=np.uint8),
                                     np.full(max(0, nverts - 1),
                                             Path.LINETO,
                                             dtype=np.uint8)])
                            js = _gv(gc, '_joinstyle', 'get_joinstyle')
                            cs = _gv(gc, '_capstyle', 'get_capstyle')
                            self._defer(
                                's', (edge, lw,
                                      js.name if hasattr(js, 'name')
                                      else js,
                                      cs.name if hasattr(cs, 'name')
                                      else cs,
                                      clip),
                                np.asarray(tv, np.float64),
                                np.asarray(codes, np.uint8))
                            return
        self._flush_pending()
        try:
            tpath = path.transformed(transform + self._flip)
        except Exception:
            return
        verts = tpath.vertices
        codes = tpath.codes
        if codes is None:
            codes = np.concatenate(
                [np.array([Path.MOVETO], dtype=np.uint8),
                 np.full(max(0, len(verts) - 1), Path.LINETO,
                         dtype=np.uint8)])
        lw = self.points_to_pixels(
            _gv(gc, '_linewidth', 'get_linewidth'))
        dashes = _gv(gc, '_dashes', 'get_dashes')
        if dashes and dashes[1] is not None and len(dashes[1]):
            dashes = (self.points_to_pixels(dashes[0]),
                      [self.points_to_pixels(v) for v in dashes[1]])
        else:
            dashes = None
        clip, ring = _clip(gc, self.height, self._clip_memo)
        hatch = _gv(gc, '_hatch', 'get_hatch')
        js = _gv(gc, '_joinstyle', 'get_joinstyle')
        cs = _gv(gc, '_capstyle', 'get_capstyle')
        # Arrays go through the pybind buffer fast path — never tolist()
        # million-point arrays (per-element casts dominate otherwise).
        self._cv.path(
            np.asarray(verts, dtype=np.float64).ravel(),
            np.asarray(codes, dtype=np.uint8),
            face, edge, float(lw), dashes,
            js.name if hasattr(js, 'name') else js,
            cs.name if hasattr(cs, 'name') else cs,
            hatch if hatch else None,
            _gv(gc, '_hatch_color', 'get_hatch_color') if hatch else None,
            clip, ring)

    def draw_image(self, gc, x, y, im, transform=None):
        if im is None or im.size == 0:
            return
        im = np.asarray(im)
        if im.ndim == 2:
            im = np.stack([im, im, im, np.ones_like(im)], axis=-1)
        if im.shape[2] == 3:
            a = np.ones(im.shape[:2] + (1,), dtype=im.dtype)
            if im.dtype != np.uint8:
                im = np.concatenate([im, a], axis=-1)
            else:
                im = np.concatenate([im, a * 255], axis=-1)
        if im.dtype != np.uint8:
            im = (np.clip(im, 0, 1) * 255 + 0.5).astype(np.uint8)
        alpha = gc.get_alpha()
        if alpha is not None and alpha < 1.0:
            im = im.copy()
            im[..., 3] = np.clip(im[..., 3] * alpha + 0.5,
                                 0, 255).astype(np.uint8)
        self._flush_pending()
        h, w = im.shape[0], im.shape[1]
        if transform is not None:
            # Unsampled path (interpolation='none'): transform maps the
            # unit image to pixels; render nearest like Agg.
            pts = (transform + self._flip).transform(
                [[0, 0], [w, 0], [w, h], [0, h]])
            x0, y0 = pts[:, 0].min(), pts[:, 1].min()
            x1, y1 = pts[:, 0].max(), pts[:, 1].max()
            dst = (int(round(x0)), int(round(y0)),
                   max(1, int(round(x1 - x0))),
                   max(1, int(round(y1 - y0))))
            interp = 0
        else:
            dst = (int(round(x)), int(round(self.height - y - h)), w, h)
            interp = 1
        clip, _ = _clip(gc, self.height, self._clip_memo)
        self._cv.image(im.tobytes(), w, h, dst, interp, clip)

    def draw_text(self, gc, x, y, s, prop, angle, ismath=False,
                  mtext=None):
        if not s or ismath == 'TeX' and not s:
            return
        rgba = gc.get_rgb()
        alpha = gc.get_alpha()
        if alpha is None:
            alpha = 1.0
        color = ((rgba[0], rgba[1], rgba[2], alpha)
                 if gc.get_forced_alpha() else rgba)
)PY";
} // namespace vpbind

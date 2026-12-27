// Embedded mpl backend Python source — part 03
#pragma once
namespace vpbind {
inline const char* kMplBackendSource_03 = R"PY(        if color[3] <= 0:
            return
        size_px = prop.get_size_in_points() * self.dpi / 72.0
        family = _family_of(prop)
        style = str(prop.get_style())
        weight = str(prop.get_weight())
        clip, _ = _clip(gc, self.height, self._clip_memo)
        self._flush_pending()
        # mpl Text.draw applies `y = canvash - y` when renderer.flipy()
        # is True, so `y` arrives already in top-origin (Y-down) pixels
        # — use it verbatim. mpl angle is CCW in Y-up; the canvas rotates
        # CW in Y-down, hence -angle for the same visual direction.
        if ismath:
            self._cv.math_text(
                x, y, s, size_px, color, -angle,
                rcParams['mathtext.fontset'], family, style, weight,
                clip)
        else:
            self._cv.text(x, y, s, size_px, color, -angle,
                          family, style, weight, clip)

    def draw_gouraud_triangles(self, gc, points, colors, transform):
        self._flush_pending()
        pts = np.asarray(points, dtype=np.float64).reshape(-1, 2)
        cols = np.asarray(colors, dtype=np.float64).reshape(-1, 4)
        clip, _ = _clip(gc, self.height, self._clip_memo)
        # Regular structured grid -> a bilinear image reproduces gouraud
        # interpolation to sub-pixel accuracy (node colours become
        # texels), replacing millions of sub-pixel triangles by one
        # texture upload. mpl triangulates each cell with a centre node
        # (4 tris), so the detected grid may be at half-cell spacing —
        # in that case only the even-even corner nodes carry data.
        # For axis-aligned (diagonal) transforms the grid check runs in
        # data space and only the two bbox corners are transformed.
        try:
            m = transform.get_matrix()
            diag = (abs(m[0, 1]) < 1e-9 and abs(m[1, 0]) < 1e-9)
            gpts = pts if diag else \
                (transform + self._flip).transform(pts)
            xs, ys = gpts[:, 0], gpts[:, 1]
            # Grid spacing from a sample; all verts verified below.
            ns = min(xs.size, 65536)
            ux, uy = np.unique(xs[:ns]), np.unique(ys[:ns])
            if len(ux) > 1 and len(uy) > 1:
                dxs, dys = np.diff(ux), np.diff(uy)
                dx, dy = dxs.min(), dys.min()
                if (dx > 0 and dy > 0
                        and np.allclose(dxs, dx, atol=1e-6)
                        and np.allclose(dys, dy, atol=1e-6)):
                    x0, y0, x1, y1 = xs.min(), ys.min(), xs.max(), ys.max()
                    nx = int(round((x1 - x0) / dx)) + 1
                    ny = int(round((y1 - y0) / dy)) + 1
                    # Fused index + residual: fx = fractional grid
                    # coordinate, ix = rounded index; the residual check
                    # verifies every vertex actually sits on a node.
                    fx = (xs - x0) * (1.0 / dx)
                    fy = (ys - y0) * (1.0 / dy)
                    ix = np.rint(fx).astype(np.int32)
                    iy = np.rint(fy).astype(np.int32)
                    snap = max(dx * 1e-4, 1e-3 if diag else 0.05)
                    snapf = max(1e-4, snap / dx), max(1e-4, snap / dy)
                    if (0 <= ix.min() and 0 <= iy.min()
                            and ix.max() < nx and iy.max() < ny
                            and np.abs(fx - ix).max() < snapf[0]
                            and np.abs(fy - iy).max() < snapf[1]):
                        flat = iy * nx + ix
                        if np.bincount(flat,
                                       minlength=nx * ny).min() > 0:
                            gnx, gny = nx, ny
                            six, siy, gcols = flat % nx, flat // nx, cols
                        else:
                            # Centre-node triangulation: corner nodes
                            # sit at even indices on the fine grid.
                            gnx, gny = (nx + 1) // 2, (ny + 1) // 2
                            even = (ix % 2 == 0) & (iy % 2 == 0)
                            six = ix[even] // 2
                            siy = iy[even] // 2
                            if np.bincount(siy * gnx + six,
                                           minlength=gnx * gny
                                           ).min() <= 0:
                                raise ValueError("incomplete grid")
                            gcols = cols[even]
                        if gnx >= 128 and gny >= 128:
                            alpha = gc.get_alpha()
                            img = np.empty((gnx * gny, 4))
                            img[siy * gnx + six] = gcols
                            if alpha is not None:
                                img[:, 3] *= alpha
                            img = np.clip(img * 255.0 + 0.5, 0, 255)
                            img = np.ascontiguousarray(
                                img.astype(np.uint8).reshape(
                                    gny, gnx, 4))
                            if diag:
                                # Data-space iy/ix increase with data
                                # y/x; image rows run top-down, so a
                                # positive y scale (or negative x)
                                # requires flipping the texel order.
                                if m[1, 1] > 0:
                                    img = img[::-1]
                                if m[0, 0] < 0:
                                    img = img[:, ::-1]
                                img = np.ascontiguousarray(img)
                                lo = transform.transform(
                                    [[x0, y0]])[0]
                                hi = transform.transform(
                                    [[x1, y1]])[0]
                                px0 = min(lo[0], hi[0])
                                px1 = max(lo[0], hi[0])
                                py0 = self.height - max(lo[1], hi[1])
                                py1 = self.height - min(lo[1], hi[1])
                            else:
                                px0, py0, px1, py1 = x0, y0, x1, y1
                            dst = (int(round(px0)), int(round(py0)),
                                   max(1, int(round(px1 - px0))),
                                   max(1, int(round(py1 - py0))))
                            self._cv.image(img.tobytes(), gnx, gny,
                                           dst, 1, clip)
                            return
        except Exception:
            pass
        # Generic path: one vertex-colored triangle soup, one draw call.
        alpha = gc.get_alpha()
        if alpha is not None:
            cols = cols.copy()
            cols[:, 3] *= alpha
        pts = (transform + self._flip).transform(pts).astype(np.float32)
        self._cv.tris(pts, cols.astype(np.float32), clip)

    def draw_markers(self, gc, marker_path, marker_trans, path,
                     trans, rgbFace=None):
        # Instanced fast path: tessellate the marker once and place it
        # at every path vertex via the GPU instancer. Falls back to the
        # generic path-per-marker implementation for polygon clip paths
        # or hatches, which instancing cannot express.
        if _has_clip_path(gc) or _gv(gc, '_hatch', 'get_hatch') is not None:
            self._flush_pending()
            return super().draw_markers(gc, marker_path, marker_trans,
                                        path, trans, rgbFace)
        face, edge = _gc_colors(gc, rgbFace)
        if face is None and (edge is None or edge[3] <= 0):
            return
        codes = path.codes
        n = len(path.vertices)
        if n == 0:
            return
        # mpl places a marker at each segment's endpoint — every vertex
        # except curve control points (a CURVE3/CURVE4 vertex followed
        # by the same curve code is a control point).
        if codes is None:
            mask = np.ones(n, dtype=bool)
        else:
            codes = np.asarray(codes)
            nxt = np.empty(n, dtype=np.uint8)
            nxt[:-1] = codes[1:]
            nxt[-1] = 0
            mask = ~(((codes == Path.CURVE3) & (nxt == Path.CURVE3)) |
                     ((codes == Path.CURVE4) & (nxt == Path.CURVE4)) |
                     (codes == Path.CLOSEPOLY))
        verts = trans.transform(path.vertices[mask])
        if len(verts) == 0:
            return
        inst_xy = self._flip.transform(verts)
        finite = np.isfinite(inst_xy).all(axis=1)
        inst_xy = inst_xy[finite]
        if len(inst_xy) == 0:
            return
        clip, _ = _clip(gc, self.height, self._clip_memo)
        lw = self.points_to_pixels(
            _gv(gc, '_linewidth', 'get_linewidth'))
        # Marker paths are authored Y-up; mirror the template so it
        # appears upright in our Y-down canvas (as Agg does).
        tpl = marker_path.transformed(
            marker_trans + Affine2D().scale(1.0, -1.0))
        # ── sprite fast path: a recognised marker within the point-size
        # limit renders as one vertex per marker. marker_trans carries
        # the marker's own shape transform (e.g. 'D' is a rotated 's'
        # path), so the signature must be taken of the fully
        # transformed silhouette — any residual rotation would change
        # the normalised verts and simply fail the match. An edge in
        # the same colour as the face is folded into the diameter
        # (a stroke of width lw extends the silhouette by lw/2 per
        # side); a genuinely different edge colour needs the instanced
        # polygon path to keep the visible outline.
        try:
            # Y-up silhouette (same space the canonical signatures use).
            mcode = _marker_sdf_code(marker_path.transformed(marker_trans))
        except Exception:
            mcode = None
        if mcode is not None and len(tpl.vertices):
            diam = 2.0 * float(np.abs(tpl.vertices).max())
            stroke_face = (edge is not None and face is not None
                           and edge[3] > 0
                           and np.allclose(edge, face))
            no_edge = edge is None or edge[3] <= 0
            if (stroke_face or no_edge) and \
                    diam + (lw if stroke_face else 0) \
                    <= self._cv.max_point_size:
                if stroke_face:
                    diam += lw
                fillmode = 0.0 if (face is not None
                                   and face[3] > 0) else 5.0
                ucol = face if fillmode == 0.0 else edge
                self._flush_pending()
                self._cv.points(
                    np.ascontiguousarray(inst_xy).ravel(),
                    None, np.array([diam]), ucol,
                    float(mcode), fillmode, 5.0, 0.0, clip)
                return
        tc = tpl.codes
        if tc is None:
            tc = np.concatenate(
                [np.array([Path.MOVETO], dtype=np.uint8),
                 np.full(len(tpl.vertices) - 1, Path.LINETO,
                         dtype=np.uint8)])
        self._flush_pending()
        self._cv.instances(
            np.asarray(tpl.vertices, dtype=np.float64).ravel(),
            np.asarray(tc, dtype=np.uint8),
            inst_xy.ravel(),
            None,
            face if face is not None else (0, 0, 0, 0),
            float(lw), gc.get_joinstyle(), gc.get_capstyle(),
            None,
            edge if edge is not None else (0, 0, 0, 0),
            None,
            clip)

    def draw_path_collection(self, gc, master_transform, paths,
                             all_transforms, offsets, offset_trans,
                             facecolors, edgecolors, linewidths,
                             linestyles, antialiaseds, urls,
                             offset_position):
        # Instanced fast path: one tessellated template + one instance
        # array per distinct (path, transform, linewidth) group instead
        # of one fill+stroke per marker. Falls back to the per-item
        # path calls for anything instancing cannot express.
        Npaths = max(len(paths), len(all_transforms))
        Noffsets = len(offsets)
        N = max(Npaths, Noffsets)
        try:
            n_lw = len(set(float(v) for v in linewidths))
        except Exception:
            n_lw = 1
        dashed = any(ls is not None and ls[1] is not None and len(ls[1])
                     for ls in linestyles)
        if (_gv(gc, '_hatch', 'get_hatch') is not None
                or _has_clip_path(gc) or dashed or n_lw > 1
                or (len(facecolors) == 0 and len(edgecolors) == 0)):
            return super().draw_path_collection(
                gc, master_transform, paths, all_transforms, offsets,
                offset_trans, facecolors, edgecolors, linewidths,
                linestyles, antialiaseds, urls, offset_position)
        try:
            # offsets -> display -> canvas y-flip in a single transform
            toffs = ((offset_trans + self._flip).transform(offsets)
                     if Noffsets else np.zeros((1, 2)))
            flipv = Affine2D().scale(1.0, -1.0)
            alpha = _gv(gc, '_alpha', 'get_alpha')
            clip, _ = _clip(gc, self.height, self._clip_memo)
            lw = (self.points_to_pixels(float(linewidths[0]))
                  if len(linewidths)
                  else self.points_to_pixels(
                      _gv(gc, '_linewidth', 'get_linewidth')))
            lw = float(lw)
            join = _gv(gc, '_joinstyle', 'get_joinstyle')
            join = join.name if hasattr(join, 'name') else join
            cap = _gv(gc, '_capstyle', 'get_capstyle')
            cap = cap.name if hasattr(cap, 'name') else cap

            def sel_colors(arr, idx):
                if not len(arr):
                    return None
                c = np.asarray(arr, dtype=np.float64)
                c = c[idx % len(c)]
                if c.ndim == 1:
                    c = c.reshape(-1, 4)
                if alpha is not None:
                    c = c * np.array([1, 1, 1, alpha])
                # mpl treats alpha==0 entries as 'none'.
                return np.ascontiguousarray(c)

            # order[i] = the PATH index of item i (mpl cycles paths,
            # not transforms — Npaths counts all_transforms too).
            order = np.arange(N) % max(len(paths), 1)
            pv = [p.vertices for p in paths]
            plens = np.array([v.shape[0] for v in pv], dtype=np.int64)
            pc = [None] * len(paths)
            simple = True
            code_cache = {}
            for i, (p, n) in enumerate(zip(paths, plens)):
                c0 = p.codes
                if c0 is None:
                    c0 = code_cache.get(n)
                    if c0 is None:
                        c0 = np.empty(n, dtype=np.uint8)
                        c0[0] = Path.MOVETO
                        c0[1:] = Path.LINETO
                        code_cache[n] = c0
                elif np.any((c0 != Path.MOVETO)
                            & (c0 != Path.LINETO)
)PY";
} // namespace vpbind

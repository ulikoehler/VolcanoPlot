// Embedded mpl backend Python source — part 04
#pragma once
namespace vpbind {
inline const char* kMplBackendSource_04 = R"PY(                            & (c0 != Path.CLOSEPOLY)):
                    simple = False
                    break
                pc[i] = c0
            n_groups = len(np.unique(order))
            # Lean path: one (face, edge) style and a uniform transform —
            # the common case (eventplot rows, single-colour LineCollections,
            # bar/hist rects). Skip the grouping machinery entirely and
            # emit a single concatenated path op.
            if (simple and len(facecolors) <= 1
                    and len(edgecolors) <= 1
                    and len(all_transforms) <= 1
                    and n_groups > 1 and plens.max() <= 4096):
                t0 = (all_transforms[0]
                      if len(all_transforms) else None)
                t0 = ((t0 if isinstance(t0, Affine2D)
                       else Affine2D(t0))
                      if t0 is not None else Affine2D())
                tall = t0 + master_transform + flipv
                tv = tall.transform(np.concatenate([pv[j] for j in order]))
                if Noffsets:
                    tv = tv + np.repeat(toffs[np.arange(N) % Noffsets],
                                        plens[order], axis=0)
                fc = (tuple(np.asarray(facecolors, np.float64)[0])
                      if len(facecolors) else None)
                ec = (tuple(np.asarray(edgecolors, np.float64)[0])
                      if len(edgecolors) else None)
                if alpha is not None:
                    m = np.array([1, 1, 1, alpha])
                    fc = None if fc is None else tuple(np.asarray(fc) * m)
                    ec = None if ec is None else tuple(np.asarray(ec) * m)
                self._emit_path_op(
                    np.asarray(tv, np.float64),
                    np.concatenate([pc[j] for j in order]),
                    fc, ec, lw, join, cap, clip)
                return
            # Many DISTINCT small paths (eventplot, bar/hist rects,
            # LineCollections): concatenating per (face, edge) colour
            # group into a handful of path ops beats both per-path
            # draw_path calls and per-group instancing. Curved paths
            # are excluded (they need per-path flattening anyway).
            # Distinct small paths (or a small collection) concat into
            # one path op per style group; a single path repeated many
            # times is better served by instancing below.
            batch_ok = (n_groups > 1 or N < 32)
            if batch_ok and simple and plens.size and plens.max() <= 4096:
                items = np.arange(N)
                # Per-item style key: (face, edge) pair. mpl treats
                # missing colours as 'none'.
                fca = (np.asarray(facecolors, np.float64)
                       .reshape(-1, 4) if len(facecolors)
                       else np.zeros((1, 4)))
                eca = (np.asarray(edgecolors, np.float64)
                       .reshape(-1, 4) if len(edgecolors)
                       else np.zeros((1, 4)))
                keys = np.concatenate(
                    [fca[items % len(fca)],
                     eca[items % len(eca)]], axis=1)
                uniq = np.unique(keys, axis=0)
                if len(uniq) <= 32:
                    t0 = (all_transforms[0]
                          if len(all_transforms) else None)
                    uniform_t = (len(all_transforms) == 0
                                 or all(t is t0
                                        for t in all_transforms))
                    for uc in uniq:
                        sel = items[np.all(keys == uc, axis=1)]
                        selp = order[sel]
                        vparts = [pv[j] for j in selp]
                        cparts = [pc[j] for j in selp]
                        if uniform_t:
                            tall = (((t0 if isinstance(t0, Affine2D)
                                      else Affine2D(t0))
                                     if t0 is not None
                                     else Affine2D())
                                    + master_transform + flipv)
                            tv = tall.transform(
                                np.concatenate(vparts))
                            if Noffsets:
                                tv = tv + np.repeat(
                                    toffs[sel % len(toffs)],
                                    plens[selp], axis=0)
                        else:
                            vs = []
                            for i, j in zip(sel, selp):
                                t = all_transforms[
                                    i % len(all_transforms)]
                                v = ((t if isinstance(t, Affine2D)
                                      else Affine2D(t))
                                     + master_transform +
                                     flipv).transform(pv[j])
                                vs.append(
                                    v + toffs[i % len(toffs)])
                            tv = np.concatenate(vs)
                        fc = uc[:4]; ec = uc[4:]
                        if alpha is not None:
                            fc = fc * np.array([1, 1, 1, alpha])
                            ec = ec * np.array([1, 1, 1, alpha])
                        self._emit_path_op(
                            np.asarray(tv, np.float64),
                            np.concatenate(cparts),
                            tuple(fc) if len(facecolors) else None,
                            tuple(ec) if len(edgecolors) else None,
                            lw, join, cap, clip)
                    return
            if N < 32:
                return super().draw_path_collection(
                    gc, master_transform, paths, all_transforms,
                    offsets, offset_trans, facecolors, edgecolors,
                    linewidths, linestyles, antialiaseds, urls,
                    offset_position)
            # Per-item marker transforms (variable-size scatter etc.):
            # diagonal entries become per-instance template scales;
            # rotated/sheared markers cannot be instanced.
            ta = (np.asarray(all_transforms, dtype=np.float64)
                  if len(all_transforms) else None)
            if ta is not None and (
                    np.abs(ta[:, 0, 1]).max() > 1e-9
                    or np.abs(ta[:, 1, 0]).max() > 1e-9):
                return super().draw_path_collection(
                    gc, master_transform, paths, all_transforms,
                    offsets, offset_trans, facecolors, edgecolors,
                    linewidths, linestyles, antialiaseds, urls,
                    offset_position)
            for pid in np.unique(order):
                sel = np.nonzero(order == pid)[0]
                toff = toffs[sel % len(toffs)]
                ok = np.isfinite(toff).all(axis=1)
                sel, toff = sel[ok], toff[ok]
                if len(sel) == 0:
                    continue
                path = paths[pid % len(paths)]
                # Identity item transform: per-instance scales carry
                # the per-item marker size.
                tpl = path.transformed(master_transform + flipv)
                tc = tpl.codes
                if tc is None:
                    tc = np.concatenate(
                        [np.array([Path.MOVETO], dtype=np.uint8),
                         np.full(len(tpl.vertices) - 1, Path.LINETO,
                                 dtype=np.uint8)])
                scale = None
                if ta is not None:
                    tsel = ta[sel % len(ta)]
                    scale = np.stack([tsel[:, 0, 0], tsel[:, 1, 1]],
                                     axis=1)
                fc = sel_colors(facecolors, sel)
                ec = sel_colors(edgecolors, sel)
                no_face = len(facecolors) == 0
                no_edge = len(edgecolors) == 0 or lw <= 0
                # ── point-sprite path: one vertex per marker ──
                mcode = _marker_sdf_code(path)
                if mcode is not None and len(tpl.vertices):
                    diam0 = 2.0 * float(np.abs(tpl.vertices).max())
                    ec_dead = ec is None or not np.any(ec[:, 3] > 0)
                    fc_dead = fc is None or not np.any(fc[:, 3] > 0)
                    same_ec = (not ec_dead and not fc_dead
                               and np.allclose(ec, fc))
                    if ec_dead or same_ec:
                        sx = (np.abs(scale[:, 0])
                              if scale is not None
                              else np.ones(len(sel)))
                        sizes = diam0 * sx + (lw if same_ec else 0.0)
                        if sizes.size and \
                                sizes.max() <= self._cv.max_point_size:
                            fill = 0.0 if not fc_dead else 5.0
                            cols = (fc if not fc_dead else ec).ravel()
                            self._flush_pending()
                            self._cv.points(
                                np.ascontiguousarray(toff).ravel(),
                                cols, sizes, (0, 0, 0, 0),
                                float(mcode), fill, 5.0, 0.0, clip)
                            continue
                self._flush_pending()
                self._cv.instances(
                    np.asarray(tpl.vertices, dtype=np.float64).ravel(),
                    np.asarray(tc, dtype=np.uint8),
                    toff.ravel(),
                    fc, (0, 0, 0, 0) if no_face else (0, 0, 0, 0),
                    lw, join, cap,
                    None if no_edge else ec,
                    (0, 0, 0, 0),
                    scale.ravel() if scale is not None else None,
                    clip)
        except Exception:
            return super().draw_path_collection(
                gc, master_transform, paths, all_transforms, offsets,
                offset_trans, facecolors, edgecolors, linewidths,
                linestyles, antialiaseds, urls, offset_position)

    def draw_quad_mesh(self, gc, master_transform, meshWidth, meshHeight,
                       coordinates, offsets, offsetTrans, facecolors,
                       antialiased, edgecolors):
        # Batched: expand the mesh into one vertex-colored triangle soup
        # (2 tris per quad). Edges fall back to the generic path when
        # they carry a distinct color + nonzero linewidth.
        lw = gc.get_linewidth()
        if len(edgecolors) and lw > 0:
            return super().draw_quad_mesh(
                gc, master_transform, meshWidth, meshHeight,
                coordinates, offsets, offsetTrans, facecolors,
                antialiased, edgecolors)
        coords = np.ma.getdata(coordinates)
        pts = (master_transform + self._flip).transform(
            np.asarray(coords, dtype=np.float64).reshape(-1, 2))
        pts = pts.reshape(tuple(coords.shape[:2]) + (2,))
        N = meshWidth * meshHeight
        offs = np.zeros((meshHeight, meshWidth, 2))
        if offsets is not None and len(offsets):
            # mpl cycles offsets over cells (often a single [0,0]).
            # Offsets are DELTAS: flip the Y sign only — the height
            # translate in self._flip does not apply to offsets.
            o = offsetTrans.transform(np.asarray(offsets))
            o = Affine2D().scale(1.0, -1.0).transform(o)
            offs = o[np.arange(N) % len(o)].reshape(
                meshHeight, meshWidth, 2)
        fc = np.asarray(facecolors, dtype=np.float64).reshape(-1, 4)
        alpha = gc.get_alpha()
        if alpha is not None:
            fc = fc * np.array([1, 1, 1, alpha])

        # Image fast path: a flat-shaded, regular, axis-aligned grid is
        # pixel-identical to a nearest-neighbour image — upload one
        # texture instead of rasterizing 2*N sub-pixel triangles (the
        # dominant cost on the GPU for dense meshes). mpl enumerates
        # cells row-major over (dim0, dim1); the x axis may lie along
        # either dimension, so detect which one carries x.
        if (coords.shape[:2] == (meshHeight + 1, meshWidth + 1)
                and len(fc) == N and np.all(offs == offs[0, 0])):
            D0, D1 = meshHeight, meshWidth
            # x along axis1 (xs = row-0 x profile) vs axis0 (col-0).
            if (abs(pts[-1, 0, 0] - pts[0, 0, 0])
                    > abs(pts[0, -1, 0] - pts[0, 0, 0])):
                # x varies along axis0 → cell (i,j): x∈[xs_i,xs_{i+1}],
                # y∈[ys_j,ys_{j+1}]; fc[i*D1+j] → img[j, i].
                xs, ys = pts[:, 0, 0], pts[0, :, 1]
                ok = (np.allclose(pts[:, :, 0], xs[:, None], atol=1e-3)
                      and np.allclose(pts[:, :, 1], ys[None, :],
                                      atol=1e-3))
                def mkimg(fc8):
                    return fc8.reshape(D0, D1, 4).transpose(1, 0, 2)
            else:
                xs, ys = pts[0, :, 0], pts[:, 0, 1]
                ok = (np.allclose(pts[:, :, 0], xs[None, :], atol=1e-3)
                      and np.allclose(pts[:, :, 1], ys[:, None],
                                      atol=1e-3))
                def mkimg(fc8):
                    return fc8.reshape(D0, D1, 4)
            if (ok
                    and np.allclose(np.diff(xs), xs[1] - xs[0],
                                    atol=1e-3)
                    and np.allclose(np.diff(ys), ys[1] - ys[0],
                                    atol=1e-3)):
                img = np.clip(fc * 255.0 + 0.5, 0, 255).astype(np.uint8)
                img = np.ascontiguousarray(mkimg(img))
                if xs[-1] < xs[0]:
                    img = np.ascontiguousarray(img[:, ::-1])
                if ys[-1] < ys[0]:
                    img = np.ascontiguousarray(img[::-1])
                clip, _ = _clip(gc, self.height, self._clip_memo)
                x0 = min(xs[0], xs[-1]) + offs[0, 0, 0]
                y0 = min(ys[0], ys[-1]) + offs[0, 0, 1]
                x1 = max(xs[0], xs[-1]) + offs[0, 0, 0]
                y1 = max(ys[0], ys[-1]) + offs[0, 0, 1]
                dst = (int(round(x0)), int(round(y0)),
                       max(1, int(round(x1 - x0))),
                       max(1, int(round(y1 - y0))))
                self._flush_pending()
                self._cv.image(img.tobytes(), img.shape[1],
                               img.shape[0], dst, 0, clip)
                return

        a = pts[:-1, :-1] + offs
        b = pts[:-1, 1:] + offs
        c = pts[1:, 1:] + offs
        d = pts[1:, :-1] + offs
        quads = np.stack([a, b, c, a, c, d], axis=2).reshape(-1, 6, 2)
        ok = np.isfinite(quads).all(axis=(1, 2))
        cols = np.repeat(fc, 6, axis=0).reshape(-1, 6, 4)
        clip, _ = _clip(gc, self.height, self._clip_memo)
        self._flush_pending()
        self._cv.tris(quads[ok].reshape(-1, 2),
                      cols[ok].reshape(-1, 4), clip)

    def get_text_width_height_descent(self, s, prop, ismath):
        size_px = prop.get_size_in_points() * self.dpi / 72.0
        family = _family_of(prop)
        style = str(prop.get_style())
        weight = str(prop.get_weight())
        if ismath:
            w, h, asc = self._cv.measure_math(
                s, size_px, rcParams['mathtext.fontset'], family,
                style, weight)
        else:
            w, h, asc = self._cv.measure_text(s, size_px, family,
                                              style, weight)
        return w, h, max(0.0, h - asc)

    # ── canvas metrics ──
    def points_to_pixels(self, points):
)PY";
} // namespace vpbind

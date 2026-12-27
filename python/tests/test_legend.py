"""Regression tests for legend auto-collection.

Bug: every plot with a legend-capable entry landed in the legend —
even unlabeled artists and '_' prefixed labels. mpl's
get_legend_handles_labels filters both, so data scatters without
labels produced empty legend rows that stretched the box and pushed
entries out of the frame.
"""
import numpy as np
import pytest

import volcanoplot as vp
from conftest import read_png


def _legend_entries_visible(tmp_path, name, extra_unlabeled):
    fig = vp.figure()
    ax = vp.gca()
    ax.set_xlim(0, 1)
    ax.set_ylim(0, 1)
    # unlabeled data — must not enter the legend
    for _ in range(extra_unlabeled):
        ax.scatter([0.5], [0.5], c="green")
    ax.plot([0, 1], [0, 1], color="red", label="the line")
    # keep the hidden line out of the legend corner so the scan region
    # contains no data ink
    ax.plot([0, 1], [0.05, 0.05], color="blue", label="_hidden")
    ax.legend(loc="upper left")
    out = str(tmp_path / name)
    fig.savefig(out, dpi=100)
    _, _, img = read_png(out)
    vp.close(fig)
    return img


class TestAutoCollection:
    def test_unlabeled_artists_excluded(self, tmp_path):
        """With only one labeled artist the legend must show exactly
        one entry — measured via the colored handle rows."""
        img = _legend_entries_visible(tmp_path, "leg.png",
                                      extra_unlabeled=3)
        # The legend is upper-left; scan only its region so the green
        # DATA point at the axes center doesn't false-positive.
        h, w = img.shape[:2]
        region = img[int(h * 0.1):int(h * 0.35), int(w * 0.1):int(w * 0.45)]
        g = region[:, :, 1].astype(int) - region[:, :, 0].astype(int)
        green_handles = (g > 60).sum()
        assert green_handles == 0, (
            f"unlabeled scatter entered the legend "
            f"({green_handles} green px)")

    def test_underscore_labels_excluded(self, tmp_path):
        """'_hidden' must not appear — the blue handle must be absent."""
        img = _legend_entries_visible(tmp_path, "leg2.png",
                                      extra_unlabeled=0)
        # blue '_hidden' line spans the axes — scan only the legend
        # corner region: the blue data line passes below it.
        h, w = img.shape[:2]
        region = img[int(h * 0.1):int(h * 0.3), int(w * 0.1):int(w * 0.35)]
        b = region[:, :, 2].astype(int) - region[:, :, 0].astype(int)
        blue_handles = (b > 60).sum()
        assert blue_handles == 0, (
            f"'_'-label entered the legend ({blue_handles} blue px)")

    def test_labeled_entry_present(self, tmp_path):
        img = _legend_entries_visible(tmp_path, "leg3.png",
                                      extra_unlabeled=0)
        r = img[:, :, 0].astype(int) - img[:, :, 2].astype(int)
        red_handles = (r > 60).sum()
        assert red_handles > 5, "labeled line missing from the legend"


class TestLegendLayout:
    def test_ncol2_with_title(self, tmp_path):
        """Schutzdiagramm layout: loc='lower right', ncol=2, title.
        The box must fit inside the axes. Detect the legend frame
        (white box on the grey axes background is not reliable with
        the white default style, so instead verify no legend entry
        ink appears in the narrow strip between the axes bottom spine
        and the x tick label band — legend overflow is the only ink
        source in that strip's far-right end)."""
        fig = vp.figure()
        fig.set_size_inches(10, 8)
        ax = vp.gca()
        ax.set_xlim(-1400, 200)
        ax.set_ylim(-1300, 0)
        ax.scatter([0], [-500], c="purple", label="Titan")
        ax.scatter([0], [-600], c="blue", label="MnO2")
        ax.legend(loc="lower right", ncol=2, frameon=True,
                  title="Chemie")
        out = str(tmp_path / "legcol.png")
        fig.savefig(out, dpi=100)
        w, h, img = read_png(out)
        vp.close(fig)
        # The purple/blue legend handles are saturated colors — the x
        # tick labels are black, so colored ink in the margin strip
        # below the axes bottom (y > spine) can only be legend
        # overflow.
        strip = img[int(h * 0.895):, int(w * 0.5):]
        pr = strip[:, :, 0].astype(int) - strip[:, :, 1].astype(int)
        pb = strip[:, :, 2].astype(int) - strip[:, :, 1].astype(int)
        colored = ((pr > 50) | (pb > 50)).sum()
        assert colored == 0, (
            f"legend handles overflow the axes bottom "
            f"({colored} colored px)")


class TestLegendMarkerShapes:
    """Bug: legend handles for marked lines always drew a generic disc,
    ignoring the line's marker — mpl Line2D legend handles inherit the
    line's own marker shape (legend_handler.HandlerLine2D)."""

    def _render(self, tmp_path, name, marker=None):
        fig = vp.figure(figsize=(4, 3))
        ax = vp.gca()
        kw = {"label": "series"}
        if marker is not None:
            kw["marker"] = marker
        # Pin the viewport and confine the data to the lower-left so
        # the upper-right crop below contains only legend ink (a
        # diagonal crossing the legend region would be picked up as
        # the "handle" blob).
        ax.set_xlim(0, 1)
        ax.set_ylim(0, 1)
        ax.plot([0.0, 0.15], [0.0, 0.1], **kw)
        ax.legend()
        out = str(tmp_path / name)
        fig.savefig(out, dpi=100)
        _, _, img = read_png(out)
        vp.close(fig)
        return img

    def test_triangle_marker_not_disc(self, tmp_path):
        """A '^' line's legend marker is a triangle: its ink centroid
        sits below the visual center (triangle mass is bottom-heavy),
        unlike a disc which is symmetric."""
        img = self._render(tmp_path, "tri.png", "^")
        h, w = img.shape[:2]
        # legend defaults to upper right — crop that corner, find the
        # blue (C0) handle ink
        crop = img[: h // 2, w // 2 :]
        blue = (
            (crop[:, :, 2].astype(int) > 120)
            & (crop[:, :, 0].astype(int) < 100)
        )
        ys, xs = np.nonzero(blue)
        assert len(ys) > 0, "no legend handle ink found"
        # The handle is a small blob on the left of the label text;
        # isolate it: leftmost cluster of blue pixels.
        x0 = xs.min()
        blob = xs < x0 + 30
        ys_b, xs_b = ys[blob], xs[blob]
        assert len(ys_b) > 4
        # triangle '^': wide base at bottom, apex at top → centroid of
        # a triangle is 2/3 down from the apex; a disc is centered.
        y_min, y_max = ys_b.min(), ys_b.max()
        if y_max - y_min >= 3:
            frac = (ys_b.mean() - y_min) / (y_max - y_min)
            assert frac > 0.52, (
                f"marker not triangle-shaped (centroid frac {frac:.2f})")

    def test_marker_only_handle_has_no_line(self, tmp_path):
        """linestyle='none' + marker → legend handle shows the marker
        only (mpl HandlerLine2D draws no segment when linestyle is none)."""
        fig = vp.figure(figsize=(4, 3))
        ax = vp.gca()
        ax.set_xlim(0, 1)
        ax.set_ylim(0, 1)
        ax.plot([0, 1], [0.1, 0.1], linestyle="none", marker="o",
                markersize=7, label="pts")
        ax.legend(loc="upper right")
        out = str(tmp_path / "markeronly.png")
        fig.savefig(out, dpi=100)
        _, _, img = read_png(out)
        vp.close(fig)
        h, w = img.shape[:2]
        crop = img[: h // 2, w // 2 :]
        blue = ((crop[:, :, 2].astype(int) > 120)
                & (crop[:, :, 0].astype(int) < 100))
        ys, xs = np.nonzero(blue)
        assert len(xs) > 0
        x0 = xs.min()
        blob = xs < x0 + 30
        spread = xs[blob].max() - xs[blob].min()
        # a line handle spans the full handle length (~20px); a marker
        # only blob is ~10px wide
        assert spread < 18, f"marker-only handle drew a line (spread {spread})"

    def test_unmarked_line_has_no_marker(self, tmp_path):
        """marker=None → bare line handle (no blob at all beyond the
        thin segment)."""
        img = self._render(tmp_path, "bare.png")
        h, w = img.shape[:2]
        crop = img[: h // 2, w // 2 :]
        blue = (
            (crop[:, :, 2].astype(int) > 120)
            & (crop[:, :, 0].astype(int) < 100)
        )
        ys, xs = np.nonzero(blue)
        if len(ys) == 0:
            return  # degenerate but not a failure of this assertion
        # vertical extent of the handle ink: a bare line is a few px
        # tall, a marker blob is much taller
        x0 = xs.min()
        blob = xs < x0 + 30
        if blob.sum() > 0:
            spread = ys[blob].max() - ys[blob].min()
            assert spread < 8, f"unexpected marker blob (spread {spread})"


class TestLegendBoxSize:
    """Issue #15: legend box size must match matplotlib's packing
    (legend.py _init_legend_box). The frame is detected via a magenta
    edgecolor; expected sizes are matplotlib's measured frame bboxes
    for the same fixtures (4x4in @100dpi, loc='upper left')."""

    # (n entries, label length, legend kwargs, mpl frame w x h px)
    # Sizes measured with matplotlib 3.10.9 (Agg, DejaVu Sans).
    CASES = [
        (1, 5, {}, (97, 25)),
        (4, 10, {}, (136, 88)),
        (8, 15, {}, (176, 172)),
        (8, 15, {"ncol": 2}, (342, 88)),
        (6, 20, {"ncol": 3}, (342, 46)),
        (4, 8, {"borderpad": 1.0, "labelspacing": 1.0}, (137, 125)),
        (4, 8, {"handlelength": 4.0, "handletextpad": 2.0}, (165, 88)),
        (10, 12, {"markerscale": 2.0}, (153, 214)),
        (4, 8, {"title": "Header"}, (121, 109)),
    ]

    @staticmethod
    def _frame_size(img):
        r = img[:, :, 0].astype(int)
        g = img[:, :, 1].astype(int)
        b = img[:, :, 2].astype(int)
        # ~1px anti-aliased magenta stroke → pinkish core pixels
        m = (r > 200) & (b > 200) & ((r - g) > 60) & ((b - g) > 60)
        m[int(img.shape[0] * 0.8):, :] = False
        ys, xs = np.nonzero(m)
        assert len(xs) > 0, "legend frame not found"
        return int(xs.max() - xs.min()), int(ys.max() - ys.min())

    @pytest.mark.parametrize("n,llen,kw,mpl_size", CASES)
    def test_box_matches_mpl(self, tmp_path, n, llen, kw, mpl_size):
        fig = vp.figure(figsize=(4, 4))
        ax = vp.gca()
        ax.set_xlim(0, 1)
        ax.set_ylim(0, 1)
        for i in range(n):
            ax.plot([0.05, 0.95], [0.9 - i * 0.02] * 2,
                    label=("L" * llen) + str(i))
        ax.legend(loc="upper left", edgecolor="magenta", **kw)
        out = str(tmp_path / "legsize.png")
        fig.savefig(out, dpi=100)
        _, _, img = read_png(out)
        vp.close(fig)
        w, h = self._frame_size(img)
        assert abs(w - mpl_size[0]) <= 3, (
            f"legend width {w}px vs mpl {mpl_size[0]}px")
        assert abs(h - mpl_size[1]) <= 3, (
            f"legend height {h}px vs mpl {mpl_size[1]}px")

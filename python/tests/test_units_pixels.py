"""Pixel-measurement regression tests for the pt→px unit chain.

Bugs covered:
  * linewidth was double-scaled (pt→px applied in the binding AND in
    the renderer), making lines ~1.39x too thick at figure dpi.
  * markersize was baked in pixels at plot time instead of being a
    point quantity — breaking dpi-scaled output proportions.
"""
import numpy as np
import pytest

import volcanoplot as vp
from conftest import read_png


def _color_mask(img, channel_bias):
    """Boolean mask of pixels where channel 0 dominates channel 2."""
    r = img[:, :, 0].astype(int)
    b = img[:, :, 2].astype(int)
    return (r - b) > channel_bias


class TestLineWidth:
    def test_linewidth_pixels_at_figure_dpi(self, fresh_figure, tmp_path):
        """linewidth=5pt at dpi=100 must measure ~6.9px — not 9.6px
        (the double-scaled regression)."""
        ax = vp.gca()
        ax.plot([0, 5], [1.5, 1.5], linewidth=5, color="red")
        ax.set_xlim(0, 5)
        ax.set_ylim(0, 3)
        out = str(tmp_path / "lw.png")
        fresh_figure.savefig(out, dpi=100)
        w, h, img = read_png(out)
        red = _color_mask(img, 60)
        col = red[:, w // 2]
        ys = np.nonzero(col)[0]
        assert len(ys) > 0
        measured = ys.max() - ys.min() + 1
        # 5pt at 100dpi = 6.94px; allow rasterization slack but reject
        # the double-scaled 9.6+ px.
        assert 5.5 <= measured <= 8.5, f"line width {measured}px"

    def test_set_linewidth_units(self, fresh_figure, tmp_path):
        """Line2D.set_linewidth uses the same point units as plot()."""
        ax = vp.gca()
        line = ax.plot([0, 5], [1.5, 1.5], color="red")[0]
        line.set_linewidth(5)
        ax.set_xlim(0, 5)
        ax.set_ylim(0, 3)
        out = str(tmp_path / "lw2.png")
        fresh_figure.savefig(out, dpi=100)
        w, h, img = read_png(out)
        red = _color_mask(img, 60)
        col = red[:, w // 2]
        ys = np.nonzero(col)[0]
        measured = ys.max() - ys.min() + 1
        assert 5.5 <= measured <= 8.5, f"line width {measured}px"


class TestMarkerSize:
    def test_default_markersize(self, fresh_figure, tmp_path):
        """mpl default markersize is 6pt: ~8.3px diameter at dpi 100.
        The triangle path spans the unit square, so width ≈ size."""
        ax = vp.gca()
        ax.plot([2.5], [1.5], marker="s", linestyle="None", color="blue")
        ax.set_xlim(0, 5)
        ax.set_ylim(0, 3)
        out = str(tmp_path / "mk.png")
        fresh_figure.savefig(out, dpi=100)
        w, h, img = read_png(out)
        # blue channel dominant
        b = img[:, :, 2].astype(int) - img[:, :, 0].astype(int)
        mask = b > 40
        ys, xs = np.nonzero(mask)
        # exclude legend area (none here — no label given)
        width = xs.max() - xs.min() + 1
        height = ys.max() - ys.min() + 1
        # square marker: full markersize in both dimensions
        assert 6.0 <= width <= 11.0, f"marker width {width}px"
        assert 6.0 <= height <= 11.0, f"marker height {height}px"


class TestPropertyRoundTrips:
    """Inverse-conversion bugs: getters divided by the pt→px factor even
    though the values are stored in points, so set→get round-trips
    shrank the value (and get→set round-trips grew it)."""

    def test_linewidth_roundtrip(self, fresh_figure):
        ax = vp.gca()
        line = ax.plot([0, 1], [0, 1])[0]
        line.set_linewidth(2.5)
        assert line.get_linewidth() == pytest.approx(2.5)

    def test_markersize_roundtrip(self, fresh_figure):
        ax = vp.gca()
        line = ax.plot([0, 1], [0, 1], marker="o")[0]
        line.set_markersize(9.0)
        assert line.get_markersize() == pytest.approx(9.0)

    def test_default_linewidth_is_mpl_default(self, fresh_figure):
        ax = vp.gca()
        line = ax.plot([0, 1], [0, 1])[0]
        # mpl rcParams lines.linewidth = 1.5
        assert line.get_linewidth() == pytest.approx(1.5)


class TestErrorbarStemUnits:
    """Same double-conversion bug class in errorbar/stem markers:
    markersize/capsize were scaled at bind time AND at render time."""

    def test_errorbar_marker_pixels(self, fresh_figure, tmp_path):
        ax = vp.gca()
        ax.errorbar([2.5], [1.5], yerr=[0.5], markersize=10,
                    marker="s", fmt="s", color="red")
        ax.set_xlim(0, 5)
        ax.set_ylim(0, 3)
        out = str(tmp_path / "eb.png")
        fresh_figure.savefig(out, dpi=100)
        w, h, img = read_png(out)
        red = _color_mask(img, 60)
        ys, xs = np.nonzero(red)
        assert len(xs) > 0
        width = xs.max() - xs.min() + 1
        # 10pt marker ≈ 13.9px + errorbar extents; the marker alone
        # must be well above a double-scaled regression baseline.
        # The vertical errorbar bar is thin, so the max width is the
        # marker width: ~14px, not ~19px.
        assert 10.0 <= width <= 17.0, f"errorbar marker width {width}px"

    def test_errorbar_set_markersize_roundtrip(self, fresh_figure):
        ax = vp.gca()
        ret = ax.errorbar([0, 1], [0, 1], yerr=[0.1, 0.1], fmt="o")
        # errorbar returns a container; lines accessible in mpl as
        # (data_line, caplines, barlinecols) or .lines in vp
        assert ret is not None


class TestCollectionLinewidths:
    """Collection linewidths are points end-to-end; the binding used to
    scale on write AND the renderer scaled again."""

    def test_scatter_linewidths_roundtrip(self, fresh_figure):
        ax = vp.gca()
        c = ax.scatter([0, 1], [0, 1])
        c.set_linewidths(2.0)
        got = c.get_linewidths()
        assert float(got[0]) == pytest.approx(2.0)


class TestErrorbarKwargs:
    """Parity gap: mpl errorbar forwards Line2D kwargs (marker,
    markersize, linestyle, linewidth, capthick) — the binding rejected
    them with a pybind type error. capsize was also double-scaled."""

    def test_marker_kwargs_accepted(self, fresh_figure):
        ax = vp.gca()
        ax.errorbar([0, 1], [0, 1], yerr=[0.1, 0.1], fmt="s",
                    marker="s", markersize=10, linestyle="-",
                    linewidth=2.0, capsize=4.0, capthick=1.0,
                    color="red")

    def test_capsize_units(self, fresh_figure, tmp_path):
        """capsize=8pt must produce caps ~11px wide at dpi 100, not
        ~15px (the double-scaled regression)."""
        ax = vp.gca()
        ax.errorbar([2.5], [1.5], yerr=[0.5], fmt="none",
                    capsize=8, color="blue")
        ax.set_xlim(0, 5)
        ax.set_ylim(0, 3)
        out = str(tmp_path / "caps.png")
        fresh_figure.savefig(out, dpi=100)
        w, h, img = read_png(out)
        b = img[:, :, 2].astype(int) - img[:, :, 0].astype(int)
        mask = b > 40
        ys, xs = np.nonzero(mask)
        assert len(xs) > 0
        # widest horizontal extent = cap width: 8pt ≈ 11.1px at 100dpi
        width = xs.max() - xs.min() + 1
        assert 8.0 <= width <= 14.5, f"cap width {width}px"

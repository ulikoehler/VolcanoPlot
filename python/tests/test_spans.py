"""Regression tests for axhspan/axvspan rendering.

Bug: the spans were emitted as finite data-space quads spanning
±1e4 — with data coordinates beyond that range (datetime ordinals
are ~7.4e5!) the band was entirely off-screen and invisible. mpl
defines axhspan with x in axes fraction, so it must always cover
the full axes width regardless of data magnitude.
"""
import datetime

import numpy as np
import pytest

import volcanoplot as vp
from conftest import read_png


def _red_mask(img):
    r = img[:, :, 0].astype(int)
    g = img[:, :, 1].astype(int)
    b = img[:, :, 2].astype(int)
    return (r - g > 30) & (r - b > 30)


class TestAxhspan:
    def test_span_visible_with_datetime_axis(self, fresh_figure, tmp_path):
        """The original bug: invisible when x data are date ordinals."""
        ax = vp.gca()
        ax.axhspan(0.0, 0.1, color=(1.0, 0.0, 0.0, 0.5))
        dts = [datetime.datetime(2024, 1, 1), datetime.datetime(2024, 6, 1)]
        ax.plot(dts, [0.05, 0.05])
        out = str(tmp_path / "hspan_dt.png")
        fresh_figure.savefig(out, dpi=100)
        w, h, img = read_png(out)
        assert _red_mask(img).sum() > 200, "axhspan band not rendered"

    def test_span_visible_with_large_data_coords(self, fresh_figure,
                                                 tmp_path):
        ax = vp.gca()
        ax.axhspan(0.0, 0.1, color=(1.0, 0.0, 0.0, 0.5))
        ax.plot([1e6, 1.1e6], [0.05, 0.05])
        out = str(tmp_path / "hspan_big.png")
        fresh_figure.savefig(out, dpi=100)
        w, h, img = read_png(out)
        assert _red_mask(img).sum() > 200

    def test_span_covers_full_width(self, fresh_figure, tmp_path):
        """mpl: axhspan spans the axes width even beyond the data
        x-range (x is an axes-fraction quantity)."""
        ax = vp.gca()
        ax.axhspan(0.0, 0.1, color=(1.0, 0.0, 0.0, 0.5))
        # tiny data x-range inside a wide autoscale — margins leave
        # axes-width regions with no data that the band must still cover
        ax.plot([5.0, 5.0], [0.05, 0.06])
        ax.set_xlim(0, 10)
        out = str(tmp_path / "hspan_full.png")
        fresh_figure.savefig(out, dpi=100)
        w, h, img = read_png(out)
        mask = _red_mask(img)
        rows = np.nonzero(mask.any(axis=1))[0]
        assert len(rows) > 0
        mid = rows[len(rows) // 2]
        xs = np.nonzero(mask[mid])[0]
        # the band must span most of the axes width — not just the
        # narrow data neighborhood
        span = xs.max() - xs.min() + 1
        assert span > w * 0.5, f"band width {span}px of {w}px"

    def test_span_alpha_blending(self, fresh_figure, tmp_path):
        """Semi-transparent red over the axes facecolor must blend,
        not overwrite to opaque red or vanish."""
        ax = vp.gca()
        ax.axhspan(0.0, 0.1, color=(1.0, 0.0, 0.0, 0.3))
        ax.plot([0, 1], [0.05, 0.05])
        ax.set_xlim(0, 1)
        ax.set_ylim(0, 0.2)
        out = str(tmp_path / "hspan_alpha.png")
        fresh_figure.savefig(out, dpi=100)
        w, h, img = read_png(out)
        mask = _red_mask(img)
        rows = np.nonzero(mask.any(axis=1))[0]
        assert len(rows) > 0
        y, x = rows[len(rows) // 2], w // 2
        px = img[y, x].astype(int)
        # blended red@0.3 over light grey: not pure red, not pure grey
        assert px[0] < 250 or px[1] > 40, f"unblended pixel {px}"


class TestAxvspan:
    def test_span_visible_with_large_data_coords(self, fresh_figure,
                                                 tmp_path):
        ax = vp.gca()
        ax.axvspan(1e6, 1.05e6, color=(1.0, 0.0, 0.0, 0.5))
        ax.plot([1e6, 1.1e6], [0.0, 0.1])
        out = str(tmp_path / "vspan_big.png")
        fresh_figure.savefig(out, dpi=100)
        w, h, img = read_png(out)
        assert _red_mask(img).sum() > 200

    def test_vspan_datetime_x(self, fresh_figure, tmp_path):
        ax = vp.gca()
        d0 = datetime.datetime(2024, 2, 1)
        d1 = datetime.datetime(2024, 3, 1)
        ax.axvspan(d0, d1, color=(1.0, 0.0, 0.0, 0.5))
        ax.plot([datetime.datetime(2024, 1, 1),
                 datetime.datetime(2024, 4, 1)], [0.0, 0.1])
        out = str(tmp_path / "vspan_dt.png")
        fresh_figure.savefig(out, dpi=100)
        w, h, img = read_png(out)
        assert _red_mask(img).sum() > 200

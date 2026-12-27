"""Regression tests for text alignment kwargs.

Bug: ax.text(..., horizontalalignment='right', verticalalignment='top')
silently dropped the alignment — the long kwargs spellings landed in
**kwargs and were never applied, so text was always left/baseline
aligned and right-anchored annotations overflowed the figure.
"""
import numpy as np
import pytest

import volcanoplot as vp
from conftest import read_png


def _ink_mask(img):
    """Dark-ish pixels (black text on the light default facecolors)."""
    return (img.astype(int).sum(axis=2) < 600)


def _interior_ink(img):
    """Ink mask cropped to the axes interior — excludes spines, tick
    marks and tick labels so only the rendered text contributes."""
    h, w = img.shape[:2]
    x0, x1 = int(w * 0.2), int(w * 0.85)
    y0, y1 = int(h * 0.2), int(h * 0.8)
    return _ink_mask(img[y0:y1, x0:x1])


def _render_text(tmp_path, name, x, y, s, **kwargs):
    kwargs.setdefault("fontsize", 20)
    fig = vp.figure()
    ax = vp.gca()
    ax.set_xlim(0, 1)
    ax.set_ylim(0, 1)
    ax.text(x, y, s, transform=ax.transAxes, **kwargs)
    out = str(tmp_path / name)
    fig.savefig(out, dpi=100)
    _, _, img = read_png(out)
    vp.close(fig)
    return img


class TestAlignmentKwargs:
    def test_right_vs_left_differ(self, tmp_path):
        """Same anchor, left vs right alignment: the ink centroid must
        move — before the fix both rendered identically."""
        ir = _render_text(tmp_path, "tr.png", 0.5, 0.5, "XXXXXX",
                          horizontalalignment="right")
        il = _render_text(tmp_path, "tl.png", 0.5, 0.5, "XXXXXX",
                          horizontalalignment="left")
        cr = np.nonzero(_interior_ink(ir).any(axis=0))[0]
        cl = np.nonzero(_interior_ink(il).any(axis=0))[0]
        assert len(cr) > 0 and len(cl) > 0
        # right-aligned ink sits LEFT of the anchor, left-aligned RIGHT
        assert cr.mean() < cl.mean() - 5, (
            f"alignment has no effect: right mean {cr.mean():.0f}, "
            f"left mean {cl.mean():.0f}")

    def test_ha_short_alias(self, tmp_path):
        ir = _render_text(tmp_path, "tr.png", 0.5, 0.5, "XXXXXX",
                          ha="right")
        il = _render_text(tmp_path, "tl.png", 0.5, 0.5, "XXXXXX",
                          ha="left")
        cr = np.nonzero(_interior_ink(ir).any(axis=0))[0]
        cl = np.nonzero(_interior_ink(il).any(axis=0))[0]
        assert cr.mean() < cl.mean() - 5

    def test_right_aligned_stays_inside(self, tmp_path):
        """The original clipping symptom: a right-aligned annotation at
        0.92 axes-fraction must not overflow the figure's right edge."""
        img = _render_text(tmp_path, "inside.png", 0.92, 0.62,
                           "SZ01/RE01 [MnO2]: 133.90 mV",
                           horizontalalignment="right",
                           verticalalignment="top", fontsize=10)
        w = img.shape[1]
        ink = _ink_mask(img)
        xs = np.nonzero(ink.any(axis=0))[0]
        assert len(xs) > 0
        assert xs.max() < w - 2, f"ink reaches figure edge ({xs.max()}/{w})"

    def test_verticalalignment_top_vs_bottom(self, tmp_path):
        it = _render_text(tmp_path, "vt.png", 0.5, 0.5, "XX",
                          verticalalignment="top")
        ib = _render_text(tmp_path, "vb.png", 0.5, 0.5, "XX",
                          verticalalignment="bottom")
        ct = np.nonzero(_interior_ink(it).any(axis=1))[0]
        cb = np.nonzero(_interior_ink(ib).any(axis=1))[0]
        assert len(ct) > 0 and len(cb) > 0
        # Y-down pixels: top-anchored ink is BELOW the anchor (larger
        # pixel y) than bottom-anchored ink.
        assert ct.mean() > cb.mean() + 3, (
            f"valign has no effect: top mean {ct.mean():.0f}, "
            f"bottom mean {cb.mean():.0f}")

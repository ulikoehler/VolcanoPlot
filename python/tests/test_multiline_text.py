"""Regression tests for multiline text anchoring.

Bug: va='baseline' (the mpl default) anchored the FIRST line's
baseline for multiline text. matplotlib anchors the LAST line's
baseline (text.py _get_layout: offsety = ys[-1]), so multiline
labels rendered several line-heights too low — e.g. the
Schutzdiagramm zone labels overflowed their regions.
"""
import numpy as np
import pytest

import volcanoplot as vp
from conftest import read_png


def _render(tmp_path, name, s, **kwargs):
    fig = vp.figure()
    ax = vp.gca()
    ax.set_xlim(0, 1)
    ax.set_ylim(0, 1)
    ax.text(0.5, 0.5, s, fontsize=20, **kwargs)
    out = str(tmp_path / name)
    fig.savefig(out, dpi=100)
    _, _, img = read_png(out)
    vp.close(fig)
    return img


def _ink_rows(img):
    h, w = img.shape[:2]
    crop = img[int(h * 0.2):int(h * 0.8), int(w * 0.2):int(w * 0.85)]
    mask = crop.astype(int).sum(axis=2) < 600
    return np.nonzero(mask.any(axis=1))[0]


class TestMultilineBaseline:
    def test_multiline_anchors_last_line(self, tmp_path):
        """A 3-line block at y=0.5 with va='baseline': the LAST line's
        baseline sits at the anchor — most of the ink is ABOVE it.
        Compare against single-line text at the same anchor: the
        multiline block must sit higher."""
        single = _render(tmp_path, "single.png", "risiko")
        multi = _render(tmp_path, "multi.png",
                        "Geringes\nKorrosions-\nrisiko")
        rs = _ink_rows(single)
        rm = _ink_rows(multi)
        assert len(rs) > 0 and len(rm) > 0
        # multiline ink centroid is well above the single-line one
        # (crop coords, y-down)
        assert rm.mean() < rs.mean() - 20, (
            f"multiline not anchored at last line: multi {rm.mean():.0f}"
            f" vs single {rs.mean():.0f}")

    def test_single_line_unchanged(self, tmp_path):
        """Single-line va='baseline' anchors the one line's baseline —
        identical before/after (lastBaseline is 0)."""
        img = _render(tmp_path, "sl.png", "hello")
        rows = _ink_rows(img)
        assert len(rows) > 0
        # anchor y=0.5 → pixel center of the crop: the ink should be
        # near it, not shifted by line heights
        h = img.shape[0]
        center = 0.5 * h - 0.2 * h  # crop offset correction
        assert abs(rows.mean() - center) < h * 0.12

    def test_top_alignment_multiline(self, tmp_path):
        """va='top': the block's top edge is at the anchor — ink starts
        at the anchor and extends downward."""
        img = _render(tmp_path, "top.png", "line1\nline2\nline3",
                      verticalalignment="top")
        rows = _ink_rows(img)
        h = img.shape[0]
        center = 0.5 * h - 0.2 * h
        # first ink near the anchor, block extends below
        assert abs(rows.min() - center) < h * 0.08
        assert rows.max() - rows.min() > 30  # spans multiple lines

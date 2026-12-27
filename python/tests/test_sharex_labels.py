"""Regression tests for sharex/sharey redundant-label hiding.

Bug: subplots(sharex=True) shared the axis range but kept drawing x
tick labels on every row. matplotlib turns off redundant interior
tick labels (figure.py: non-bottom rows get labelbottom=False with
sharex, non-left columns labelleft=False with sharey).
"""
import numpy as np

import volcanoplot as vp
from conftest import read_png


def _render(tmp_path, name, **kw):
    out = str(tmp_path / name)
    fig, axs = vp.subplots(2, figsize=(5, 6), **kw)
    for ax in (axs[0], axs[1]):
        ax.plot([0, 1], [0, 1])
    fig.savefig(out, dpi=100)
    _, _, img = read_png(out)
    vp.close(fig)
    return img


def _ink_cols_in_row_band(img, y0, y1):
    """Dark-pixel count in a horizontal band (tick-label zone)."""
    band = img[y0:y1]
    return int((band.astype(int).sum(axis=2) < 500).sum())


class TestSharexLabelHiding:
    def test_top_row_xlabels_hidden(self, tmp_path):
        """With sharex=True the upper subplot must NOT draw x tick
        labels in the gap below its axes — the band between the two
        subplots is empty of text ink there."""
        img = _render(tmp_path, "sx.png", sharex=True)
        h, w = img.shape[:2]
        # upper axes occupies roughly the top half; its tick labels
        # would sit just above mid-height. bottom axes labels sit
        # near the bottom — used as a control that ink detection works.
        # strip between the two axes rows: below the upper axes' bottom
        # spine, above the lower axes — only x tick labels of the upper
        # axes could land here.
        top_band = _ink_cols_in_row_band(img, int(h * 0.485), int(h * 0.53))
        bot_band = _ink_cols_in_row_band(img, int(h * 0.88), int(h * 0.97))
        assert bot_band > 50, "bottom labels missing — fixture broken"
        assert top_band < bot_band * 0.25, (
            f"top-row x tick labels not hidden: {top_band} vs "
            f"{bot_band} ink pixels")

    def test_no_share_keeps_labels(self, tmp_path):
        """Without sharing, both rows label their x axis."""
        img = _render(tmp_path, "ns.png")
        h = img.shape[0]
        top_band = _ink_cols_in_row_band(img, int(h * 0.485), int(h * 0.53))
        assert top_band > 30

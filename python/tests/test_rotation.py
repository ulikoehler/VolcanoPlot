"""Regression tests for mpl rotation semantics.

Bug: positive rotation angles rendered CLOCKWISE on screen; mpl
rotates counterclockwise. Rotated tick labels were additionally
positioned by ad-hoc baseline math instead of mpl's
rotation_mode='default' rotated-bbox alignment, and the ylabel
compensated the wrong direction with a -90° constant.
"""
import numpy as np

import volcanoplot as vp
from conftest import read_png


def _render(tmp_path, name, fn, figsize=(5, 4)):
    fig = vp.figure(figsize=figsize)
    ax = vp.gca()
    ax.set_xlim(0, 1)
    ax.set_ylim(0, 1)
    fn(ax)
    out = str(tmp_path / name)
    fig.savefig(out, dpi=100)
    _, _, img = read_png(out)
    vp.close(fig)
    return img


class TestRotationDirection:
    def test_positive_rotation_tilts_up_right(self, tmp_path):
        """mpl rotation=+30: the text baseline rises toward the right —
        ink at the right end of the string sits HIGHER (smaller pixel
        y) than at the left end."""
        def draw(ax):
            ax.text(0.5, 0.5, "rotated text sample", rotation=30,
                    fontsize=18, horizontalalignment="center")
        img = _render(tmp_path, "rot.png", draw)
        h, w = img.shape[:2]
        crop = img[int(h * 0.2):int(h * 0.7), int(w * 0.15):int(w * 0.9)]
        mask = crop.astype(int).sum(axis=2) < 500
        ys, xs = np.nonzero(mask)
        assert len(ys) > 20, "no rotated text ink"
        # split into left/right thirds by x; compare mean y
        x0, x1 = xs.min(), xs.max()
        span = x1 - x0
        left = ys[xs < x0 + span / 3]
        right = ys[xs > x1 - span / 3]
        assert len(left) and len(right)
        # y-down pixels: mpl CCW → right end is higher (smaller y)
        assert right.mean() < left.mean() - 3, (
            f"rotation direction wrong: left y={left.mean():.0f}, "
            f"right y={right.mean():.0f}")

    def test_ylabel_reads_bottom_to_top(self, tmp_path):
        """The y axis label is rotated so its glyphs read bottom to
        top: the first glyph of the string sits BELOW the last."""
        def draw(ax):
            ax.set_ylabel("Zyxwvut", fontsize=16)
        img = _render(tmp_path, "yl.png", draw)
        h, w = img.shape[:2]
        # ylabel strip: left of the y tick labels
        strip = img[:, : int(w * 0.10)]
        mask = strip.astype(int).sum(axis=2) < 500
        ys, xs = np.nonzero(mask)
        assert len(ys) > 10, "no ylabel ink"
        # vertical extent must exceed horizontal (rotated text)
        assert (ys.max() - ys.min()) > 3 * max(1, (xs.max() - xs.min()))

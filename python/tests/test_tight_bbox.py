"""Regression tests for bbox_inches='tight' raster expansion.

Bug: vp's tight bbox only CROPPED the canvas to content. matplotlib
also EXPANDS the canvas when artists overflow it — wide titles, deep
rotated tick labels, and axis labels must survive in the output
instead of being clipped away at the framebuffer edge.
"""
import numpy as np

import volcanoplot as vp
from conftest import read_png


class TestTightExpansion:
    def test_deep_xlabel_survives(self, tmp_path):
        """Rotated xticklabels + xlabel push content below the canvas
        bottom; tight bbox must expand so the xlabel ink is present."""
        fig = vp.figure(figsize=(6, 4))
        ax = vp.gca()
        ax.plot([0, 1], [0, 1])
        ax.set_xlabel("xlbl", fontsize=14)
        ax.tick_params(axis="x", rotation=60)
        out = str(tmp_path / "t.png")
        fig.savefig(out, dpi=100, bbox_inches="tight")
        w, h, img = read_png(out)
        vp.close(fig)
        # the xlabel is dark text near the horizontal center, below
        # the tick labels — scan the bottom fifth of the output
        band = img[int(h * 0.8):, int(w * 0.3):int(w * 0.7)]
        dark = (band.astype(int).sum(axis=2) < 400).sum()
        assert dark > 10, "xlabel missing — tight bbox did not expand"

    def test_wide_title_not_clipped(self, tmp_path):
        """A title wider than the canvas must appear in full."""
        fig = vp.figure(figsize=(4, 3))
        ax = vp.gca()
        ax.plot([0, 1], [0, 1])
        ax.set_title("A very long title that overflows the canvas width",
                     fontsize=14)
        out = str(tmp_path / "w.png")
        fig.savefig(out, dpi=100, bbox_inches="tight")
        w, h, img = read_png(out)
        vp.close(fig)
        # the expanded canvas is WIDER than figsize×dpi (400) once the
        # title overflow is included
        assert w > 400, f"canvas not expanded for wide title (w={w})"

    def test_no_overflow_stays_compact(self, tmp_path):
        """Content inside the canvas: tight bbox shrinks to content +
        pad but never grows beyond need."""
        fig = vp.figure(figsize=(4, 3))
        ax = vp.gca()
        ax.plot([0, 1], [0, 1])
        out = str(tmp_path / "c.png")
        fig.savefig(out, dpi=100, bbox_inches="tight")
        w, h, img = read_png(out)
        vp.close(fig)
        assert w <= 400 + 30  # pad only — no expansion

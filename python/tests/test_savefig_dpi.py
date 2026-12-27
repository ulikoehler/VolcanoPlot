"""Regression tests for savefig(dpi=N) native-resolution rendering.

mpl savefig(dpi=N) re-renders the figure at N dpi — fonts, ticks and
markers are re-derived from points — it does not bilinearly upscale the
canvas-dpi frame. A hard filled edge (axhspan boundary) exposes the
difference: native rendering keeps a ~1-2 px transition, the upscale
path smears it over ~scale-factor rows.
"""
import os

import pytest

vp = pytest.importorskip("volcanoplot")


def _edge_transition_rows(path):
    """Rows whose mean redness is strictly between the span red and the
    background — i.e. anti-aliased/blended edge rows. A hard native edge
    produces ~0; a bilinear upscale smears it over ~scale rows."""
    import numpy as np
    from PIL import Image
    img = np.asarray(Image.open(path).convert("RGB"), dtype=np.float32)
    # redness: pure red -> 255, white -> 0. Restrict to the central
    # columns — guaranteed inside the axes regardless of figure margins.
    w = img.shape[1]
    red = img[:, :, 0] - 0.5 * (img[:, :, 1] + img[:, :, 2])
    mean = red[:, w // 4: 3 * w // 4].mean(axis=1)
    return int(((mean > 20) & (mean < 235)).sum())


def test_savefig_dpi_output_size(tmp_path):
    fig = vp.figure(figsize=(4, 3), dpi=100)
    ax = fig.add_subplot()
    ax.set_xlim(0, 1)
    ax.set_ylim(0, 1)
    out = str(tmp_path / "dpi200.png")
    fig.savefig(out, dpi=200, format="png")
    from PIL import Image
    w, h = Image.open(out).size
    assert (w, h) == (800, 600)


def test_savefig_dpi_restores_figure_dpi(tmp_path):
    fig = vp.figure(figsize=(2, 2), dpi=100)
    ax = fig.add_subplot()
    ax.plot([0, 1], [0, 1])
    fig.savefig(str(tmp_path / "a.png"), dpi=300, format="png")
    assert fig.dpi == pytest.approx(100.0)
    out = str(tmp_path / "b.png")
    fig.savefig(out, format="png")
    from PIL import Image
    w, h = Image.open(out).size
    assert (w, h) == (200, 200)


def test_savefig_dpi_native_edge_not_upscaled(tmp_path):
    """A hard span edge rendered natively at dpi=400 stays sharp; the
    old path bilinearly upscaled the dpi=100 frame (~4x smear)."""
    fig = vp.figure(figsize=(2, 1.5), dpi=100)
    ax = fig.add_subplot()
    ax.set_xlim(0, 1)
    ax.set_ylim(0, 1)
    ax.grid(False)
    ax.axhspan(0.0, 0.5, color=(1, 0, 0), alpha=1.0)
    ax.set_xticks([])
    ax.set_yticks([])
    out = str(tmp_path / "edge.png")
    fig.savefig(out, dpi=400, format="png")
    rows = _edge_transition_rows(out)
    # Native 400dpi: a razor edge (~0 blend rows; MSAA may add 1-2).
    # Bilinear 4x upscale of the 100dpi frame smeared over ~8 rows.
    assert rows <= 2, f"edge smeared over {rows} rows — looks upscaled"

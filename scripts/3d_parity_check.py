#!/usr/bin/env python3
"""Issue #16 repro: measurable 3D divergences vs mpl_toolkits.mplot3d.

Part 1 — projection parity: scatter 8 markers at the data-box corners,
locate each marker's centroid in both renders, compare display coords.

Part 2 — pane/box geometry: pixel-diff a wireframe-only render (no
data) to isolate the axes box furniture.
"""
import io
import sys

import numpy as np
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d import Axes3D  # noqa: F401
from PIL import Image

try:
    import volcanoplot as vp
except ImportError:
    sys.exit("volcanoplot not found — set PYTHONPATH=build/python")

CORNERS = np.array([[x, y, z] for x in (0, 1) for y in (0, 1)
                    for z in (0, 1)], dtype=float)
# distinct saturated colors, one per corner
COLORS = ["#ff0000", "#00ff00", "#0000ff", "#ffff00",
          "#ff00ff", "#00ffff", "#ff8000", "#8000ff"]


def mpl_corners():
    fig = plt.figure(figsize=(5, 5), dpi=100)
    ax = fig.add_subplot(111, projection="3d")
    ax.scatter(CORNERS[:, 0], CORNERS[:, 1], CORNERS[:, 2],
               c=COLORS, s=300, depthshade=False)
    # autoscale like VP's scatter3d (no explicit lims → mpl margins)
    fig.subplots_adjust(left=0, right=1, bottom=0, top=1)
    fig.canvas.draw()
    buf = np.asarray(fig.canvas.buffer_rgba())[:, :, :3].copy()
    plt.close(fig)
    return buf


def vp_corners():
    fig = vp.figure(figsize=(5, 5))
    # match mpl's subplots_adjust(0,0,1,1): axes fills the figure
    sp = fig.subplotpars
    sp.left, sp.right, sp.bottom, sp.top = 0.0, 1.0, 0.0, 1.0
    ax = vp.gca()
    for i in range(8):
        ax.scatter3d([CORNERS[i, 0]], [CORNERS[i, 1]], [CORNERS[i, 2]],
                     color=COLORS[i], s=200, depthshade=False)
    bio = io.BytesIO()
    fig.savefig(bio, dpi=100, format="png")
    img = np.asarray(Image.open(bio).convert("RGB"))
    vp.close(fig)
    return img


def mpl_furniture():
    """Box furniture only: invisible markers (s=0), autoscale."""
    fig = plt.figure(figsize=(5, 5), dpi=100)
    ax = fig.add_subplot(111, projection="3d")
    ax.scatter(CORNERS[:, 0], CORNERS[:, 1], CORNERS[:, 2], s=0)
    fig.subplots_adjust(left=0, right=1, bottom=0, top=1)
    fig.canvas.draw()
    buf = np.asarray(fig.canvas.buffer_rgba())[:, :, :3].copy()
    plt.close(fig)
    return buf


def vp_furniture():
    fig = vp.figure(figsize=(5, 5))
    sp = fig.subplotpars
    sp.left, sp.right, sp.bottom, sp.top = 0.0, 1.0, 0.0, 1.0
    ax = vp.gca()
    for i in range(8):
        ax.scatter3d([CORNERS[i, 0]], [CORNERS[i, 1]], [CORNERS[i, 2]], s=0)
    bio = io.BytesIO()
    fig.savefig(bio, dpi=100, format="png")
    img = np.asarray(Image.open(bio).convert("RGB"))
    vp.close(fig)
    return img


def centroids(img):
    """Centroid of each distinct marker color."""
    out = []
    h, w = img.shape[:2]
    for hexcol in COLORS:
        c = np.array([int(hexcol[i:i + 2], 16) for i in (1, 3, 5)])
        d = np.abs(img.astype(int) - c).sum(axis=2)
        m = d < 120
        # ignore pixels in the outer 8% border (pane edges may share hue)
        m[: int(h * 0.02), :] = m[int(h * 0.98):, :] = False
        m[:, : int(w * 0.02)] = m[:, int(w * 0.98):] = False
        ys, xs = np.nonzero(m)
        if len(xs) == 0:
            out.append(None)
        else:
            out.append((float(xs.mean()), float(ys.mean()), len(xs)))
    return out


def main():
    mpl_img = mpl_corners()
    vp_img = vp_corners()
    mc, vc = centroids(mpl_img), centroids(vp_img)
    print("corner  mpl (x,y)      vp (x,y)        dx     dy")
    worst = 0.0
    for i, (m, v) in enumerate(zip(mc, vc)):
        if m is None or v is None:
            print(f"{i}: miss mpl={m} vp={v}")
            continue
        dx, dy = v[0] - m[0], v[1] - m[1]
        worst = max(worst, abs(dx), abs(dy))
        print(f"{i}: ({m[0]:6.1f},{m[1]:6.1f})  ({v[0]:6.1f},{v[1]:6.1f})"
              f"  {dx:+6.1f} {dy:+6.1f}")
    print(f"\nworst projection delta = {worst:.1f}px")

    # Part 2 — furniture pixel diff (panes, gridlines, ticks, labels).
    mf, vf = mpl_furniture(), vp_furniture()
    fdiff = np.abs(mf.astype(int) - vf.astype(int)).sum(axis=2)
    n = int((fdiff > 30).sum())
    print(f"\nfurniture pixel diff (>30): {n} / {fdiff.size} "
          f"({100 * n / fdiff.size:.1f}%)")
    return 0


if __name__ == "__main__":
    sys.exit(main())

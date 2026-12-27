#!/usr/bin/env python3
"""Legend box size/position parity check: matplotlib vs VolcanoPlot.

Issue #15 repro/verification. Both renderers get ``edgecolor="magenta"``
so the legend frame is trivially detectable in the output; we bbox the
magenta-ish pixels on both sides (same measurement on both — no reliance
on mpl's reported extent, which includes sub-pixel stroke differences).

Requires: matplotlib, numpy, Pillow, and the built ``volcanoplot``
extension (PYTHONPATH=build/python or an installed wheel).

Usage:
    PYTHONPATH=build/python python3 scripts/legend_box_parity.py
"""
import io
import sys

import numpy as np
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from PIL import Image

try:
    import volcanoplot as vp
except ImportError:
    sys.exit("volcanoplot module not found — build first or set PYTHONPATH")


def frame_bbox(img):
    """bbox of magenta-ish frame pixels -> (w, h, dx-free) or None.

    The frame stroke is ~1px and anti-aliased, so the core pixels are
    (255, ~128, 255)-ish — match on 'pink' rather than pure magenta.
    Restricted to the upper area: the legend is upper-left and stray
    magenta-ish pixels can appear near the figure edge.
    """
    r = img[:, :, 0].astype(int)
    g = img[:, :, 1].astype(int)
    b = img[:, :, 2].astype(int)
    m = (r > 200) & (b > 200) & ((r - g) > 60) & ((b - g) > 60)
    h = img.shape[0]
    m[int(h * 0.8):, :] = False
    ys, xs = np.nonzero(m)
    if len(xs) == 0:
        return None
    return (int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max()))


def mpl_render(n, llen, **kw):
    fig = plt.figure(figsize=(4, 4), dpi=100)
    ax = fig.add_axes([0.125, 0.11, 0.775, 0.77])
    for i in range(n):
        ax.plot([0.05, 0.95], [0.9 - i * 0.02] * 2,
                label=("L" * llen) + str(i))
    ax.legend(loc="upper left", edgecolor="magenta", **kw)
    fig.canvas.draw()
    buf = np.asarray(fig.canvas.buffer_rgba())[:, :, :3].copy()
    plt.close(fig)
    return buf


def vp_render(n, llen, **kw):
    fig = vp.figure(figsize=(4, 4))
    ax = vp.gca()
    ax.set_xlim(0, 1)
    ax.set_ylim(0, 1)
    for i in range(n):
        ax.plot([0.05, 0.95], [0.9 - i * 0.02] * 2,
                label=("L" * llen) + str(i))
    ax.legend(loc="upper left", edgecolor="magenta", **kw)
    bio = io.BytesIO()
    fig.savefig(bio, dpi=100, format="png")
    img = np.asarray(Image.open(bio).convert("RGB"))
    vp.close(fig)
    return img


CASES = [
    ("n1",        dict(n=1,  llen=5)),
    ("n4",        dict(n=4,  llen=10)),
    ("n8",        dict(n=8,  llen=15)),
    ("n8_ncol2",  dict(n=8,  llen=15, ncol=2)),
    ("n6_ncol3",  dict(n=6,  llen=20, ncol=3)),
    ("n4_pad",    dict(n=4,  llen=8, borderpad=1.0, labelspacing=1.0)),
    ("n4_handle", dict(n=4,  llen=8, handlelength=4.0, handletextpad=2.0)),
    ("n10_scale", dict(n=10, llen=12, markerscale=2.0)),
    ("n4_title",  dict(n=4,  llen=8, title="Header")),
]


def main():
    print(f"{'case':<11}{'mpl':>14}{'vp':>14}{'dW':>5}{'dH':>5}{'dx':>5}{'dy':>5}")
    worst = 0
    for name, p in CASES:
        kw = {k: v for k, v in p.items() if k not in ("n", "llen")}
        mb = frame_bbox(mpl_render(p["n"], p["llen"], **kw))
        vb = frame_bbox(vp_render(p["n"], p["llen"], **kw))
        if mb is None or vb is None:
            print(f"{name:<11} MISS mpl={mb} vp={vb}")
            worst = 999
            continue
        mw, mh = mb[2] - mb[0], mb[3] - mb[1]
        vw, vh = vb[2] - vb[0], vb[3] - vb[1]
        dw, dh = vw - mw, vh - mh
        dx, dy = vb[0] - mb[0], vb[1] - mb[1]
        worst = max(worst, abs(dw), abs(dh))
        print(f"{name:<11}{mw:>5}x{mh:<5}{vw:>5}x{vh:<5}"
              f"{dw:>+5}{dh:>+5}{dx:>+5}{dy:>+5}")
    print(f"\nworst |delta| = {worst}px "
          f"({'OK' if worst <= 3 else 'DIVERGED'})")
    return 0 if worst <= 3 else 1


if __name__ == "__main__":
    sys.exit(main())

"""Pytest harness for the volcanoplot native Python bindings.

The tests exercise the built extension module — run after
`cmake --build build` with:

    python3 -m pytest python/tests/

Pixel-level tests decode the saved PNGs with Pillow and assert on
measured geometry (line widths, marker sizes) — the same properties
matplotlib defines in points, so regressions in the pt→px conversion
chain are caught exactly where they bit before.
"""
import os
import sys

import pytest

# Locate the built extension: ../../build/python relative to this file,
# overridable for custom build trees.
_HERE = os.path.dirname(os.path.abspath(__file__))
_BUILD = os.environ.get(
    "VOLCANOPLOT_BUILD",
    os.path.join(_HERE, "..", "..", "build", "python"))
if os.path.isdir(_BUILD) and _BUILD not in sys.path:
    sys.path.insert(0, _BUILD)

vp = pytest.importorskip("volcanoplot")


@pytest.fixture()
def fresh_figure():
    """A fresh figure that is closed after the test."""
    import volcanoplot as vp
    fig = vp.figure()
    yield fig
    try:
        vp.close(fig)
    except Exception:
        pass


def read_png(path):
    """PNG file -> (width, height, HxWx3 uint8 array)."""
    import numpy as np
    from PIL import Image
    img = Image.open(path).convert("RGB")
    return img.width, img.height, np.array(img)


def measure_width(mask_row):
    """Width in px of the True-run in a boolean row (single component)."""
    idx = [i for i, v in enumerate(mask_row) if v]
    if not idx:
        return 0
    return max(idx) - min(idx) + 1

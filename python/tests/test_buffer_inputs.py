"""Buffer-protocol ingestion: array.array, memoryview, int64 epochs,
and Arrow-style .buffers() objects must reach the plot pipeline
without per-element Python iteration (or failing outright).
"""
import array

import numpy as np
import pytest

import volcanoplot as vp


class _FakeArrow:
    """Minimal stand-in for a pyarrow primitive array: numeric .type
    plus .buffers() -> [validity, values]."""

    def __init__(self, values, type_name="int64"):
        self._values = values
        self._type = type_name

    @property
    def type(self):
        return self._type

    def buffers(self):
        return [None, memoryview(self._values)]


class TestBufferInputs:
    def test_array_array_double(self, fresh_figure, tmp_path):
        ax = vp.gca()
        x = array.array("d", [0.0, 1.0, 2.0, 3.0, 4.0])
        y = array.array("d", [0.0, 1.0, 0.5, 1.5, 0.25])
        (line,) = ax.plot(x, y)
        out = tmp_path / "aa.png"
        fresh_figure.savefig(str(out))
        assert out.stat().st_size > 1000
        assert line is not None

    def test_array_array_int(self, fresh_figure):
        ax = vp.gca()
        ax.plot(array.array("q", [0, 1, 2, 3]),
                array.array("i", [4, 3, 2, 1]))

    def test_memoryview_float32(self, fresh_figure):
        ax = vp.gca()
        x = memoryview(np.linspace(0, 4, 32, dtype=np.float32))
        y = memoryview(np.sin(np.linspace(0, 4, 32)).astype(np.float32))
        ax.plot(x, y)

    def test_int64_epoch_values(self, fresh_figure):
        """Epoch-int64 timestamps plot without datetime objects."""
        ax = vp.gca()
        x = array.array(
            "q", [1_700_000_000_000_000_000 + i * 10**15
                 for i in range(8)])
        y = array.array("d", [float(i * i) for i in range(8)])
        ax.plot(x, y)

    def test_arrow_style_buffers(self, fresh_figure):
        """Objects with .buffers()/.type (pyarrow Array protocol)
        are read through their values buffer."""
        ax = vp.gca()
        x = _FakeArrow(array.array("q", [0, 1, 2, 3, 4]))
        y = _FakeArrow(array.array("d", [0.0, 1.0, 0.0, 1.0, 0.0]),
                       type_name="double")
        ax.plot(x, y)

    def test_arrow_non_numeric_rejected(self, fresh_figure):
        """A string-typed .buffers() object must not be misread as its
        validity bitmap — it falls through to the sequence cast and
        fails like any non-numeric input."""
        ax = vp.gca()
        bad = _FakeArrow(array.array("B", [104, 105]),
                         type_name="string")
        with pytest.raises(Exception):
            ax.plot(bad, [1.0, 2.0])

    def test_nan_gap_renders(self, fresh_figure, tmp_path):
        """NaN y-values split the line natively (no caller-side
        break_holes needed) — verify a real gap in the rendered pixels,
        not just that savefig doesn't crash."""
        import numpy as np
        from PIL import Image

        ax = vp.gca()
        x = np.linspace(0, 10, 200)
        y = np.sin(x)
        y[80:120] = np.nan  # data x in [4, 6] — middle fifth of the axis
        ax.plot(x, y)
        out = tmp_path / "nan.png"
        fresh_figure.savefig(str(out))

        img = np.array(Image.open(out).convert("RGB")).astype(int)
        # The line is a saturated colour; axes spines/ticks/text are
        # grey or black — select pixels with a strong channel spread.
        spread = img.max(axis=2) - img.min(axis=2)
        cols = np.where((spread > 40).any(axis=0))[0]
        assert cols.size > 50, "no coloured line pixels found"
        x0, x1 = cols.min(), cols.max()
        # Columns inside the NaN band (middle ~20% of the data range)
        # must be empty of line pixels.
        band = (x0 + 0.42 * (x1 - x0), x0 + 0.58 * (x1 - x0))
        band_cols = np.where((spread > 40).any(axis=0))[0]
        band_cols = band_cols[(band_cols >= band[0]) & (band_cols <= band[1])]
        assert band_cols.size == 0, (
            f"line drawn across NaN gap: {band_cols.size} px in band")

"""Regression tests for Python-binding API robustness bugs.

Each test names the bug it covers — see the git history for the fix.
"""
import datetime
import io

import numpy as np
import pytest

import volcanoplot as vp
from conftest import read_png


class TestSetLim:
    """Bug: set_xlim/set_ylim accepted only two plain floats — the mpl
    forms ((lo, hi)) pair, None sides and keyword arguments crashed with
    a pybind type error, and None sides froze the (0, 1) default instead
    of the autoscaled limit."""

    def test_pair_form(self, fresh_figure):
        ax = vp.gca()
        ax.plot([0, 1], [0, 1])
        ax.set_xlim([0.2, 0.8])
        lo, hi = ax.get_xlim()
        assert (lo, hi) == pytest.approx((0.2, 0.8))

    def test_scalar_form(self, fresh_figure):
        ax = vp.gca()
        ax.plot([0, 1], [0, 1])
        ax.set_ylim(-1.0, 2.0)
        lo, hi = ax.get_ylim()
        assert (lo, hi) == pytest.approx((-1.0, 2.0))

    def test_kwargs_form(self, fresh_figure):
        ax = vp.gca()
        ax.plot([0, 1], [0, 1])
        ax.set_ylim(bottom=-1.0, top=2.0)
        lo, hi = ax.get_ylim()
        assert (lo, hi) == pytest.approx((-1.0, 2.0))

    def test_none_side_keeps_autoscaled_limit(self, fresh_figure):
        """set_ylim(0, None): bottom pinned, top = data max + margin —
        NOT the (0, 1) default viewport."""
        ax = vp.gca()
        ax.plot([0, 1], [0, 10.0])
        ax.set_ylim(0, None)
        lo, hi = ax.get_ylim()
        assert lo == pytest.approx(0.0)
        # mpl autoscale margin is 5%: 10 * 1.05
        assert hi == pytest.approx(10.5, rel=0.01)

    def test_inverted_axis(self, fresh_figure):
        ax = vp.gca()
        ax.plot([0, 1], [0, 1])
        ax.set_xlim(1.0, -1.0)
        lo, hi = ax.get_xlim()
        assert (lo, hi) == pytest.approx((1.0, -1.0))


class TestPlotKwargs:
    """Bug: plot() rejected clip_on (an mpl Line2D property) with a
    pybind type error."""

    def test_clip_on_accepted(self, fresh_figure):
        ax = vp.gca()
        lines = ax.plot([0, 1], [0, 1], clip_on=False)
        assert len(lines) == 1

    def test_marker_and_label(self, fresh_figure):
        ax = vp.gca()
        lines = ax.plot([0, 1], [0, 1], marker="^", label="x",
                        clip_on=False)
        assert len(lines) == 1


class TestSavefigTargets:
    """Bug: savefig accepted only str paths — file-like objects
    (BytesIO) and os.PathLike raised a pybind type error, breaking the
    very common mpl pattern fig.savefig(io.BytesIO())."""

    def test_bytesio(self, fresh_figure, tmp_path):
        ax = vp.gca()
        ax.plot([0, 1], [0, 1])
        bio = io.BytesIO()
        fresh_figure.savefig(bio, format="png", dpi=50)
        data = bio.getvalue()
        assert len(data) > 100
        assert data[:8] == b"\x89PNG\r\n\x1a\n"

    def test_pathlike(self, fresh_figure, tmp_path):
        ax = vp.gca()
        ax.plot([0, 1], [0, 1])
        out = tmp_path / "out.png"
        fresh_figure.savefig(out, dpi=50)
        assert out.stat().st_size > 100

    def test_str_still_works(self, fresh_figure, tmp_path):
        ax = vp.gca()
        ax.plot([0, 1], [0, 1])
        out = str(tmp_path / "out2.png")
        fresh_figure.savefig(out, dpi=50)
        with open(out, "rb") as f:
            assert f.read(8) == b"\x89PNG\r\n\x1a\n"


class TestEmptyData:
    """Bug: a scatter with zero points crashed the render with
    'vmaCreateBuffer failed' — Vulkan forbids zero-size buffer
    creation, and empty datasets are legitimate."""

    def test_empty_scatter_renders(self, fresh_figure, tmp_path):
        ax = vp.gca()
        ax.scatter([], [], label="empty")
        ax.legend()
        out = str(tmp_path / "empty.png")
        fresh_figure.savefig(out, dpi=50)
        w, h, img = read_png(out)
        assert w > 0 and h > 0

    def test_empty_plot_renders(self, fresh_figure, tmp_path):
        ax = vp.gca()
        ax.plot([], [])
        out = str(tmp_path / "emptyline.png")
        fresh_figure.savefig(out, dpi=50)
        w, h, img = read_png(out)
        assert w > 0


class TestDatetimeUnits:
    """Bug: python datetime objects were not registered in the units
    registry — plotting a list of datetimes crashed in the fallback
    float cast, and even numpy datetime64 input never installed the
    date locator/formatter (so ticks were raw ordinals)."""

    def test_datetime_list_plot(self, fresh_figure):
        ax = vp.gca()
        dts = [datetime.datetime(2023, 8, 8),
               datetime.datetime(2024, 1, 1),
               datetime.datetime(2024, 8, 1)]
        ax.plot(dts, [1.0, 2.0, 1.5])  # must not raise

    def test_datetime64_array_plot(self, fresh_figure):
        ax = vp.gca()
        x = np.array(["2023-08-08", "2024-01-01"],
                     dtype="datetime64[ns]")
        ax.plot(x, [1.0, 2.0])

    def test_date_converter_registered(self):
        assert vp.units.registry.get(datetime.datetime) is not None
        assert vp.units.registry.get(datetime.date) is not None

    def test_date2num_matches_mpl_epoch(self):
        # 1970-01-01 must be day 0, 1970-01-02 day 1.
        assert vp.dates.date2num(datetime.datetime(1970, 1, 1)) == 0.0
        assert vp.dates.date2num(datetime.datetime(1970, 1, 2)) == 1.0

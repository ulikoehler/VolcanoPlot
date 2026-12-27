"""Regression tests for datetime unit conversion in scalar APIs.

mpl converts units on scalar bounds — set_xlim/axvspan/axhspan accept
datetime objects directly via the registered DateConverter. vp
previously required pre-converted ordinal floats.
"""
import datetime

import pytest

import volcanoplot as vp


def _fig_with_dates():
    fig = vp.figure()
    ax = vp.gca()
    x = [datetime.datetime(2024, 1, 1) + datetime.timedelta(days=30 * i)
         for i in range(6)]
    ax.plot(x, [1, 3, 2, 5, 4, 6])
    return fig, ax


class TestDatetimeScalars:
    def test_set_xlim_accepts_datetimes(self):
        fig, ax = _fig_with_dates()
        ax.set_xlim(datetime.datetime(2024, 2, 1),
                    datetime.datetime(2024, 5, 1))
        lo, hi = ax.get_xlim()
        vp.close(fig)
        # mpl epoch-based ordinals: 2024-02-01 ≈ 739151
        assert 739000 < lo < 739200
        assert hi > lo + 50  # ~90 days apart

    def test_set_xlim_tuple_form(self):
        fig, ax = _fig_with_dates()
        ax.set_xlim((datetime.date(2024, 2, 1), datetime.date(2024, 4, 1)))
        lo, hi = ax.get_xlim()
        vp.close(fig)
        assert lo < hi

    def test_axvspan_accepts_datetimes(self, tmp_path):
        fig, ax = _fig_with_dates()
        ax.axvspan(datetime.datetime(2024, 2, 15),
                   datetime.datetime(2024, 4, 15), color="red", alpha=0.2)
        out = str(tmp_path / "s.png")
        fig.savefig(out, dpi=80)
        vp.close(fig)
        import conftest
        w, h, img = conftest.read_png(out)
        # the span must actually paint red ink inside the axes
        red = ((img[:, :, 0].astype(int) > 150)
               & (img[:, :, 1].astype(int) < 140)).sum()
        assert red > 500

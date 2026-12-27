"""Regression tests for Figure.autofmt_xdate (matplotlib parity).

Bug: vp rotated x tick labels on every axes, never hid the labels of
non-bottom-row subplots, cleared no xlabels, and did not accept the
`bottom` argument. matplotlib's Figure.autofmt_xdate:
  - single axes: rotate + align all x tick labels;
  - subplot grid: rotate last-row axes only; hide the x tick labels and
    clear the xlabel on every other row; subplots_adjust(bottom=bottom).
"""
import volcanoplot as vp


class TestAutofmtXdate:
    def test_subplot_grid_rotates_only_last_row(self):
        fig, axs = vp.subplots(2, 1)
        for ax in axs:
            ax.plot([0, 1], [0, 1])
            ax.set_xlabel("time")
        fig.autofmt_xdate(rotation=30, ha="right")
        top, bottom = axs[0], axs[1]
        # non-bottom row: tick labels hidden, xlabel cleared
        assert top.get_xlabel() == ""
        assert all(not t.get_visible() for t in top.get_xticklabels())
        # last row: labels visible and rotated
        labels = bottom.get_xticklabels()
        assert labels
        assert all(t.get_visible() for t in labels)
        assert all(abs(t.get_rotation() - 30.0) < 1e-3 for t in labels)
        assert bottom.get_xlabel() == "time"
        vp.close(fig)

    def test_bottom_margin_applied(self):
        fig, axs = vp.subplots(2, 1)
        for ax in axs:
            ax.plot([0, 1], [0, 1])
        before = axs[1].get_position().y0
        fig.autofmt_xdate(bottom=0.3)
        after = axs[1].get_position().y0
        assert after > before + 0.1, (
            f"bottom margin not applied: y0 {before} -> {after}")
        vp.close(fig)

    def test_single_axes_rotates_and_keeps_visible(self):
        fig = vp.figure()
        ax = fig.add_subplot(111)
        ax.plot([0, 1], [0, 1])
        ax.set_xlabel("time")
        fig.autofmt_xdate(rotation=45)
        labels = ax.get_xticklabels()
        assert labels
        assert all(t.get_visible() for t in labels)
        assert all(abs(t.get_rotation() - 45.0) < 1e-3 for t in labels)
        assert ax.get_xlabel() == "time"
        vp.close(fig)

    def test_add_axes_skips_bottom_adjust(self):
        """mpl only calls subplots_adjust when every axes has a
        SubplotSpec (adjust_compatible layout engine)."""
        fig = vp.figure()
        ax = fig.add_axes([0.1, 0.1, 0.8, 0.8])
        ax.plot([0, 1], [0, 1])
        before = ax.get_position().y0
        fig.autofmt_xdate(bottom=0.3)
        after = ax.get_position().y0
        assert abs(after - before) < 1e-3, (
            f"add_axes figure was subplots_adjust'ed: {before} -> {after}")
        vp.close(fig)

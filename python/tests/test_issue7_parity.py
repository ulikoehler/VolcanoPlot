"""Issue #7 parity: arbitrary legend handler_map + Axes3D residual API.

handler_map values may be arbitrary callables / HandlerBase subclasses
that return LegendHandle spec dicts (mpl handler protocol), and the
Axes3D surface gained set/get_zlim{,3d}, zmargin, zticks,
auto_scale_xyz, get_w_lims and mouse-rotation toggles.
"""
import numpy as np
import pytest

import volcanoplot as vp
from conftest import read_png


def _save(fig, tmp_path, name="out.png"):
    out = str(tmp_path / name)
    fig.savefig(out, dpi=100)
    _, _, img = read_png(out)
    return img


def _count_color_near(img, rgb, tol=60):
    """Count pixels within `tol` of `rgb` ( mpl-agnostic smoke check)."""
    a = np.asarray(img).astype(int)
    d = np.abs(a[..., :3] - np.array(rgb)).max(axis=-1)
    return int((d <= tol).sum())


def _legend_region(img):
    """Upper-right quadrant-ish region where loc='upper right' lands."""
    h, w = img.shape[:2]
    return img[int(h * 0.05):int(h * 0.5), int(w * 0.55):int(w * 0.98)]


def test_handler_map_callable_dict_spec(tmp_path):
    """A plain callable returning a spec dict overrides the handle."""
    fig = vp.figure()
    ax = vp.gca()
    ax.set_xlim(0, 1)
    ax.set_ylim(0, 1)
    ax.plot([0, 1], [0, 1], color="green", label="data")

    def handler(orig):
        return {"color": "red", "marker": "square", "label": "custom"}

    ax.legend(loc="upper right",
              handler_map={vp.Line2D: handler})
    img = _save(fig, tmp_path)
    region = _legend_region(img)
    # the custom handle must paint red inside the legend area
    assert _count_color_near(region, (255, 0, 0)) > 20
    # and the data green line itself is far outside the legend corner
    assert _count_color_near(img, (0, 128, 0)) > 20


def test_handler_map_list_of_dicts(tmp_path):
    """One callable may emit several handles for a single artist."""
    fig = vp.figure()
    ax = vp.gca()
    ax.set_xlim(0, 1)
    ax.set_ylim(0, 1)
    ax.plot([0, 1], [0, 1], color="green", label="data")

    def handler(orig):
        return [
            {"color": "red", "label": "one"},
            {"color": "blue", "label": "two"},
        ]

    ax.legend(loc="upper right",
              handler_map={vp.Line2D: handler})
    img = _save(fig, tmp_path)
    region = _legend_region(img)
    assert _count_color_near(region, (255, 0, 0)) > 10
    assert _count_color_near(region, (0, 0, 255)) > 10


def test_handler_map_none_falls_back(tmp_path):
    """handler returning None keeps the plot's own entries."""
    fig = vp.figure()
    ax = vp.gca()
    ax.set_xlim(0, 1)
    ax.set_ylim(0, 1)
    ax.plot([0, 1], [0, 1], color="green", label="data")
    ax.legend(loc="upper right",
              handler_map={vp.Line2D: lambda orig: None})
    img = _save(fig, tmp_path)
    region = _legend_region(img)
    assert _count_color_near(region, (0, 128, 0)) > 10


def test_handles_dict_spec(tmp_path):
    """handles= accepts plain spec dicts (custom handle factory)."""
    fig = vp.figure()
    ax = vp.gca()
    ax.set_xlim(0, 1)
    ax.set_ylim(0, 1)
    ax.plot([0, 1], [0, 1], color="green", label="ignored")
    ax.legend(handles=[{"color": "magenta", "label": "spec"}],
              loc="upper right")
    img = _save(fig, tmp_path)
    region = _legend_region(img)
    assert _count_color_near(region, (255, 0, 255)) > 10


def test_axes3d_lims_and_ticks():
    fig = vp.figure()
    ax = vp.gca()
    ax.plot3d([0, 1, 2], [0, 1, 2], [0, 1, 0.5])
    ax.set_zlim(0, 2)
    lo, hi = ax.get_zlim()
    assert (lo, hi) == pytest.approx((0.0, 2.0))
    x0, x1, y0, y1, z0, z1 = ax.get_w_lims()
    assert (z0, z1) == pytest.approx((0.0, 2.0))
    ax.set_zticks([0.0, 1.0, 2.0], labels=["a", "b", "c"])
    assert list(ax.get_zticks()) == pytest.approx([0.0, 1.0, 2.0])
    ax.set_zmargin(0.1)
    assert ax.get_zmargin() == pytest.approx(0.1)
    ax.disable_mouse_rotation()
    ax.enable_mouse_rotation()


def test_axes3d_lim3d_aliases():
    fig = vp.figure()
    ax = vp.gca()
    ax.plot3d([0, 1], [0, 1], [0, 1])
    ax.set_xlim3d(-1, 3)
    ax.set_ylim3d(10, 20)
    ax.set_zlim3d(5, 6)
    assert ax.get_xlim3d() == pytest.approx((-1.0, 3.0))
    assert ax.get_ylim3d() == pytest.approx((10.0, 20.0))
    assert ax.get_zlim3d() == pytest.approx((5.0, 6.0))
    # autoscale rebuilds the box from the data again
    ax.auto_scale_xyz()
    assert ax.get_xlim3d()[0] < 0.0  # margin below data min 0
    assert ax.get_xlim3d()[1] > 1.0


def test_axes3d_manual_lim_survives_new_data(tmp_path):
    """A manual zlim keeps later 3D plots from expanding the box;
    auto_scale_xyz re-enables autoscaling on all axes (mpl)."""
    fig = vp.figure()
    ax = vp.gca()
    ax.plot3d([0, 1], [0, 1], [0, 1])
    ax.set_zlim(0, 2)
    # a second plot with z data outside the manual lim must not grow it
    ax.plot3d([0, 1], [0, 1], [5, 6])
    assert ax.get_zlim() == pytest.approx((0.0, 2.0))
    # mpl auto_scale_xyz turns autoscale back on → box covers all data
    ax.auto_scale_xyz()
    assert ax.get_zlim()[1] > 6.0
    out = str(tmp_path / "axes3d.png")
    fig.savefig(out)

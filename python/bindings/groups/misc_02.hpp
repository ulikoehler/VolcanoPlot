// misc bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void misc_008(py::module_& m) {
    // ── mpl backend_bases canvas aliases + helpers ──────────────
    {
        // mpl canvas aliases — FigureCanvasBase is our Canvas class.
        m.attr("backend_bases").attr("FigureCanvasBase") = m.attr("Canvas");
        m.attr("backend_bases").attr("key_press_handler") =
            py::cpp_function(
                [](const py::object&, const py::object&,
                   const py::object&) { return -1; },
                py::arg("key"), py::arg("canvas") = py::none(),
                py::arg("toolbar") = py::none());
        m.attr("backend_bases").attr("button_press_handler") = m.attr("backend_bases").attr("key_press_handler");
        m.attr("backend_bases").attr("non_gui_exception") =
            py::module_::import("builtins").attr("Exception");
        // mpl MouseButton is an IntEnum — LEFT/MIDDLE/RIGHT aliases.
        m.attr("backend_bases").attr("MouseButtonType") = m.attr("backend_bases").attr("MouseButton");
        // mpl uses these event name constants in callbacks.
        for (const char* n :
             {"button_press_event", "button_release_event",
              "draw_event", "key_press_event", "key_release_event",
              "motion_notify_event", "pick_event", "resize_event",
              "scroll_event", "figure_enter_event",
              "figure_leave_event", "axes_enter_event",
              "axes_leave_event", "close_event"})
            m.attr("backend_bases").attr(n) = py::str(n);
    }
}

inline void misc_009(py::module_& m) {
    auto bz = m.def_submodule("bezier");
    bz.attr("Path") = m.attr("Path");
    py::exec(R"PY(
import math as _math
import warnings as _warnings
import numpy as _np

from functools import lru_cache as _lru_cache

class NonIntersectingPathException(ValueError):
    pass


@_np.vectorize
@_lru_cache(maxsize=128)
def _comb(n, k):
    if k > n:
        return 0
    k = min(k, n - k)
    i = _np.arange(1, k + 1)
    return _np.prod((n + 1 - i)/i).astype(int)


def get_intersection(cx1, cy1, cos_t1, sin_t1,
                     cx2, cy2, cos_t2, sin_t2):
    line1_rhs = sin_t1 * cx1 - cos_t1 * cy1
    line2_rhs = sin_t2 * cx2 - cos_t2 * cy2
    a, b = sin_t1, -cos_t1
    c, d = sin_t2, -cos_t2
    ad_bc = a * d - b * c
    if abs(ad_bc) < 1e-12:
        raise ValueError("Given lines do not intersect. Please verify that "
                         "the angles are not equal or differ by 180 degrees.")
    a_, b_ = d, -b
    c_, d_ = -c, a
    a_, b_, c_, d_ = (k / ad_bc for k in [a_, b_, c_, d_])
    x = a_ * line1_rhs + b_ * line2_rhs
    y = c_ * line1_rhs + d_ * line2_rhs
    return x, y


def get_normal_points(cx, cy, cos_t, sin_t, length):
    if length == 0.:
        return cx, cy, cx, cy
    cos_t1, sin_t1 = sin_t, -cos_t
    cos_t2, sin_t2 = -sin_t, cos_t
    x1, y1 = length * cos_t1 + cx, length * sin_t1 + cy
    x2, y2 = length * cos_t2 + cx, length * sin_t2 + cy
    return x1, y1, x2, y2


def _de_casteljau1(beta, t):
    next_beta = beta[:-1] * (1 - t) + beta[1:] * t
    return next_beta


def split_de_casteljau(beta, t):
    beta = _np.asarray(beta)
    beta_list = [beta]
    while True:
        beta = _de_casteljau1(beta, t)
        beta_list.append(beta)
        if len(beta) == 1:
            break
    left_beta = [beta[0] for beta in beta_list]
    right_beta = [beta[-1] for beta in reversed(beta_list)]
    return left_beta, right_beta


def find_bezier_t_intersecting_with_closedpath(
        bezier_point_at_t, inside_closedpath, t0=0., t1=1.,
        tolerance=0.01):
    start = bezier_point_at_t(t0)
    end = bezier_point_at_t(t1)
    start_inside = inside_closedpath(start)
    end_inside = inside_closedpath(end)
    if start_inside == end_inside and start != end:
        raise NonIntersectingPathException(
            "Both points are on the same side of the closed path")
    while True:
        if _np.hypot(start[0] - end[0], start[1] - end[1]) < tolerance:
            return t0, t1
        middle_t = 0.5 * (t0 + t1)
        middle = bezier_point_at_t(middle_t)
        middle_inside = inside_closedpath(middle)
        if start_inside ^ middle_inside:
            t1 = middle_t
            if end == middle:
                return t0, t1
            end = middle
        else:
            t0 = middle_t
            if start == middle:
                return t0, t1
            start = middle
            start_inside = middle_inside


class BezierSegment:
    """A d-dimensional Bézier segment."""

    def __init__(self, control_points):
        self._cpoints = _np.asarray(control_points)
        self._N, self._d = self._cpoints.shape
        self._orders = _np.arange(self._N)
        coeff = [_math.factorial(self._N - 1)
                 // (_math.factorial(i) * _math.factorial(self._N - 1 - i))
                 for i in range(self._N)]
        self._px = (self._cpoints.T * coeff).T

    def __call__(self, t):
        t = _np.asarray(t)
        return (_np.power.outer(1 - t, self._orders[::-1])
                * _np.power.outer(t, self._orders)) @ self._px

    def point_at_t(self, t):
        return tuple(self(t))

    @property
    def control_points(self):
        return self._cpoints

    @property
    def dimension(self):
        return self._d

    @property
    def degree(self):
        return self._N - 1

    @property
    def polynomial_coefficients(self):
        n = self.degree
        if n > 10:
            _warnings.warn("Polynomial coefficients formula unstable for "
                           "high order Bezier curves!", RuntimeWarning)
        P = self.control_points
        j = _np.arange(n+1)[:, None]
        i = _np.arange(n+1)[None, :]
        prefactor = (-1)**(i + j) * _comb(j, i)
        return _comb(n, j) * prefactor @ P

    def axis_aligned_extrema(self):
        n = self.degree
        if n <= 1:
            return _np.array([]), _np.array([])
        Cj = self.polynomial_coefficients
        dCj = _np.arange(1, n+1)[:, None] * Cj[1:]
        dims = []
        roots = []
        for i, pi in enumerate(dCj.T):
            r = _np.roots(pi[::-1])
            roots.append(r)
            dims.append(_np.full_like(r, i))
        roots = _np.concatenate(roots)
        dims = _np.concatenate(dims)
        in_range = _np.isreal(roots) & (roots >= 0) & (roots <= 1)
        return dims[in_range], _np.real(roots)[in_range]


def split_bezier_intersecting_with_closedpath(
        bezier, inside_closedpath, tolerance=0.01):
    bz = BezierSegment(bezier)
    bezier_point_at_t = bz.point_at_t
    t0, t1 = find_bezier_t_intersecting_with_closedpath(
        bezier_point_at_t, inside_closedpath, tolerance=tolerance)
    _left, _right = split_de_casteljau(bezier, (t0 + t1) / 2.)
    return _left, _right


def split_path_inout(path, inside, tolerance=0.01, reorder_inout=False):
    path_iter = path.iter_segments()
    ctl_points, command = next(path_iter)
    begin_inside = inside(ctl_points[-2:])
    ctl_points_old = ctl_points
    iold = 0
    i = 1
    for ctl_points, command in path_iter:
        iold = i
        i += len(ctl_points) // 2
        if inside(ctl_points[-2:]) != begin_inside:
            bezier_path = _np.concatenate([ctl_points_old[-2:], ctl_points])
            break
        ctl_points_old = ctl_points
    else:
        raise ValueError("The path does not intersect with the patch")
    bp = bezier_path.reshape((-1, 2))
    left, right = split_bezier_intersecting_with_closedpath(
        bp, inside, tolerance)
    if len(left) == 2:
        codes_left = [Path.LINETO]
        codes_right = [Path.MOVETO, Path.LINETO]
    elif len(left) == 3:
        codes_left = [Path.CURVE3, Path.CURVE3]
        codes_right = [Path.MOVETO, Path.CURVE3, Path.CURVE3]
    elif len(left) == 4:
        codes_left = [Path.CURVE4, Path.CURVE4, Path.CURVE4]
        codes_right = [Path.MOVETO, Path.CURVE4, Path.CURVE4, Path.CURVE4]
    else:
        raise AssertionError("This should never be reached")
    verts_left = left[1:]
    verts_right = right[:]
    if path.codes is None:
        path_in = Path(_np.concatenate([path.vertices[:i], verts_left]))
        path_out = Path(_np.concatenate([verts_right, path.vertices[i:]]))
    else:
        path_in = Path(_np.concatenate([path.vertices[:iold], verts_left]),
                       _np.concatenate([path.codes[:iold], codes_left]))
        path_out = Path(_np.concatenate([verts_right, path.vertices[i:]]),
                        _np.concatenate([codes_right, path.codes[i:]]))
    if reorder_inout and not begin_inside:
        path_in, path_out = path_out, path_in
    return path_in, path_out


def inside_circle(cx, cy, r):
    r2 = r ** 2
    def _f(xy):
        x, y = xy
        return (x - cx) ** 2 + (y - cy) ** 2 < r2
    return _f


def get_cos_sin(x0, y0, x1, y1):
    dx, dy = x1 - x0, y1 - y0
    d = (dx * dx + dy * dy) ** .5
    if d == 0:
        return 0.0, 0.0
    return dx / d, dy / d


def check_if_parallel(dx1, dy1, dx2, dy2, tolerance=1.e-5):
    theta1 = _np.arctan2(dx1, dy1)
    theta2 = _np.arctan2(dx2, dy2)
    dtheta = abs(theta1 - theta2)
    if dtheta < tolerance:
        return 1
    elif abs(dtheta - _np.pi) < tolerance:
        return -1
    else:
        return False


def get_parallels(bezier2, width):
    c1x, c1y = bezier2[0]
    cmx, cmy = bezier2[1]
    c2x, c2y = bezier2[2]
    parallel_test = check_if_parallel(c1x - cmx, c1y - cmy,
                                      cmx - c2x, cmy - c2y)
    if parallel_test == -1:
        _warnings.warn(
            "Lines do not intersect. A straight line is used instead.")
        cos_t1, sin_t1 = get_cos_sin(c1x, c1y, c2x, c2y)
        cos_t2, sin_t2 = cos_t1, sin_t1
    else:
        cos_t1, sin_t1 = get_cos_sin(c1x, c1y, cmx, cmy)
        cos_t2, sin_t2 = get_cos_sin(cmx, cmy, c2x, c2y)
    c1x_left, c1y_left, c1x_right, c1y_right = (
        get_normal_points(c1x, c1y, cos_t1, sin_t1, width))
    c2x_left, c2y_left, c2x_right, c2y_right = (
        get_normal_points(c2x, c2y, cos_t2, sin_t2, width))
    try:
        cmx_left, cmy_left = get_intersection(
            c1x_left, c1y_left, cos_t1, sin_t1,
            c2x_left, c2y_left, cos_t2, sin_t2)
        cmx_right, cmy_right = get_intersection(
            c1x_right, c1y_right, cos_t1, sin_t1,
            c2x_right, c2y_right, cos_t2, sin_t2)
    except ValueError:
        cmx_left, cmy_left = (
            0.5 * (c1x_left + c2x_left), 0.5 * (c1y_left + c2y_left))
        cmx_right, cmy_right = (
            0.5 * (c1x_right + c2x_right), 0.5 * (c1y_right + c2y_right))
    path_left = [(c1x_left, c1y_left),
                 (cmx_left, cmy_left),
                 (c2x_left, c2y_left)]
    path_right = [(c1x_right, c1y_right),
                  (cmx_right, cmy_right),
                  (c2x_right, c2y_right)]
    return path_left, path_right


def find_control_points(c1x, c1y, mmx, mmy, c2x, c2y):
    cmx = .5 * (4 * mmx - (c1x + c2x))
    cmy = .5 * (4 * mmy - (c1y + c2y))
    return [(c1x, c1y), (cmx, cmy), (c2x, c2y)]


def make_wedged_bezier2(bezier2, width, w1=1., wm=0.5, w2=0.):
    c1x, c1y = bezier2[0]
    cmx, cmy = bezier2[1]
    c3x, c3y = bezier2[2]
    cos_t1, sin_t1 = get_cos_sin(c1x, c1y, cmx, cmy)
    cos_t2, sin_t2 = get_cos_sin(cmx, cmy, c3x, c3y)
    c1x_left, c1y_left, c1x_right, c1y_right = (
        get_normal_points(c1x, c1y, cos_t1, sin_t1, width * w1))
    c3x_left, c3y_left, c3x_right, c3y_right = (
        get_normal_points(c3x, c3y, cos_t2, sin_t2, width * w2))
    c12x, c12y = (c1x + cmx) * .5, (c1y + cmy) * .5
    c23x, c23y = (cmx + c3x) * .5, (cmy + c3y) * .5
    c123x, c123y = (c12x + c23x) * .5, (c12y + c23y) * .5
    cos_t123, sin_t123 = get_cos_sin(c12x, c12y, c23x, c23y)
    c123x_left, c123y_left, c123x_right, c123y_right = (
        get_normal_points(c123x, c123y, cos_t123, sin_t123, width * wm))
    path_left = find_control_points(c1x_left, c1y_left,
                                    c123x_left, c123y_left,
                                    c3x_left, c3y_left)
    path_right = find_control_points(c1x_right, c1y_right,
                                     c123x_right, c123y_right,
                                     c3x_right, c3y_right)
    return path_left, path_right
)PY", bz.attr("__dict__"));
}

} // namespace vpbind

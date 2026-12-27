// Helper module: 13_offsetbox_tri_markers
#pragma once
#include "12_types_animation.hpp"
namespace vpbind {
/// Barycentric interpolation engine shared by Linear/CubicTriInterpolator.
/// CubicTriInterpolator approximates mpl's Clough-Tocher with linear
/// barycentric interpolation (same API surface).
struct PyLinearTriInterpolator {
    std::shared_ptr<PyTriangulation> tri;
    std::vector<float> z;

    /// Per-triangle plane coefficients (a*x + b*y + c).
    [[nodiscard]] std::tuple<float, float, float> plane(size_t i) const {
        auto ts = tri->maskedTris();
        auto& t = ts[i];
        float x1 = tri->x[t.a], y1 = tri->y[t.a], z1 = z[t.a];
        float x2 = tri->x[t.b], y2 = tri->y[t.b], z2 = z[t.b];
        float x3 = tri->x[t.c], y3 = tri->y[t.c], z3 = z[t.c];
        float det = (y2 - y3) * (x1 - x3) + (x3 - x2) * (y1 - y3);
        if (det == 0) return {0, 0, z1};
        float a = ((y2 - y3) * (z1 - z3) + (z3 - z2) * (y1 - y3)) / det;
        float b = ((x3 - x2) * (z1 - z3) + (z3 - z2) * (x1 - x3)) / det;
        return {a, b, z3 - a * x3 - b * y3};
    }
};
/// mpl TriRefiner/UniformTriRefiner.
struct PyUniformTriRefiner {
    std::shared_ptr<PyTriangulation> tri;
};
/// mpl TriAnalyzer — mesh-quality helpers.
struct PyTriAnalyzer {
    std::shared_ptr<PyTriangulation> tri;

    /// mpl scale_factors — rescale used points into a unit square.
    [[nodiscard]] std::pair<float, float> scaleFactors() const {
        auto ts = tri->maskedTris();
        std::vector<char> used(tri->x.size(), 0);
        for (auto& t : ts) used[t.a] = used[t.b] = used[t.c] = 1;
        float x0 = FLT_MAX, x1 = -FLT_MAX, y0 = FLT_MAX, y1 = -FLT_MAX;
        for (size_t i = 0; i < tri->x.size(); ++i)
            if (used[i]) {
                x0 = std::min(x0, tri->x[i]);
                x1 = std::max(x1, tri->x[i]);
                y0 = std::min(y0, tri->y[i]);
                y1 = std::max(y1, tri->y[i]);
            }
        return {1.0f / (x1 - x0), 1.0f / (y1 - y0)};
    }

    /// mpl circle_ratios — incircle/circumcircle radius ratio per
    /// triangle (masked entries reported as NaN; mpl returns a masked
    /// array).
    [[nodiscard]] std::vector<float> circleRatios(bool rescale) const {
        float kx = 1, ky = 1;
        if (rescale) std::tie(kx, ky) = scaleFactors();
        std::vector<float> out(tri->tris.size());
        for (size_t i = 0; i < tri->tris.size(); ++i) {
            if (!tri->mask.empty() && tri->mask[i]) {
                out[i] = std::numeric_limits<float>::quiet_NaN();
                continue;
            }
            auto& t = tri->tris[i];
            float ax = tri->x[t.a] * kx, ay = tri->y[t.a] * ky;
            float bx = tri->x[t.b] * kx, by = tri->y[t.b] * ky;
            float cx = tri->x[t.c] * kx, cy = tri->y[t.c] * ky;
            float A = std::hypot(bx - ax, by - ay);
            float B = std::hypot(cx - bx, cy - by);
            float C = std::hypot(ax - cx, ay - cy);
            float s = (A + B + C) * 0.5f;
            float prod = s * (A + B - s) * (A + C - s) * (B + C - s);
            if (prod <= 0) {
                out[i] = 0;
                continue;
            }
            float R = A * B * C / (4.0f * std::sqrt(prod));
            float r = A * B * C / (4.0f * R * s);
            out[i] = r / R;
        }
        return out;
    }
};
/// mpl markers.MarkerStyle — parse/inspect/transform marker specs.
struct PyMarkerStyle {
    py::object spec;   ///< original marker argument (get_marker)
    plot::MarkerStyle style = plot::MarkerStyle::None;
    int numsides = 5;
    float angle = 0.0f;
    plot::MarkerFill fill = plot::MarkerFill::Full;
    std::optional<plot::Path> customPath;  ///< marker=Path/verts
    std::string capstyle = "butt";
    std::string joinstyle = "round";
    double snap = std::numeric_limits<double>::quiet_NaN();  // NaN → None
    std::shared_ptr<plot::Affine2D> transform =
        std::make_shared<plot::Affine2D>();
};
/// mpl Path.unit_circle / unit_circle_righthalf — the exact cubic
/// approximation matplotlib uses for the 'o' marker.
inline plot::Path mplCirclePath(bool righthalf) {
    constexpr float MAGIC = 0.2652031f;
    constexpr float SQH = 0.7071067811865476f;
    constexpr float M45 = SQH * MAGIC;
    plot::Path p;
    p.moveTo({0.0f, -1.0f});
    auto c4 = [&](float x1, float y1, float x2, float y2,
                  float x3, float y3) {
        p.curve4({x1, y1}, {x2, y2}, {x3, y3});
    };
    c4(MAGIC, -1.0f, SQH - M45, -SQH - M45, SQH, -SQH);
    c4(SQH + M45, -SQH + M45, 1.0f, -MAGIC, 1.0f, 0.0f);
    c4(1.0f, MAGIC, SQH + M45, SQH - M45, SQH, SQH);
    c4(SQH - M45, SQH + M45, MAGIC, 1.0f, 0.0f, 1.0f);
    if (!righthalf) {
        c4(-MAGIC, 1.0f, -SQH + M45, SQH + M45, -SQH, SQH);
        c4(-SQH - M45, SQH - M45, -1.0f, MAGIC, -1.0f, 0.0f);
        c4(-1.0f, -MAGIC, -SQH - M45, -SQH + M45, -SQH, -SQH);
        c4(-SQH + M45, -SQH - M45, -MAGIC, -1.0f, 0.0f, -1.0f);
    }
    // mpl CLOSEPOLY vertex repeats the subpath start.
    p.vertices.push_back(p.vertices.front());
    p.codes.push_back(plot::Path::ClosePoly);
    return p;
}
/// mpl closed path: MOVETO + LINETO* + CLOSEPOLY (close vertex
/// repeats the first vertex, matching mpl _create_closed).
inline plot::Path mplClosed(std::vector<plot::Point2D> v) {
    plot::Path p;
    if (v.empty()) return p;
    p.moveTo(v[0]);
    for (size_t i = 1; i < v.size(); ++i) p.lineTo(v[i]);
    p.vertices.push_back(v[0]);
    p.codes.push_back(plot::Path::ClosePoly);
    return p;
}
/// mpl open path with explicit codes (empty → default LINETO codes).
inline plot::Path mplPath(std::vector<plot::Point2D> v,
                          std::vector<plot::Path::Code> c) {
    if (c.empty()) return plot::Path(std::move(v));
    return plot::Path(std::move(v), std::move(c));
}
/// mpl Path.vertices → (N, 2) float array.
inline py::array_t<float> pathVertsArray(const plot::Path& p) {
    py::array_t<float> a({p.vertices.size(), size_t(2)});
    auto r = a.mutable_unchecked<2>();
    for (size_t i = 0; i < p.vertices.size(); ++i) {
        r(i, 0) = p.vertices[i].x;
        r(i, 1) = p.vertices[i].y;
    }
    return a;
}
/// mpl Path.codes → uint8 array.
inline py::array_t<uint8_t> pathCodesArray(const plot::Path& p) {
    py::array_t<uint8_t> a(p.codes.size());
    auto r = a.mutable_unchecked<1>();
    for (size_t i = 0; i < p.codes.size(); ++i)
        r(i) = static_cast<uint8_t>(p.codes[i]);
    return a;
}
/// mpl Path.arc — cubic approximation of a unit-circle arc between
/// two angles (degrees), per mpl's Masionobe reference formula.
inline plot::Path mplArcPath(double theta1, double theta2, int n,
                             bool isWedge) {
    constexpr double kPi = 3.14159265358979323846;
    double eta2 = theta2 - 360.0 * std::floor((theta2 - theta1) / 360.0);
    double eta1 = theta1;
    if (theta2 != theta1 && eta2 <= eta1) eta2 += 360.0;
    eta1 *= kPi / 180.0; eta2 *= kPi / 180.0;
    if (n <= 0)
        n = int(std::pow(2.0, std::ceil((eta2 - eta1) / (kPi * 0.5))));
    if (n < 1) throw py::value_error("n must be >= 1 or None");
    double deta = (eta2 - eta1) / n;
    double t = std::tan(0.5 * deta);
    double alpha = std::sin(deta) * (std::sqrt(4.0 + 3.0 * t * t) - 1) / 3.0;
    std::vector<plot::Point2D> v;
    std::vector<plot::Path::Code> c;
    auto push = [&](double x, double y, plot::Path::Code code) {
        v.push_back({float(x), float(y)});
        c.push_back(code);
    };
    double e0 = eta1;
    if (isWedge) {
        push(0, 0, plot::Path::MoveTo);
        push(std::cos(e0), std::sin(e0), plot::Path::LineTo);
    } else {
        push(std::cos(e0), std::sin(e0), plot::Path::MoveTo);
    }
    for (int i = 0; i < n; ++i) {
        double a = eta1 + deta * i, b = a + deta;
        double xa = std::cos(a), ya = std::sin(a);
        double xb = std::cos(b), yb = std::sin(b);
        push(xa - alpha * ya, ya + alpha * xa, plot::Path::Curve4);
        push(xb + alpha * yb, yb - alpha * xb, plot::Path::Curve4);
        push(xb, yb, plot::Path::Curve4);
    }
    if (isWedge) {
        push(0, 0, plot::Path::LineTo);
        push(0, 0, plot::Path::ClosePoly);
    }
    return plot::Path(std::move(v), std::move(c));
}
/// mpl Path.unit_regular_asterisk — degenerate closed polygon passing
/// through the center between spokes (first spoke up).
inline plot::Path mplAsteriskPath(int n) {
    constexpr double kPi = 3.14159265358979323846;
    plot::Path p;
    for (int i = 0; i < n; ++i) {
        double a = kPi * 0.5 + 2.0 * kPi * double(i) / double(n);
        plot::Point2D v{float(std::cos(a)), float(std::sin(a))};
        if (i == 0) { p.moveTo(v); continue; }
        p.lineTo({0, 0});
        p.lineTo(v);
    }
    p.lineTo({0, 0});
    p.vertices.push_back(p.vertices.front());
    p.codes.push_back(plot::Path::ClosePoly);
    return p;
}
/// Segment–segment intersection test (inclusive).
inline bool segsCross(plot::Point2D a, plot::Point2D b,
                      plot::Point2D c, plot::Point2D d) {
    auto orient = [](plot::Point2D p, plot::Point2D q, plot::Point2D r) {
        return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x);
    };
    float o1 = orient(a, b, c), o2 = orient(a, b, d);
    float o3 = orient(c, d, a), o4 = orient(c, d, b);
    if (((o1 > 0) != (o2 > 0)) && ((o3 > 0) != (o4 > 0))) return true;
    auto onSeg = [](plot::Point2D p, plot::Point2D q, plot::Point2D r) {
        return q.x <= std::max(p.x, r.x) && q.x >= std::min(p.x, r.x) &&
               q.y <= std::max(p.y, r.y) && q.y >= std::min(p.y, r.y);
    };
    if (o1 == 0 && onSeg(a, c, b)) return true;
    if (o2 == 0 && onSeg(a, d, b)) return true;
    if (o3 == 0 && onSeg(c, a, d)) return true;
    if (o4 == 0 && onSeg(c, b, d)) return true;
    return false;
}
/// Contiguous line segments of a path (flattened).
inline std::vector<std::pair<plot::Point2D, plot::Point2D>>
pathSegs(const plot::Path& p) {
    std::vector<std::pair<plot::Point2D, plot::Point2D>> out;
    for (auto& sub : p.toPolylines()) {
        for (size_t i = 1; i < sub.points.size(); ++i)
            out.emplace_back(sub.points[i - 1], sub.points[i]);
        if (sub.closed && sub.points.size() > 1)
            out.emplace_back(sub.points.back(), sub.points.front());
    }
    return out;
}
/// mpl _path.path_intersects_path approximation on flattened paths:
/// any crossing segment pair, or (filled) either path enclosed.
inline bool pathIntersects(const plot::Path& a, const plot::Path& b,
                           bool filled) {
    auto sa = pathSegs(a), sb = pathSegs(b);
    for (auto& [a1, a2] : sa)
        for (auto& [b1, b2] : sb)
            if (segsCross(a1, a2, b1, b2)) return true;
    if (filled && !b.vertices.empty() &&
        a.containsPoint(b.vertices.front())) return true;
    if (filled && !a.vertices.empty() &&
        b.containsPoint(a.vertices.front())) return true;
    return false;
}
/// mpl Path.unit_regular_polygon — n verts starting at 90°.
inline plot::Path mplPoly(int n) {
    std::vector<plot::Point2D> v;
    v.reserve(n);
    for (int i = 0; i < n; ++i) {
        float t = 6.2831853071795865f * i / n + 1.5707963267948966f;
        v.push_back({std::cos(t), std::sin(t)});
    }
    return mplClosed(std::move(v));
}
/// mpl Path.unit_regular_star / unit_regular_asterisk (inner=0).
inline plot::Path mplStar(int n, float inner) {
    std::vector<plot::Point2D> v;
    v.reserve(2 * n);
    for (int i = 0; i < 2 * n; ++i) {
        float t = 3.141592653589793f * i / n + 1.5707963267948966f;
        float r = (i % 2) ? inner : 1.0f;
        v.push_back({r * std::cos(t), r * std::sin(t)});
    }
    return mplClosed(std::move(v));
}
// ── mpl matplotlib.hatch pattern engine ──────────────────────────
/// Pattern kinds, in mpl `_hatch_types` order.
enum class HatchKind {
    Horizontal, Vertical, NorthEast, SouthEast,
    SmallCircles, LargeCircles, SmallFilledCircles, Stars,
    Circles, Shapes, Base
};
struct HatchSpec {
    HatchKind kind = HatchKind::Base;
    int numLines = 0;               // line patterns
    int numRows = 0;                // Shapes-derived patterns
    int numShapes = 0;
    int numVertices = 0;
    float size = 0.0f;              // Shapes.size
    bool filled = false;            // Shapes.filled
    plot::Path shape;               // unit shape (Shapes-derived)
};
inline HatchSpec hatchSpecFor(HatchKind kind, const std::string& hatch,
                              int density) {
    HatchSpec s; s.kind = kind;
    auto count = [&](char c) {
        return int(std::ranges::count(hatch, c));
    };
    switch (kind) {
    case HatchKind::Horizontal:
        s.numLines = (count('-') + count('+')) * density;
        s.numVertices = s.numLines * 2;
        break;
    case HatchKind::Vertical:
        s.numLines = (count('|') + count('+')) * density;
        s.numVertices = s.numLines * 2;
        break;
    case HatchKind::NorthEast:
        s.numLines = (count('/') + count('x') + count('X')) * density;
        s.numVertices = s.numLines ? (s.numLines + 1) * 2 : 0;
        break;
    case HatchKind::SouthEast:
        s.numLines = (count('\\') + count('x') + count('X')) * density;
        s.numVertices = s.numLines ? (s.numLines + 1) * 2 : 0;
        break;
    case HatchKind::SmallCircles:
        s.numRows = count('o') * density; s.size = 0.2f;
        s.shape = mplCirclePath(false); break;
    case HatchKind::LargeCircles:
        s.numRows = count('O') * density; s.size = 0.35f;
        s.shape = mplCirclePath(false); break;
    case HatchKind::SmallFilledCircles:
        s.numRows = count('.') * density; s.size = 0.1f;
        s.filled = true; s.shape = mplCirclePath(false); break;
    case HatchKind::Stars: {
        s.numRows = count('*') * density;
        s.size = 1.0f / 3.0f; s.filled = true;
        s.shape = mplStar(5, 0.381966f);
        // mpl overrides star codes: all LINETO except first MOVETO.
        std::ranges::fill(s.shape.codes, plot::Path::LineTo);
        if (!s.shape.codes.empty())
            s.shape.codes[0] = plot::Path::MoveTo;
        break;
    }
    default: break;
    }
    if (kind >= HatchKind::SmallCircles && kind <= HatchKind::Stars) {
        if (s.numRows <= 0) { s.numShapes = 0; s.numVertices = 0; }
        else {
            s.numShapes = (s.numRows / 2 + 1) * (s.numRows + 1) +
                          (s.numRows / 2) * s.numRows;
            s.numVertices = s.numShapes * int(s.shape.vertices.size()) *
                            (s.filled ? 1 : 2);
        }
    }
    return s;
}
} // namespace vpbind

// volcano/plot/Path.cpp — Path flattening, bounds, triangulation, clipping
#include "volcano/plot/Path.hpp"
#include "PathInternal.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace volcano::plot {

namespace {

Point2D quadAt(Point2D p0, Point2D c, Point2D p1, float t) {
    float u = 1.0f - t;
    return {u * u * p0.x + 2 * u * t * c.x + t * t * p1.x,
            u * u * p0.y + 2 * u * t * c.y + t * t * p1.y};
}

Point2D cubicAt(Point2D p0, Point2D c1, Point2D c2, Point2D p1, float t) {
    float u = 1.0f - t;
    return {u*u*u*p0.x + 3*u*u*t*c1.x + 3*u*t*t*c2.x + t*t*t*p1.x,
            u*u*u*p0.y + 3*u*u*t*c1.y + 3*u*t*t*c2.y + t*t*t*p1.y};
}

} // namespace

// ─── flattening ───────────────────────────────────────────────────────────

std::vector<Path::Subpath> Path::toPolylines(int curveSteps) const {
    std::vector<Subpath> out;
    if (codes.empty()) {
        if (!vertices.empty()) out.push_back({vertices, false});
        return out;
    }
    Subpath cur;
    Point2D pen{0, 0};
    Point2D subStart{0, 0};
    size_t i = 0;
    while (i < codes.size()) {
        Code c = codes[i];
        Point2D v = vertices[i];
        switch (c) {
        case MoveTo:
            if (!cur.points.empty()) out.push_back(std::move(cur));
            cur = Subpath{};
            cur.points.push_back(v);
            pen = subStart = v;
            break;
        case LineTo:
            cur.points.push_back(v);
            pen = v;
            break;
        case Curve3:
            if (i + 1 < codes.size()) {
                Point2D ctrl = v, end = vertices[i + 1];
                for (int s = 1; s <= curveSteps; ++s)
                    cur.points.push_back(
                        quadAt(pen, ctrl, end, float(s) / curveSteps));
                pen = end;
                ++i;
            }
            break;
        case Curve4:
            if (i + 2 < codes.size()) {
                Point2D c1 = v, c2 = vertices[i + 1], end = vertices[i + 2];
                for (int s = 1; s <= curveSteps; ++s)
                    cur.points.push_back(
                        cubicAt(pen, c1, c2, end, float(s) / curveSteps));
                pen = end;
                i += 2;
            }
            break;
        case ClosePoly:
            cur.closed = true;
            pen = subStart;
            break;
        case Stop:
        default:
            break;
        }
        ++i;
    }
    if (!cur.points.empty()) out.push_back(std::move(cur));
    return out;
}

std::vector<Point2D> Path::flatten(int curveSteps) const {
    std::vector<Point2D> out;
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    for (const auto& sp : toPolylines(curveSteps)) {
        if (!out.empty()) out.push_back({nan, nan});
        out.insert(out.end(), sp.points.begin(), sp.points.end());
        if (sp.closed && !sp.points.empty()) out.push_back(sp.points.front());
    }
    return out;
}

std::pair<Point2D, Point2D> Path::bounds() const {
    if (vertices.empty()) return {{0, 0}, {0, 0}};
    Point2D lo{std::numeric_limits<float>::max(),
               std::numeric_limits<float>::max()};
    Point2D hi{std::numeric_limits<float>::lowest(),
               std::numeric_limits<float>::lowest()};
    for (size_t i = 0; i < vertices.size(); ++i) {
        // CLOSEPOLY carries a dummy vertex — skip it.
        if (i < codes.size() && codes[i] == ClosePoly) continue;
        Point2D p = vertices[i];
        lo.x = std::min(lo.x, p.x); lo.y = std::min(lo.y, p.y);
        hi.x = std::max(hi.x, p.x); hi.y = std::max(hi.y, p.y);
    }
    return {lo, hi};
}

bool Path::containsPoint(Point2D p, int curveSteps) const {
    bool inside = false;
    for (const auto& sp : toPolylines(curveSteps))
        if (pointInRing(p, sp.points)) inside = !inside;
    return inside;
}

Path Path::transformed(const Transform& t) const {
    Path out = *this;
    for (auto& v : out.vertices) v = t.apply(v);
    return out;
}

} // namespace volcano::plot

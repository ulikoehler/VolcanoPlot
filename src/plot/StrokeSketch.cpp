// volcano/plot/StrokeSketch.cpp — xkcd-style sketch wobble
#include <volcano/plot/Stroke.hpp>
#include "volcano/plot/Path.hpp"

#include <cmath>
#include <limits>
#include <initializer_list>

namespace volcano::plot {

// ─── sketch wobble ────────────────────────────────────────────────────────

std::vector<Point2D> sketchPolyline(std::span<const Point2D> points,
                                    float scale, float length,
                                    uint64_t seed) {
    if (points.size() < 2 || scale <= 0.0f)
        return {points.begin(), points.end()};
    // Resample at ~length/8 spacing, then offset each interior sample
    // perpendicular to the local direction with a smooth pseudo-random
    // profile (sinusoidal sum decorrelated by a splitmix64 hash).
    auto rng = [s = seed](uint64_t i) mutable {
        s += 0x9e3779b97f4a7c15ULL + i;
        uint64_t z = s;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return (z ^ (z >> 31)) / 18446744073709551616.0;
    };
    float step = std::max(4.0f, length * 0.125f);
    std::vector<Point2D> out;
    Point2D prev = points[0];
    out.push_back(prev);
    float arc = 0;
    for (size_t i = 1; i < points.size(); ++i) {
        Point2D a = prev, b = points[i];
        float segLen = std::hypot(b.x - a.x, b.y - a.y);
        int n = std::max(1, int(segLen / step));
        for (int s = 1; s <= n; ++s) {
            float t = float(s) / n;
            Point2D p{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
            arc += segLen / n;
            float ph = rng(i * 131 + s) * 6.2831853f;
            float wob = scale * 1.5f *
                        std::sin(6.2831853f * arc / length + ph);
            float nx = -(b.y - a.y), ny = (b.x - a.x);
            float nl = std::hypot(nx, ny);
            if (nl > 1e-9f) { p.x += nx / nl * wob; p.y += ny / nl * wob; }
            out.push_back(p);
        }
        prev = b;
    }
    return out;
}

} // namespace volcano::plot

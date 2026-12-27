// volcano/plot/PathTriangulate.cpp — ear clipping and scanline fill
#include "volcano/plot/Path.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace volcano::plot {

namespace {

float cross2(Point2D o, Point2D a, Point2D b) {
    return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

} // namespace

// ─── ear clipping ─────────────────────────────────────────────────────────

std::vector<Point2D> earClip(std::span<const Point2D> ringIn) {
    // Normalize to a clean open ring.
    std::vector<Point2D> ring(ringIn.begin(), ringIn.end());
    while (ring.size() > 1 &&
           std::abs(ring.front().x - ring.back().x) < 1e-9f &&
           std::abs(ring.front().y - ring.back().y) < 1e-9f)
        ring.pop_back();
    std::vector<Point2D> out;
    size_t n = ring.size();
    if (n < 3) return out;

    // Signed area → winding.
    float area = 0;
    for (size_t i = 0, j = n - 1; i < n; j = i++)
        area += ring[j].x * ring[i].y - ring[i].x * ring[j].y;
    if (area < 0) std::reverse(ring.begin(), ring.end()); // want CCW

    std::vector<size_t> idx(n);
    for (size_t i = 0; i < n; ++i) idx[i] = i;

    size_t guard = 0;
    while (idx.size() > 3 && guard++ < n * n) {
        bool clipped = false;
        size_t m = idx.size();
        for (size_t i = 0; i < m; ++i) {
            Point2D a = ring[idx[(i + m - 1) % m]];
            Point2D b = ring[idx[i]];
            Point2D c = ring[idx[(i + 1) % m]];
            if (cross2(a, b, c) <= 1e-12f) continue; // reflex/collinear
            bool ear = true;
            for (size_t k = 0; k < m && ear; ++k) {
                if (k == (i + m - 1) % m || k == i || k == (i + 1) % m)
                    continue;
                Point2D p = ring[idx[k]];
                if (cross2(a, b, p) >= -1e-9f &&
                    cross2(b, c, p) >= -1e-9f &&
                    cross2(c, a, p) >= -1e-9f)
                    ear = false;
            }
            if (ear) {
                out.push_back(a); out.push_back(b); out.push_back(c);
                idx.erase(idx.begin() + ptrdiff_t(i));
                clipped = true;
                break;
            }
        }
        if (!clipped) break; // degenerate — emit fan fallback below
    }
    if (idx.size() == 3)
        for (auto k : idx) out.push_back(ring[k]);
    else if (out.empty() && n >= 3) {
        // Fallback: fan triangulation (safe for convex/star shapes).
        for (size_t i = 1; i + 1 < n; ++i) {
            out.push_back(ring[0]);
            out.push_back(ring[i]);
            out.push_back(ring[i + 1]);
        }
    }
    return out;
}

std::vector<Point2D> columnFill(
    std::span<const std::vector<Point2D>> rings, int col0, int col1) {
    std::vector<Point2D> out;
    if (col1 < col0) return out;
    std::vector<std::vector<float>> cross(size_t(col1 - col0 + 1));
    for (const auto& ring : rings) {
        size_t n = ring.size();
        if (n < 3) continue;
        for (size_t i = 0, j = n - 1; i < n; j = i++) {
            float ax = ring[j].x, bx = ring[i].x;
            float lo = std::min(ax, bx), hi = std::max(ax, bx);
            int cMin = std::max(int(std::ceil(lo - 0.5f)), col0);
            int cMax = std::min(int(std::ceil(hi - 0.5f)), col1 + 1);
            float dx = bx - ax;
            if (std::abs(dx) < 1e-12f) continue;
            float ay = ring[j].y, by = ring[i].y;
            for (int c = cMin; c < cMax; ++c) {
                float t = (float(c) + 0.5f - ax) / dx;
                cross[size_t(c - col0)].push_back(ay + t * (by - ay));
            }
        }
    }
    for (int c = col0; c <= col1; ++c) {
        auto& ys = cross[size_t(c - col0)];
        if (ys.size() < 2) continue;
        std::ranges::sort(ys);
        // Even-odd: inside between crossing pairs.
        for (size_t k = 0; k + 1 < ys.size(); k += 2) {
            float y0 = ys[k], y1 = ys[k + 1];
            if (y1 - y0 <= 0.0f) continue;
            float x0 = float(c), x1 = x0 + 1.0f;
            out.push_back({x0, y0});
            out.push_back({x1, y0});
            out.push_back({x1, y1});
            out.push_back({x0, y0});
            out.push_back({x1, y1});
            out.push_back({x0, y1});
        }
    }
    return out;
}

} // namespace volcano::plot

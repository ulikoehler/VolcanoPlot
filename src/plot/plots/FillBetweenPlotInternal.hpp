// volcano/plot/plots/FillBetweenPlotInternal.hpp — helpers shared across FillBetweenPlot*.cpp
#pragma once

#include "volcano/plot/plots/FillBetweenPlot.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace volcano::plot {

/// GPU envelope limit: one vkCmdUpdateBuffer call caps at 64 KiB and a
/// record is 16 B. Larger bands keep the existing CPU paths.
constexpr size_t kMaxGpuEnvelopePoints = 4096;

/// mpl cbook.contiguous_regions: (start, end) index pairs covering the
/// contiguous true-runs of `mask`.
inline std::vector<std::pair<size_t, size_t>>
contiguousRegions(const std::vector<bool>& mask) {
    std::vector<std::pair<size_t, size_t>> out;
    const size_t n = mask.size();
    for (size_t i = 0; i < n;) {
        if (!mask[i]) { ++i; continue; }
        size_t j = i + 1;
        while (j < n && mask[j]) ++j;
        out.emplace_back(i, j);
        i = j;
    }
    return out;
}

/// The effective mpl fill mask: `where` (if given) AND-ed with the
/// finite mask of all three input arrays.
inline std::vector<bool> fillMask(const std::vector<float>& x,
                           const std::vector<float>& y1,
                           const std::vector<float>& y2,
                           const std::vector<bool>& where) {
    const size_t n = std::min({x.size(), y1.size(), y2.size()});
    std::vector<bool> mask(n, true);
    for (size_t i = 0; i < n; ++i)
        mask[i] = std::isfinite(x[i]) && std::isfinite(y1[i]) &&
                  std::isfinite(y2[i]);
    if (where.size() == n)
        for (size_t i = 0; i < n; ++i) mask[i] = mask[i] && where[i];
    return mask;
}

/// np.interp(x, xp, fp) for a 1- or 2-point sorted xp (clamped ends).
inline float interp1(float x, float x0, float x1, float f0, float f1) {
    if (x0 == x1) return x < x0 ? f0 : f1;
    float w = std::clamp((x - x0) / (x1 - x0), 0.0f, 1.0f);
    return f0 + w * (f1 - f0);
}

/// mpl FillBetweenPolyCollection._get_interpolating_points: the
/// interpolated f1==f2 crossing inside segment [idx-1, idx], returned
/// as the (x, f1) point on the upper curve.
inline Point2D crossingPoint(const std::vector<float>& x,
                      const std::vector<float>& y1,
                      const std::vector<float>& y2, size_t idx) {
    const size_t im1 = idx > 0 ? idx - 1 : 0;
    float d0 = y1[im1] - y2[im1], d1 = y1[idx] - y2[idx];
    float ta = x[im1], tb = x[idx];
    if (d0 > d1) { std::swap(d0, d1); std::swap(ta, tb); }
    float tc = interp1(0.0f, d0, d1, ta, tb);
    float fc = x[im1] <= x[idx]
                   ? interp1(tc, x[im1], x[idx], y1[im1], y1[idx])
                   : interp1(tc, x[idx], x[im1], y1[idx], y1[im1]);
    return {tc, fc};
}

/// Emit a quad as two triangles (upper-left, upper-right, lower-left /
/// upper-right, lower-right, lower-left).
inline void emitQuad(std::vector<Point2D>& outPos, std::vector<Color>& outColor,
              Color color, Point2D ul, Point2D ur, Point2D ll, Point2D lr) {
    outPos.insert(outPos.end(), {ul, ur, ll, ur, lr, ll});
    for (int j = 0; j < 6; ++j) outColor.push_back(color);
}

inline void emitTri(std::vector<Point2D>& outPos, std::vector<Color>& outColor,
             Color color, Point2D a, Point2D b, Point2D c) {
    outPos.insert(outPos.end(), {a, b, c});
    for (int j = 0; j < 3; ++j) outColor.push_back(color);
}

/// Triangle list for the fill between y1 (upper) and y2 (lower). With
/// `where`, each contiguous true-run is emitted separately; with
/// `interpolate` each run is extended to the y1==y2 crossing point at
/// its boundaries (mpl FillBetweenPolyCollection._make_verts_for_region).
inline void buildFillBetweenTriangles(const std::vector<float>& x,
                               const std::vector<float>& y1,
                               const std::vector<float>& y2,
                               const std::vector<bool>& where,
                               bool interpolate,
                               std::vector<Point2D>& outPos,
                               std::vector<Color>& outColor,
                               Color color) {
    const size_t n = std::min({x.size(), y1.size(), y2.size()});
    if (n < 2) return;
    auto mask = fillMask(x, y1, y2, where);
    for (auto [i0, i1] : contiguousRegions(mask)) {
        // An isolated True fills nothing (both adjacent segments are
        // False) — mpl documents the same where[i] && where[i+1] rule.
        if (i1 - i0 < 2) continue;
        for (size_t i = i0; i + 1 < i1; ++i)
            emitQuad(outPos, outColor, color,
                     {x[i], y1[i]}, {x[i + 1], y1[i + 1]},
                     {x[i], y2[i]}, {x[i + 1], y2[i + 1]});
        if (!interpolate) continue;
        if (i0 > 0) {
            Point2D p = crossingPoint(x, y1, y2, i0);
            emitTri(outPos, outColor, color, p,
                    {x[i0], y1[i0]}, {x[i0], y2[i0]});
        }
        if (i1 < n) {
            Point2D p = crossingPoint(x, y1, y2, i1);
            emitTri(outPos, outColor, color, p,
                    {x[i1 - 1], y1[i1 - 1]}, {x[i1 - 1], y2[i1 - 1]});
        }
    }
}

/// mpl fill geometry: each contiguous where-region becomes one
/// data-space polygon — [start, upper fwd, end, lower reversed].
/// Shared by the CPU raster path (patheffects/transform) and emitVector.
inline std::vector<std::vector<Point2D>>
fillPolygons(const std::vector<float>& x, const std::vector<float>& y1,
             const std::vector<float>& y2, const std::vector<bool>& where,
             bool interpolate) {
    const size_t n = std::min({x.size(), y1.size(), y2.size()});
    std::vector<std::vector<Point2D>> out;
    if (n < 2) return out;
    auto mask = fillMask(x, y1, y2, where);
    for (auto [i0, i1] : contiguousRegions(mask)) {
        if (i1 - i0 < 2) continue;
        Point2D start, end;
        if (interpolate) {
            start = crossingPoint(x, y1, y2, i0);
            end = crossingPoint(x, y1, y2, i1);
        } else {
            start = {x[i0], y2[i0]};
            end = {x[i1 - 1], y2[i1 - 1]};
        }
        std::vector<Point2D> poly;
        poly.reserve((i1 - i0) * 2 + 2);
        poly.push_back(start);
        for (size_t i = i0; i < i1; ++i) poly.push_back({x[i], y1[i]});
        poly.push_back(end);
        for (size_t i = i1; i-- > i0;) poly.push_back({x[i], y2[i]});
        if (poly.size() >= 3) out.push_back(std::move(poly));
    }
    return out;
}

} // namespace volcano::plot

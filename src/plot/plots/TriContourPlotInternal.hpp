// volcano/plot/plots/TriContourPlotInternal.hpp — helpers shared across TriContourPlot*.cpp
#pragma once

#include "volcano/plot/plots/TriContourPlot.hpp"
#include "volcano/plot/Ticks.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace volcano::plot {

inline const Colormap& defaultColormap() {
    return colormaps::viridis();
}

/// Linear interpolation of where a contour crosses an edge.
/// Returns the point where z = level between p0 and p1.
inline Point2D interpEdge(Point2D p0, float z0, Point2D p1, float z1, float level) {
    float denom = z1 - z0;
    if (std::abs(denom) < 1e-20f) return {(p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f};
    float t = (level - z0) / denom;
    return {p0.x + t * (p1.x - p0.x), p0.y + t * (p1.y - p0.y)};
}

/// Compute auto levels from data range.
inline std::vector<float> autoLevels(float vmin, float vmax, int n) {
    if (vmin >= vmax) { vmax = vmin + 1.0f; }
    // matplotlib _autolev: MaxNLocator(N+1) nice-number levels.
    return MaxNLocator(n + 1).tickValues(vmin, vmax);
}

/// mpl _autolev for *filled* contours: the level set brackets the data
/// range — one level below zmin and one above zmax — so the outer bands
/// cover the whole hull (`i0 = under[-1]`, `i1 = over[0]+1`; mpl's own
/// locator emits the exterior levels, ours doesn't, so extend by step).
inline std::vector<float> autoLevelsFilled(float vmin, float vmax, int n) {
    auto lev = autoLevels(vmin, vmax, n);
    if (lev.size() < 2) return lev;
    float step = lev[1] - lev[0];
    if (step <= 0.0f) step = 1.0f;
    if (lev.front() > vmin) lev.insert(lev.begin(), lev.front() - step);
    if (lev.back() < vmax) lev.push_back(lev.back() + step);
    return lev;
}

} // namespace volcano::plot

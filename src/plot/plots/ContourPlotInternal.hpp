// volcano/plot/plots/ContourPlotInternal.hpp — helpers shared across ContourPlot*.cpp
#pragma once

#include "volcano/plot/plots/ContourPlot.hpp"
#include "volcano/plot/Ticks.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace volcano::plot {

inline const Colormap& defaultColormap() {
    return colormaps::viridis();
}

// ─── Marching Squares Lookup Table ──────────────────────────────────────────
//
// Cell corner layout:
//   TL --- TR        3 --- 2
//    |       |        |       |
//   BL --- BR        0 --- 1
//
// Edge layout:
//   Edge 0: bottom (BL → BR)
//   Edge 1: right  (BR → TR)
//   Edge 2: top    (TR → TL)
//   Edge 3: left   (TL → BL)
//
// For a given level L, the 4-bit code is:
//   bit 0: BL >= L, bit 1: BR >= L, bit 2: TR >= L, bit 3: TL >= L
//
// For each case (0–15), the table gives pairs of edge indices to
// interpolate. -1 means no more segments.

struct EdgePair { int e0, e1; };

// Non-saddle cases (and saddle cases resolved with center < level).
constexpr EdgePair kMarchTable[16] = {
    {-1, -1},  //  0: none above
    { 3,  0},  //  1: BL
    { 0,  1},  //  2: BR
    { 3,  1},  //  3: BL, BR
    { 1,  2},  //  4: TR
    { 3,  2},  //  5: BL, TR (saddle, center below)
    { 0,  2},  //  6: BR, TR
    { 3,  2},  //  7: BL, BR, TR
    { 2,  3},  //  8: TL
    { 0,  2},  //  9: BL, TL
    { 0,  3},  // 10: BR, TL (saddle, center below)
    { 1,  2},  // 11: BL, BR, TL
    { 1,  3},  // 12: TR, TL
    { 0,  1},  // 13: BL, TR, TL
    { 0,  3},  // 14: BR, TR, TL
    {-1, -1},  // 15: all above
};

// Saddle alternatives (center >= level merges the above-regions).
constexpr EdgePair kMarchSaddleAbove[16] = {
    {-1, -1},  //  0
    { 3,  0},  //  1
    { 0,  1},  //  2
    { 3,  1},  //  3
    { 1,  2},  //  4
    { 0,  1},  //  5: BL, TR (saddle, center above) → connect 0-1, 2-3
    { 0,  2},  //  6
    { 3,  2},  //  7
    { 2,  3},  //  8
    { 0,  2},  //  9
    { 1,  2},  // 10: BR, TL (saddle, center above) → connect 1-2, 0-3
    { 1,  2},  // 11
    { 1,  3},  // 12
    { 0,  1},  // 13
    { 0,  3},  // 14
    {-1, -1},  // 15
};

// Only cases 5 and 10 are saddles.
constexpr bool isSaddle(int code) { return code == 5 || code == 10; }

/// Interpolate the position where `level` crosses an edge of the cell.
/// edge 0=bottom, 1=right, 2=top, 3=left.
inline Point2D interpEdge(int edge, float level,
                   float x0, float y0, float x1, float y1,
                   float vBL, float vBR, float vTR, float vTL) {
    auto lerp = [](float a, float b, float t) { return a + t * (b - a); };
    switch (edge) {
    case 0: { // bottom: BL→BR
        float t = (level - vBL) / (vBR - vBL);
        return {lerp(x0, x1, t), y0};
    }
    case 1: { // right: BR→TR
        float t = (level - vBR) / (vTR - vBR);
        return {x1, lerp(y0, y1, t)};
    }
    case 2: { // top: TR→TL
        float t = (level - vTR) / (vTL - vTR);
        return {lerp(x1, x0, t), y1};
    }
    default: { // left: TL→BL
        float t = (level - vTL) / (vBL - vTL);
        return {x0, lerp(y1, y0, t)};
    }
    }
}

/// Sutherland-Hodgman polygon clipping vertex with associated scalar value.
struct ClipVertex { Point2D pos; float val; };

/// Clip polygon to keep vertices with val >= level.
inline std::vector<ClipVertex> clipAbove(std::span<const ClipVertex> poly, float level) {
    std::vector<ClipVertex> out;
    if (poly.empty()) return out;
    auto n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const auto& cur = poly[i];
        const auto& nxt = poly[(i + 1) % n];
        bool curIn = cur.val >= level;
        bool nxtIn = nxt.val >= level;
        if (curIn) out.push_back(cur);
        if (curIn != nxtIn) {
            float t = (level - cur.val) / (nxt.val - cur.val);
            out.push_back({{
                cur.pos.x + t * (nxt.pos.x - cur.pos.x),
                cur.pos.y + t * (nxt.pos.y - cur.pos.y)
            }, level});
        }
    }
    return out;
}

/// Clip polygon to keep vertices with val <= level.
inline std::vector<ClipVertex> clipBelow(std::span<const ClipVertex> poly, float level) {
    std::vector<ClipVertex> out;
    if (poly.empty()) return out;
    auto n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const auto& cur = poly[i];
        const auto& nxt = poly[(i + 1) % n];
        bool curIn = cur.val <= level;
        bool nxtIn = nxt.val <= level;
        if (curIn) out.push_back(cur);
        if (curIn != nxtIn) {
            float t = (level - cur.val) / (nxt.val - cur.val);
            out.push_back({{
                cur.pos.x + t * (nxt.pos.x - cur.pos.x),
                cur.pos.y + t * (nxt.pos.y - cur.pos.y)
            }, level});
        }
    }
    return out;
}

/// Compute auto levels evenly spaced across the value range.
inline std::vector<float> autoLevels(float vmin, float vmax, int n) {
    if (n < 2) n = 2;
    if (vmax <= vmin) vmax = vmin + 1.0f;
    // matplotlib _autolev: MaxNLocator(N+1) nice-number levels.
    return MaxNLocator(n + 1).tickValues(vmin, vmax);
}

/// Find the value range of a grid.
inline std::pair<float, float> gridValueRange(const Grid2D& grid) {
    if (grid.valueRange.valid())
        return {grid.valueRange.min, grid.valueRange.max};
    float vmin = std::numeric_limits<float>::max();
    float vmax = std::numeric_limits<float>::lowest();
    for (float v : grid.values) {
        vmin = std::min(vmin, v);
        vmax = std::max(vmax, v);
    }
    return {vmin, vmax};
}
} // namespace volcano::plot

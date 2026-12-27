// volcano/plot/CollectionsInternal.hpp — helpers shared across Collections*.cpp
#pragma once

#include "volcano/plot/Collections.hpp"

#include <span>
#include <vector>

namespace volcano::plot {

/// Stroke one pixel-space polyline (closed or open) into triangles.
inline void appendStroke(std::vector<Point2D>& out, std::span<const Point2D> pts,
                         bool closed, float lw, std::span<const float> dashes,
                         float dashOffset) {
    std::vector<Point2D> pp(pts.begin(), pts.end());
    if (closed && pp.size() > 2 &&
        (std::abs(pp.front().x - pp.back().x) > 1e-6f ||
         std::abs(pp.front().y - pp.back().y) > 1e-6f))
        pp.push_back(pp.front());
    if (pp.size() < 2) return;
    StrokeParams sp;
    sp.width = lw;
    sp.dashes.assign(dashes.begin(), dashes.end());
    sp.dashOffset = dashOffset;
    auto mesh = strokePolyline(pp, sp);
    out.insert(out.end(), mesh.verts.begin(), mesh.verts.end());
}

template <class T>
inline const T& at(const std::vector<T>& v, size_t i, const T& fallback) {
    return v.empty() ? fallback : v[i % v.size()];
}

} // namespace volcano::plot

// volcano/plot/PathInternal.hpp — helpers shared across Path*.cpp
#pragma once

#include "volcano/plot/Path.hpp"

#include <span>

namespace volcano::plot {

inline bool pointInRing(Point2D p, std::span<const Point2D> ring) {
    bool inside = false;
    size_t n = ring.size();
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        Point2D a = ring[i], b = ring[j];
        if ((a.y > p.y) != (b.y > p.y) &&
            p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x)
            inside = !inside;
    }
    return inside;
}

} // namespace volcano::plot

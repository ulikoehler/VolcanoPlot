// volcano/plot/plots/HistPlotInternal.hpp — helpers shared across HistPlot*.cpp
#pragma once

#include "volcano/plot/plots/HistPlot.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace volcano::plot {

/// Sturges' rule: ceil(log2(n) + 1)
inline int sturgesBins(size_t n) {
    return static_cast<int>(std::ceil(std::log2(static_cast<double>(n)) + 1.0));
}

/// Rice's rule: 2 * n^(1/3)
inline int riceBins(size_t n) {
    return static_cast<int>(std::ceil(2.0 * std::cbrt(static_cast<double>(n))));
}

/// Square root rule: sqrt(n)
inline int squareBins(size_t n) {
    return static_cast<int>(std::ceil(std::sqrt(static_cast<double>(n))));
}

/// Freedman-Diaconis rule: bin_width = 2 * IQR / n^(1/3)
/// Returns the number of bins. iqrMin/iqrMax define the data range.
inline int fdBins(const std::vector<float>& sorted, float dataMin, float dataMax) {
    size_t n = sorted.size();
    if (n < 2) return 1;
    // IQR: Q3 - Q1
    size_t q1Idx = n / 4;
    size_t q3Idx = (3 * n) / 4;
    float q1 = sorted[q1Idx];
    float q3 = sorted[q3Idx];
    float iqr = q3 - q1;
    if (iqr <= 0) return sturgesBins(n);
    double binWidth = 2.0 * iqr / std::cbrt(static_cast<double>(n));
    if (binWidth <= 0) return sturgesBins(n);
    return static_cast<int>(std::ceil((dataMax - dataMin) / binWidth));
}

/// Emit a filled axis-aligned rectangle as two triangles.
inline void emitQuad(std::vector<Point2D>& pos, float x0, float y0,
              float x1, float y1) {
    pos.insert(pos.end(), {{x0, y0}, {x1, y0}, {x0, y1},
                           {x1, y0}, {x1, y1}, {x0, y1}});
}

} // namespace volcano::plot

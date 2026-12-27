// src/encode/ResizeInternal.hpp — shared separable resize coefficients
//
// Port of the Pillow-exact resampling math used by
// ~/dev/VulkanExamples/p81_resize: support-scaled window, normalized
// double weights quantized to int32 at PRECISION_BITS=22, and a
// half-unit rounding bias in the accumulator. The CPU and GPU resize
// paths use the exact same tables so their outputs are bit-identical.
#pragma once

#include <volcano/encode/VariantEncoder.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace volcano::encode::detail {

struct ResizeAxis {
    uint32_t inSize = 0;
    uint32_t outSize = 0;
    uint32_t ksize = 0;
    /// Two ints per output pixel: {xmin, count}.
    std::vector<int32_t> bounds;
    /// outSize * ksize int32 weights (PRECISION_BITS=22 fixed point).
    std::vector<int32_t> coefs;
};

constexpr int kResizePrecisionBits = 22;
constexpr double kPi = 3.14159265358979323846;

inline double boxFilter(double x) {
    return (x > -0.5 && x <= 0.5) ? 1.0 : 0.0;
}
inline double bilinearFilter(double x) {
    if (x < 0.0) x = -x;
    return (x < 1.0) ? 1.0 - x : 0.0;
}
inline double hammingFilter(double x) {
    if (x < 0.0) x = -x;
    if (x == 0.0) return 1.0;
    if (x >= 1.0) return 0.0;
    x = x * kPi;
    return std::sin(x) / x * (0.54 + 0.46 * std::cos(x));
}
inline double bicubicFilter(double x) {
    const double a = -0.5;
    if (x < 0.0) x = -x;
    if (x < 1.0) return ((a + 2.0) * x - (a + 3.0)) * x * x + 1.0;
    if (x < 2.0) return (((x - 5.0) * x + 8.0) * x - 4.0) * a;
    return 0.0;
}
inline double sincFilter(double x) {
    if (x == 0.0) return 1.0;
    x = x * kPi;
    return std::sin(x) / x;
}
inline double lanczosFilter(double x) {
    if (-3.0 <= x && x < 3.0)
        return sincFilter(x) * sincFilter(x / 3.0);
    return 0.0;
}

struct FilterDef {
    double (*fn)(double);
    double support;
};

inline FilterDef filterDef(ResizeFilter f) {
    switch (f) {
        case ResizeFilter::Box:      return {boxFilter, 0.5};
        case ResizeFilter::Hamming:  return {hammingFilter, 1.0};
        case ResizeFilter::Bicubic:  return {bicubicFilter, 2.0};
        case ResizeFilter::Lanczos:  return {lanczosFilter, 3.0};
        case ResizeFilter::Nearest:  return {nullptr, 0.0};
        case ResizeFilter::Bilinear:
        default:                     return {bilinearFilter, 1.0};
    }
}

/// Pillow NEAREST uses ImagingScaleAffine's iterative accumulation —
/// not xin = a0*(x+0.5) — which matters for exact integer ratios.
inline ResizeAxis nearestAxis(uint32_t inSize, uint32_t outSize) {
    ResizeAxis a;
    a.inSize = inSize;
    a.outSize = outSize;
    a.ksize = 1;
    a.bounds.resize(size_t(outSize) * 2);
    a.coefs.assign(outSize, 1 << kResizePrecisionBits);
    double a0 = double(inSize) / double(outSize);
    double xo = 0.5 * a0;
    for (uint32_t xx = 0; xx < outSize; ++xx) {
        int sx = int(xo);
        if (sx >= int(inSize)) sx = int(inSize) - 1;
        a.bounds[size_t(xx) * 2] = sx;
        a.bounds[size_t(xx) * 2 + 1] = 1;
        xo += a0;
    }
    return a;
}

inline ResizeAxis computeResizeAxis(uint32_t inSize, uint32_t outSize,
                                    ResizeFilter filter) {
    if (inSize == 0 || outSize == 0) return {};
    if (filter == ResizeFilter::Nearest) return nearestAxis(inSize, outSize);

    FilterDef f = filterDef(filter);
    double scale = double(inSize) / double(outSize);
    double filterscale = std::max(scale, 1.0);
    double support = f.support * filterscale;
    uint32_t ksize = uint32_t(std::ceil(support)) * 2u + 1u;
    double inv_fs = 1.0 / filterscale;

    ResizeAxis a;
    a.inSize = inSize;
    a.outSize = outSize;
    a.ksize = ksize;
    a.bounds.resize(size_t(outSize) * 2);
    a.coefs.assign(size_t(outSize) * ksize, 0);
    std::vector<double> k(ksize, 0.0);

    for (uint32_t xx = 0; xx < outSize; ++xx) {
        double center = (xx + 0.5) * scale;
        int xmin = int(center - support + 0.5);
        if (xmin < 0) xmin = 0;
        int xmax = int(center + support + 0.5);
        if (xmax > int(inSize)) xmax = int(inSize);
        xmax -= xmin;
        double ww = 0.0;
        for (int x = 0; x < xmax; ++x) {
            double w = f.fn((x + xmin - center + 0.5) * inv_fs);
            k[x] = w;
            ww += w;
        }
        if (ww != 0.0)
            for (int x = 0; x < xmax; ++x) k[x] /= ww;
        for (uint32_t x = uint32_t(xmax); x < ksize; ++x) k[x] = 0.0;
        for (uint32_t x = 0; x < ksize; ++x) {
            double v = k[x] * double(1 << kResizePrecisionBits);
            a.coefs[size_t(xx) * ksize + x] =
                int32_t(v < 0.0 ? v - 0.5 : v + 0.5);
        }
        a.bounds[size_t(xx) * 2] = xmin;
        a.bounds[size_t(xx) * 2 + 1] = xmax;
    }
    return a;
}

} // namespace volcano::encode::detail

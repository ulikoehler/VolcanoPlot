/// @file Mlab.cpp — matplotlib.mlab numerical helpers.
///
/// Formulas mirror matplotlib/mlab.py (_spectral_helper, detrend,
/// window_*, stride_windows, prctile, bivariate_normal, PCA) and
/// scipy's gaussian_kde for the KDE class.

#include "volcano/plot/Mlab.hpp"
#include "MlabInternal.hpp"

#include <algorithm>
#include <format>
#include <numeric>
#include <random>
#include <stdexcept>

namespace volcano::plot::mlab {

Detrend detrendKey(std::string_view key) {
    if (key == "none") return Detrend::None;
    if (key == "linear") return Detrend::Linear;
    if (key == "mean" || key == "constant" || key == "default" ||
        key.empty())
        return Detrend::Mean;
    throw std::invalid_argument(
        std::format("unrecognized detrend key '{}'", std::string(key)));
    return Detrend::None;  // unreachable — placates the compiler
}

std::vector<float> detrendNone(std::span<const float> x) {
    return {x.begin(), x.end()};
}

std::vector<float> detrendMean(std::span<const float> x) {
    if (x.empty()) return {};
    double m = std::accumulate(x.begin(), x.end(), 0.0) /
               double(x.size());
    std::vector<float> out(x.size());
    for (size_t i = 0; i < x.size(); ++i) out[i] = x[i] - float(m);
    return out;
}

std::vector<float> detrendLinear(std::span<const float> y) {
    const size_t n = y.size();
    if (n < 2) return {y.begin(), y.end()};
    // mpl detrend_linear: lstsq on [x, 1] → subtract a*x + b.
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (size_t i = 0; i < n; ++i) {
        sx += double(i); sy += y[i];
        sxx += double(i) * double(i); sxy += double(i) * y[i];
    }
    double det = double(n) * sxx - sx * sx;
    double a = det != 0 ? (double(n) * sxy - sx * sy) / det : 0.0;
    double b = (sy - a * sx) / double(n);
    std::vector<float> out(n);
    for (size_t i = 0; i < n; ++i)
        out[i] = y[i] - float(a * double(i) + b);
    return out;
}

void detrendInPlace(std::span<float> seg, Detrend key) {
    const size_t n = seg.size();
    if (key == Detrend::None || n == 0) return;
    if (key == Detrend::Mean) {
        double m = std::accumulate(seg.begin(), seg.end(), 0.0) / double(n);
        for (auto& v : seg) v -= float(m);
        return;
    }
    if (n < 2) return;
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (size_t i = 0; i < n; ++i) {
        sx += double(i); sy += seg[i];
        sxx += double(i) * double(i); sxy += double(i) * seg[i];
    }
    double det = double(n) * sxx - sx * sx;
    double a = det != 0 ? (double(n) * sxy - sx * sy) / det : 0.0;
    double b = (sy - a * sx) / double(n);
    for (size_t i = 0; i < n; ++i)
        seg[i] -= float(a * double(i) + b);
}

std::vector<float> prepareSegments(std::span<const float> sig,
                                   std::span<const float> win,
                                   uint32_t n, uint32_t step,
                                   uint32_t numSegs, Detrend key) {
    std::vector<float> out(size_t(numSegs) * n, 0.0f);
    for (uint32_t s = 0; s < numSegs; ++s) {
        float* row = out.data() + size_t(s) * n;
        const uint32_t off = s * step;
        for (uint32_t i = 0; i < n; ++i)
            row[i] = (off + i < sig.size()) ? sig[off + i] : 0.0f;
        detrendInPlace(std::span<float>(row, n), key);
        for (uint32_t i = 0; i < n; ++i)
            row[i] *= i < win.size() ? win[i] : 0.0f;
    }
    return out;
}

std::vector<float> detrend(std::span<const float> x, Detrend key) {
    switch (key) {
    case Detrend::Mean: return detrendMean(x);
    case Detrend::Linear: return detrendLinear(x);
    default: return detrendNone(x);
    }
}

std::vector<float> windowNone(std::span<const float> x) {
    return {x.begin(), x.end()};
}
std::vector<float> windowHanning(std::span<const float> x) {
    std::vector<float> out(x.size());
    bool ok;
    auto w = windowVals("hann", uint32_t(x.size()), &ok);
    for (size_t i = 0; i < x.size(); ++i) out[i] = x[i] * w[i];
    return out;
}
std::vector<float> windowHamming(std::span<const float> x) {
    std::vector<float> out(x.size());
    bool ok;
    auto w = windowVals("hamming", uint32_t(x.size()), &ok);
    for (size_t i = 0; i < x.size(); ++i) out[i] = x[i] * w[i];
    return out;
}
std::vector<float> windowBlackman(std::span<const float> x) {
    std::vector<float> out(x.size());
    bool ok;
    auto w = windowVals("blackman", uint32_t(x.size()), &ok);
    for (size_t i = 0; i < x.size(); ++i) out[i] = x[i] * w[i];
    return out;
}
std::vector<float> windowByName(std::string_view name, size_t n) {
    bool ok;
    auto w = windowVals(name, uint32_t(n), &ok);
    if (!ok)
        throw std::invalid_argument(
            std::format("unrecognized window '{}'", std::string(name)));
    return w;
}

std::vector<float> applyWindow(std::span<const float> x,
                               std::span<const float> window) {
    if (window.empty())
        throw std::invalid_argument("apply_window: empty window");
    std::vector<float> out(x.size());
    for (size_t i = 0; i < x.size(); ++i)
        out[i] = x[i] * window[i % window.size()];
    return out;
}

std::vector<std::vector<float>> strideWindows(
    std::span<const float> x, uint32_t n, uint32_t noverlap) {
    // mpl stride_windows: step = n - noverlap.
    uint32_t step = n - std::min(noverlap, n - 1);
    std::vector<std::vector<float>> out;
    if (x.size() < n || step == 0) return out;
    for (size_t off = 0; off + n <= x.size(); off += step)
        out.emplace_back(x.begin() + off, x.begin() + off + n);
    return out;
}

std::vector<float> prctile(std::span<const float> x,
                           std::span<const float> p) {
    std::vector<float> s(x.begin(), x.end());
    std::ranges::sort(s);
    std::vector<float> out;
    out.reserve(p.size());
    for (float v : p) {
        if (s.empty()) { out.push_back(0.0f); continue; }
        float rank = v / 100.0f * float(s.size() - 1);
        size_t lo = size_t(rank);
        size_t hi = std::min(lo + 1, s.size() - 1);
        float f = rank - float(lo);
        out.push_back(s[lo] * (1.0f - f) + s[hi] * f);
    }
    return out;
}

std::vector<float> bivariateNormal(
    std::span<const float> xs, std::span<const float> ys,
    float sigmax, float sigmay, float mux, float muy, float sigmaxy) {
    // mpl mlab.bivariate_normal.
    float rho = sigmaxy / (sigmax * sigmay);
    float rho2 = rho * rho;
    float denom = 2.0f * kPi * sigmax * sigmay *
                  std::sqrt(std::max(1.0f - rho2, 1e-30f));
    std::vector<float> out(ys.size() * xs.size());
    for (size_t j = 0; j < ys.size(); ++j) {
        for (size_t i = 0; i < xs.size(); ++i) {
            float dx = xs[i] - mux, dy = ys[j] - muy;
            float z = dx * dx / (sigmax * sigmax) +
                      dy * dy / (sigmay * sigmay) -
                      2.0f * rho * dx * dy / (sigmax * sigmay);
            out[j * xs.size() + i] =
                std::exp(-z / (2.0f * std::max(1.0f - rho2, 1e-30f))) /
                denom;
        }
    }
    return out;
}

void fft(std::vector<std::complex<float>>& data) {
    auto out = fftN(data);
    std::copy(out.begin(), out.end(), data.begin());
}
} // namespace volcano::plot::mlab

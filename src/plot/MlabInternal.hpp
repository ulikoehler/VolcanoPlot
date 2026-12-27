// volcano/plot/MlabInternal.hpp — helpers shared across Mlab*.cpp
#pragma once

#include "volcano/plot/Mlab.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numeric>
#include <string_view>
#include <vector>

namespace volcano::plot::mlab {

inline constexpr float kPi = 3.14159265358979323846f;

inline uint32_t nextPow2(uint32_t n) {
    uint32_t p = 1;
    while (p < n) p <<= 1;
    return p;
}

inline uint32_t bitReverse(uint32_t v, int bits) {
    uint32_t r = 0;
    for (int i = 0; i < bits; ++i) {
        r = (r << 1) | (v & 1u);
        v >>= 1;
    }
    return r;
}

/// Iterative radix-2 FFT (size must be a power of two).
inline void fftPow2(std::vector<std::complex<float>>& data) {
    const uint32_t n = static_cast<uint32_t>(data.size());
    if (n <= 1) return;
    int bits = 0;
    for (uint32_t tmp = n; tmp > 1; tmp >>= 1) ++bits;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t j = bitReverse(i, bits);
        if (j > i) std::swap(data[i], data[j]);
    }
    for (uint32_t len = 2; len <= n; len <<= 1) {
        float ang = -2.0f * kPi / static_cast<float>(len);
        std::complex<float> wlen(std::cos(ang), std::sin(ang));
        for (uint32_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (uint32_t k = 0; k < len / 2; ++k) {
                auto u = data[i + k];
                auto t = w * data[i + k + len / 2];
                data[i + k] = u + t;
                data[i + k + len / 2] = u - t;
                w *= wlen;
            }
        }
    }
}

/// Bluestein FFT for arbitrary n (via pow2 convolution).
inline std::vector<std::complex<float>> fftN(
    const std::vector<std::complex<float>>& x) {
    const size_t n = x.size();
    if (n == nextPow2(uint32_t(n))) {
        auto d = x;
        fftPow2(d);
        return d;
    }
    const size_t m = nextPow2(uint32_t(2 * n - 1));
    std::vector<std::complex<float>> a(m, {0.f, 0.f}), b(m, {0.f, 0.f});
    for (size_t k = 0; k < n; ++k) {
        float ph = kPi * float((k * k) % (2 * n)) / float(n);
        std::complex<float> e(std::cos(ph), -std::sin(ph));
        a[k] = x[k] * e;
        b[k] = std::conj(e);
        if (k > 0) b[m - k] = std::conj(e);
    }
    fftPow2(a);
    fftPow2(b);
    for (size_t k = 0; k < m; ++k) a[k] *= b[k];
    // inverse fft via conjugation trick.
    for (auto& v : a) v = std::conj(v);
    fftPow2(a);
    const float inv = 1.0f / static_cast<float>(m);
    std::vector<std::complex<float>> out(n);
    for (size_t k = 0; k < n; ++k) {
        float ph = kPi * float((k * k) % (2 * n)) / float(n);
        std::complex<float> e(std::cos(ph), -std::sin(ph));
        out[k] = std::conj(a[k]) * inv * e;
    }
    return out;
}

/// Window values for a named window (mpl window_* functions).
inline std::vector<float> windowVals(std::string_view name, uint32_t n,
                              bool* ok) {
    *ok = true;
    std::vector<float> w(n);
    if (n == 0) return w;
    for (uint32_t i = 0; i < n; ++i) {
        float t = n > 1 ? float(i) / float(n - 1) : 0.0f;
        if (name == "hann" || name == "hanning")
            w[i] = 0.5f * (1.0f - std::cos(2.0f * kPi * t));
        else if (name == "hamming")
            w[i] = 0.54f - 0.46f * std::cos(2.0f * kPi * t);
        else if (name == "blackman")
            w[i] = 0.42f - 0.5f * std::cos(2.0f * kPi * t)
                   + 0.08f * std::cos(4.0f * kPi * t);
        else if (name == "bartlett")
            w[i] = 1.0f - std::abs((i - 0.5f * (n - 1)) /
                                   (0.5f * (n - 1) + 1e-30f));
        else if (name == "none" || name == "rect" ||
                 name == "rectangular" || name == "boxcar")
            w[i] = 1.0f;
        else { *ok = false; return {}; }
    }
    return w;
}

/// Jacobi eigenvalue solver for symmetric d×d (row-major). Returns
/// eigenvalues (descending) and eigenvectors as rows.
inline void jacobiEig(std::vector<float> A, uint32_t d,
               std::vector<float>& evals,
               std::vector<std::vector<float>>& evecs) {
    evecs.assign(d, std::vector<float>(d, 0.0f));
    for (uint32_t i = 0; i < d; ++i) evecs[i][i] = 1.0f;
    for (int sweep = 0; sweep < 100; ++sweep) {
        float off = 0.0f;
        for (uint32_t p = 0; p < d; ++p)
            for (uint32_t q = p + 1; q < d; ++q)
                off += A[p * d + q] * A[p * d + q];
        if (off < 1e-20f) break;
        for (uint32_t p = 0; p < d; ++p) {
            for (uint32_t q = p + 1; q < d; ++q) {
                float app = A[p * d + p], aqq = A[q * d + q],
                      apq = A[p * d + q];
                if (std::abs(apq) < 1e-30f) continue;
                float phi = 0.5f * std::atan2(2.0f * apq, aqq - app);
                float c = std::cos(phi), s = std::sin(phi);
                for (uint32_t k = 0; k < d; ++k) {
                    float akp = A[k * d + p], akq = A[k * d + q];
                    A[k * d + p] = c * akp - s * akq;
                    A[k * d + q] = s * akp + c * akq;
                }
                for (uint32_t k = 0; k < d; ++k) {
                    float apk = A[p * d + k], aqk = A[q * d + k];
                    A[p * d + k] = c * apk - s * aqk;
                    A[q * d + k] = s * apk + c * aqk;
                }
                for (uint32_t k = 0; k < d; ++k) {
                    float vkp = evecs[k][p], vkq = evecs[k][q];
                    evecs[k][p] = c * vkp - s * vkq;
                    evecs[k][q] = s * vkp + c * vkq;
                }
            }
        }
    }
    evals.resize(d);
    for (uint32_t i = 0; i < d; ++i) evals[i] = A[i * d + i];
    // Sort descending (evecs are column eigenvectors → transpose).
    std::vector<uint32_t> ord(d);
    std::iota(ord.begin(), ord.end(), 0u);
    std::ranges::sort(ord, [&](uint32_t a, uint32_t b) {
        return evals[a] > evals[b];
    });
    std::vector<float> se(d);
    std::vector<std::vector<float>> sv(d, std::vector<float>(d));
    for (uint32_t i = 0; i < d; ++i) {
        se[i] = evals[ord[i]];
        for (uint32_t j = 0; j < d; ++j) sv[i][j] = evecs[j][ord[i]];
    }
    evals = se; evecs = sv;
}

/// Cholesky factorization of symmetric positive-definite d×d → lower
/// triangular L (row-major, zeros above diagonal). Adds jitter when
/// the matrix is (nearly) singular, like scipy's linCholesky fallback.
inline std::vector<float> cholesky(std::vector<float> A, uint32_t d) {
    std::vector<float> L(d * d, 0.0f);
    for (int attempt = 0; attempt < 8; ++attempt) {
        bool ok = true;
        for (uint32_t i = 0; i < d && ok; ++i) {
            for (uint32_t j = 0; j <= i; ++j) {
                float s = A[i * d + j];
                for (uint32_t k = 0; k < j; ++k)
                    s -= L[i * d + k] * L[j * d + k];
                if (i == j) {
                    if (s <= 0.0f) { ok = false; break; }
                    L[i * d + i] = std::sqrt(s);
                } else {
                    L[i * d + j] = s / L[j * d + j];
                }
            }
        }
        if (ok) return L;
        // Jitter the diagonal and retry.
        float eps = 1e-6f;
        for (uint32_t i = 0; i < d; ++i)
            eps = std::max(eps, 1e-6f * std::abs(A[i * d + i]));
        for (uint32_t i = 0; i < d; ++i) A[i * d + i] += eps;
    }
    // Fall back to diagonal.
    std::ranges::fill(L, 0.0f);
    for (uint32_t i = 0; i < d; ++i)
        L[i * d + i] = std::sqrt(std::max(A[i * d + i], 1e-8f));
    return L;
}

/// Invert lower-triangular L → returns L⁻¹ (d×d row-major).
inline std::vector<float> invLower(const std::vector<float>& L, uint32_t d) {
    std::vector<float> inv(d * d, 0.0f);
    for (uint32_t i = 0; i < d; ++i) {
        inv[i * d + i] = 1.0f / L[i * d + i];
        for (uint32_t j = i + 1; j < d; ++j) {
            float s = 0.0f;
            for (uint32_t k = i; k < j; ++k)
                s += L[j * d + k] * inv[k * d + i];
            inv[j * d + i] = -s / L[j * d + j];
        }
    }
    return inv;
}

} // namespace volcano::plot::mlab

/// @file MlabPcaKde.cpp — matplotlib.mlab numerical helpers.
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

Pca pca(std::span<const float> a, uint32_t numVars) {
    const uint32_t d = numVars;
    const uint32_t n = d > 0 ? uint32_t(a.size() / d) : 0;
    if (n == 0 || d == 0)
        throw std::invalid_argument("pca: empty data");
    Pca p;
    p.mu.assign(d, 0.0f);
    for (uint32_t i = 0; i < n; ++i)
        for (uint32_t j = 0; j < d; ++j) p.mu[j] += a[i * d + j];
    for (auto& m : p.mu) m /= float(n);
    // Centered data.
    std::vector<float> c(n * d);
    for (uint32_t i = 0; i < n; ++i)
        for (uint32_t j = 0; j < d; ++j)
            c[i * d + j] = a[i * d + j] - p.mu[j];
    p.sigma.assign(d, 0.0f);
    for (uint32_t i = 0; i < n; ++i)
        for (uint32_t j = 0; j < d; ++j)
            p.sigma[j] += c[i * d + j] * c[i * d + j];
    for (auto& s : p.sigma) s = std::sqrt(s / float(n));
    // Covariance = CᵀC/(n-1) → Jacobi eigendecomposition.
    std::vector<float> cov(d * d, 0.0f);
    for (uint32_t i = 0; i < n; ++i)
        for (uint32_t j = 0; j < d; ++j)
            for (uint32_t k = 0; k <= j; ++k) {
                cov[j * d + k] += c[i * d + j] * c[i * d + k];
            }
    for (uint32_t j = 0; j < d; ++j)
        for (uint32_t k = 0; k <= j; ++k) {
            cov[j * d + k] /= float(n - 1);
            cov[k * d + j] = cov[j * d + k];
        }
    jacobiEig(cov, d, p.evals, p.evecs);
    float total = std::accumulate(p.evals.begin(), p.evals.end(), 0.0f);
    if (total <= 0) total = 1.0f;
    p.fracs.resize(d);
    for (uint32_t i = 0; i < d; ++i) p.fracs[i] = p.evals[i] / total;
    return p;
}

std::vector<float> Pca::project(std::span<const float> a) const {
    uint32_t d = uint32_t(mu.size());
    uint32_t n = uint32_t(a.size() / d);
    std::vector<float> out(size_t(n) * d, 0.0f);
    for (uint32_t i = 0; i < n; ++i)
        for (uint32_t c = 0; c < d; ++c) {
            float acc = 0.0f;
            for (uint32_t j = 0; j < d; ++j)
                acc += (a[i * d + j] - mu[j]) * evecs[c][j];
            out[i * d + c] = acc;
        }
    return out;
}

// ── GaussianKDE (scipy gaussian_kde semantics) ───────────────────────

GaussianKde::GaussianKde(std::vector<float> dataset, uint32_t dims,
                         std::vector<float> weights)
    : data_(std::move(dataset)), weights_(std::move(weights)),
      dims_(dims) {
    n_ = dims_ > 0 ? uint32_t(data_.size() / dims_) : 0;
    if (weights_.empty()) weights_.assign(n_, 1.0f);
    scottsFactor();
}

void GaussianKde::scottsFactor() {
    factor_ = std::pow(float(n_), -1.0f / (float(dims_) + 4.0f));
    computeCovariance();
}

void GaussianKde::silvermanFactor() {
    factor_ = std::pow(float(n_) * (float(dims_) + 2.0f) / 4.0f,
                       -1.0f / (float(dims_) + 4.0f));
    computeCovariance();
}

void GaussianKde::setBandwidth(float factor) {
    factor_ = factor;
    computeCovariance();
}

void GaussianKde::computeCovariance() {
    // Weighted covariance of the dataset (dims-major stats).
    const uint32_t d = dims_, n = n_;
    std::vector<float> mean(d, 0.0f);
    float wsum = 0.0f;
    for (uint32_t i = 0; i < n; ++i) wsum += weights_[i];
    if (wsum <= 0) wsum = 1.0f;
    for (uint32_t i = 0; i < n; ++i)
        for (uint32_t j = 0; j < d; ++j)
            mean[j] += weights_[i] * data_[i * d + j];
    for (auto& m : mean) m /= wsum;
    std::vector<float> cov(d * d, 0.0f);
    for (uint32_t i = 0; i < n; ++i)
        for (uint32_t j = 0; j < d; ++j) {
            float dj = data_[i * d + j] - mean[j];
            for (uint32_t k = 0; k <= j; ++k)
                cov[j * d + k] += weights_[i] * dj *
                                  (data_[i * d + k] - mean[k]);
        }
    // Weighted sample covariance (ddof=1 like scipy).
    float wsq = 0.0f;
    for (float w : weights_) wsq += w * w;
    float norm = wsum - wsq / wsum;
    if (norm <= 0) norm = 1.0f;
    float f2 = factor_ * factor_;
    for (uint32_t j = 0; j < d; ++j)
        for (uint32_t k = 0; k <= j; ++k) {
            cov[j * d + k] = cov[j * d + k] / norm * f2;
            cov[k * d + j] = cov[j * d + k];
        }
    cov_ = cov;
    auto L = cholesky(cov, d);
    auto Linv = invLower(L, d);
    // covInv = (L⁻¹)ᵀ L⁻¹
    covInv_.assign(d * d, 0.0f);
    for (uint32_t j = 0; j < d; ++j)
        for (uint32_t k = 0; k < d; ++k)
            for (uint32_t i = std::max(j, k); i < d; ++i)
                covInv_[j * d + k] += Linv[i * d + j] * Linv[i * d + k];
    // det(cov) = prod(diag L)²
    float det = 1.0f;
    for (uint32_t i = 0; i < d; ++i) det *= L[i * d + i];
    det *= det;
    normConst_ = std::sqrt(std::pow(2.0f * kPi, float(d)) * det);
    if (normConst_ <= 0) normConst_ = 1.0f;
}

std::vector<float> GaussianKde::evaluate(
    std::span<const float> points, uint32_t numPoints) const {
    const uint32_t d = dims_, n = n_;
    std::vector<float> out(numPoints, 0.0f);
    for (uint32_t p = 0; p < numPoints; ++p) {
        double acc = 0.0;
        for (uint32_t i = 0; i < n; ++i) {
            // d² = (x-μ)ᵀ Σ⁻¹ (x-μ)
            double d2 = 0.0;
            for (uint32_t j = 0; j < d; ++j) {
                double acc2 = 0.0;
                for (uint32_t k = 0; k < d; ++k)
                    acc2 += covInv_[j * d + k] *
                            (points[p * d + k] - data_[i * d + k]);
                d2 += (points[p * d + j] - data_[i * d + j]) * acc2;
            }
            acc += weights_[i] * std::exp(-0.5 * d2);
        }
        float wsum = 0.0f;
        for (float w : weights_) wsum += w;
        out[p] = float(acc / (normConst_ * (wsum > 0 ? wsum : 1.0f)));
    }
    return out;
}

std::vector<float> GaussianKde::resample(uint32_t size,
                                       uint64_t seed) const {
    // mpl/scipy resample: cumulative-weight indexing + Gaussian noise.
    std::mt19937_64 rng(seed);
    std::vector<float> cumw(n_);
    float acc = 0.0f;
    for (uint32_t i = 0; i < n_; ++i) {
        acc += weights_[i];
        cumw[i] = acc;
    }
    if (acc <= 0) acc = 1.0f;
    for (auto& c : cumw) c /= acc;
    auto L = cholesky(cov_, dims_);
    std::normal_distribution<float> gauss(0.0f, 1.0f);
    std::uniform_real_distribution<float> uni(0.0f, 1.0f);
    std::vector<float> out(size_t(size) * dims_);
    for (uint32_t s = 0; s < size; ++s) {
        float u = uni(rng);
        uint32_t idx = uint32_t(
            std::lower_bound(cumw.begin(), cumw.end(), u) -
            cumw.begin());
        if (idx >= n_) idx = n_ - 1;
        std::vector<float> z(dims_);
        for (auto& v : z) v = gauss(rng);
        for (uint32_t j = 0; j < dims_; ++j) {
            float nz = 0.0f;
            for (uint32_t k = 0; k <= j; ++k)
                nz += L[j * dims_ + k] * z[k];
            out[s * dims_ + j] = data_[idx * dims_ + j] + nz;
        }
    }
    return out;
}
} // namespace volcano::plot::mlab

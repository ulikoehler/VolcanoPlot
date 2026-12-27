// src/compute/CpuOps.cpp — CPU reference implementations for the
// compute ops. These are the parity targets for the GLSL kernels and
// the fallback path when the GPU is unavailable or policy says Cpu.
#include <volcano/compute/Ops.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>

namespace volcano::compute::cpu {

namespace {

constexpr double kInf = std::numeric_limits<double>::infinity();

inline bool valid(double v) { return !std::isnan(v); }

/// numpy 'reflect' boundary: period 2n-2, edge value not repeated.
inline size_t reflectIdx(int64_t i, size_t n) {
    if (n <= 1) return 0;
    int64_t period = int64_t(2 * n - 2);
    int64_t r = i % period;
    if (r < 0) r += period;
    if (r >= int64_t(n)) r = period - r;
    return size_t(r);
}

} // namespace

void median5(std::span<const float> in, std::span<float> out) {
    const size_t n = in.size();
    for (size_t i = 0; i < n; ++i) {
        float v[5];
        uint32_t nNan = 0;
        for (int k = 0; k < 5; ++k) {
            float x = in[reflectIdx(int64_t(i) + k - 2, n)];
            if (std::isnan(x)) { ++nNan; x = std::numeric_limits<float>::infinity(); }
            v[k] = x;
        }
        if (nNan >= 3) { out[i] = std::numeric_limits<float>::quiet_NaN(); continue; }
        // 3rd order statistic = median under NaN-last ordering.
        std::array<float, 5> s = {v[0], v[1], v[2], v[3], v[4]};
        std::sort(s.begin(), s.end());
        out[i] = s[2];
    }
}

void rangeOp(std::span<const float> in, std::span<float> out,
             float lo, float hi, RangeMode mode) {
    for (size_t i = 0; i < in.size(); ++i) {
        float v = in[i];
        if (std::isnan(v)) { out[i] = v; continue; }
        if (mode == RangeMode::Blank)
            out[i] = (v < lo || v > hi)
                ? std::numeric_limits<float>::quiet_NaN() : v;
        else
            out[i] = std::clamp(v, lo, hi);
    }
}

ReduceResult reduce(std::span<const float> in) {
    ReduceResult r;
    r.min = kInf; r.max = -kInf;
    for (float v : in) {
        if (!std::isnan(v)) {
            ++r.count; r.sum += v;
            r.min = std::min(r.min, double(v));
            r.max = std::max(r.max, double(v));
        }
    }
    return r;
}

ReduceResult reduce(std::span<const double> in) {
    ReduceResult r;
    r.min = kInf; r.max = -kInf;
    for (double v : in) {
        if (valid(v)) {
            ++r.count; r.sum += v;
            r.min = std::min(r.min, v);
            r.max = std::max(r.max, v);
        }
    }
    return r;
}

void scanU32(std::span<const uint32_t> in, std::span<uint32_t> out) {
    uint32_t acc = 0;
    for (size_t i = 0; i < in.size(); ++i) {
        acc += in[i];
        out[i] = acc;
    }
}

void scanF64(std::span<const double> in, std::span<double> out) {
    double acc = 0.0;
    for (size_t i = 0; i < in.size(); ++i) {
        acc += in[i];
        out[i] = acc;
    }
}

uint32_t compactOffsets(std::span<const uint32_t> mask,
                        std::span<uint32_t> offsets) {
    uint32_t acc = 0;
    const size_t n = mask.size();
    for (size_t i = 0; i < n; ++i) {
        offsets[i] = acc;
        if (mask[i] != 0) ++acc;
    }
    offsets[n] = acc;
    return acc;
}

void compactApply(std::span<const float> in, std::span<float> out,
                  std::span<const uint32_t> mask,
                  std::span<const uint32_t> offsets) {
    for (size_t i = 0; i < in.size(); ++i)
        if (mask[i] != 0) out[offsets[i]] = in[i];
}

void compactApply(std::span<const double> in, std::span<double> out,
                  std::span<const uint32_t> mask,
                  std::span<const uint32_t> offsets) {
    for (size_t i = 0; i < in.size(); ++i)
        if (mask[i] != 0) out[offsets[i]] = in[i];
}

void searchSorted(std::span<const double> xs, std::span<const double> qs,
                  uint32_t side, std::span<int32_t> outIdx) {
    const size_t n = xs.size();
    for (size_t g = 0; g < qs.size(); ++g) {
        double q = qs[g];
        size_t lo = 0, hi = n;
        while (lo < hi) {
            size_t mid = (lo + hi) / 2;
            bool take = (side == 0) ? (xs[mid] >= q) : (xs[mid] > q);
            if (take) hi = mid; else lo = mid + 1;
        }
        outIdx[g] = int32_t(lo);
    }
}

void nearest(std::span<const double> xs, std::span<const double> qs,
             std::span<int32_t> outIdx) {
    const size_t n = xs.size();
    for (size_t g = 0; g < qs.size(); ++g) {
        if (n == 0) { outIdx[g] = -1; continue; }
        double q = qs[g];
        // lower_bound: first idx with xs[idx] >= q
        size_t lo = 0, hi = n;
        while (lo < hi) {
            size_t mid = (lo + hi) / 2;
            if (xs[mid] >= q) hi = mid; else lo = mid + 1;
        }
        int best = -1;
        double bestD = 0.0;
        for (int k = -1; k <= 0; ++k) {
            int64_t c = int64_t(lo) + k;
            if (c < 0 || c >= int64_t(n)) continue;
            double d = std::fabs(xs[size_t(c)] - q);
            // exact tie → even index
            if (best < 0 || d < bestD ||
                (d == bestD && (c & 1) == 0 && (best & 1) != 0)) {
                best = int(c); bestD = d;
            }
        }
        outIdx[g] = best;
    }
}

namespace {

/// Order-preserving u64 key for an f64 — identical transform to the
/// GLSL f64ToOrderU64 kernel (NaN sorts last).
inline uint64_t orderKey(double d) {
    uint64_t u;
    std::memcpy(&u, &d, 8);
    return (u >> 63) ? ~u : (u | 0x8000000000000000ull);
}

} // namespace

void sortF64Pairs(std::span<double> keys, std::span<uint32_t> payloads) {
    const size_t n = payloads.size();
    std::vector<uint32_t> idx(n);
    for (uint32_t i = 0; i < n; ++i) idx[i] = i;
    std::sort(idx.begin(), idx.end(), [&](uint32_t a, uint32_t b) {
        uint64_t ka = orderKey(keys[a]), kb = orderKey(keys[b]);
        return ka < kb || (ka == kb && a < b);
    });
    std::vector<double> sk(n);
    std::vector<uint32_t> sp(n);
    for (size_t i = 0; i < n; ++i) {
        sk[i] = keys[idx[i]];
        sp[i] = payloads[idx[i]];
    }
    for (size_t i = 0; i < n; ++i) { keys[i] = sk[i]; payloads[i] = sp[i]; }
}

void dedupKeepLast(std::span<const double> keys,
                   std::span<const uint32_t> payloads,
                   std::span<uint32_t> keepMask) {
    const size_t n = keys.size();
    for (size_t i = 0; i < n; ++i) keepMask[i] = 0;
    size_t i = 0;
    while (i < n) {
        size_t j = i + 1;
        uint32_t bestPay = payloads[i];
        size_t bestIdx = i;
        while (j < n && keys[j] == keys[i]) {
            if (payloads[j] > bestPay) { bestPay = payloads[j]; bestIdx = j; }
            ++j;
        }
        keepMask[bestIdx] = 1;
        i = j;
    }
}

// ── batched LM curve fit (CPU reference) ──────────────────────────

namespace {

double lmShape(double t, double T, double tau, double beta) {
    tau = std::max(tau, 1e-9);
    beta = std::max(beta, 1e-9);
    double end = std::exp(-std::pow(T / tau, beta));
    return (std::exp(-std::pow(t / tau, beta)) - end) / (1.0 - end + 1e-12);
}

double lmBiexp(double t, double T, double tf, double tg) {
    tf = std::max(tf, 1e-9);
    double ts = tf + std::max(tg, 1e-9);
    double tr = std::exp(-t / tf) - std::exp(-t / ts);
    double tre = std::exp(-T / tf) - std::exp(-T / ts);
    return tr - (t / std::max(T, 1e-9)) * tre;
}

double lmRing(double t, double T, double tr) {
    tr = std::max(tr, 1e-9);
    return std::exp(-t / tr) *
           std::sin(6.283185307179586 * t / std::max(T, 1e-9));
}

double lmPredict(uint32_t m, double t, double T, double y0, double yend,
                 const double* p) {
    if (m <= 2) {
        double base = yend + (y0 - yend) * lmShape(t, T, p[0], p[1]);
        if (m == 1) return base + p[2] * lmBiexp(t, T, p[3], p[4]);
        if (m == 2) return base + p[2] * lmRing(t, T, p[3]);
        return base;
    }
    if (m == 3) return p[0] + p[1] * std::exp(-t / std::max(p[2], 1e-12));
    if (m == 4) return p[0] + p[1] * std::exp(-t / std::max(p[2], 1e-12))
                      + p[3] * std::exp(-t / std::max(p[4], 1e-12));
    if (m == 5) {
        double tau = std::max(p[2], 1e-12);
        double beta = std::max(p[3], 1e-12);
        return p[0] + p[1] * (1.0 - std::exp(
            -std::pow(std::max(t, 0.0) / tau, beta)));
    }
    if (m == 6) {
        double s = (t - p[2]) / std::max(p[3], 1e-12);
        return p[0] + p[1] * std::exp(-0.5 * s * s);
    }
    if (m == 7) return p[0] + p[1] * t;
    return std::numeric_limits<double>::quiet_NaN();
}

uint32_t lmPcount(uint32_t m) {
    switch (m) {
        case 0: case 7: return 2;
        case 3:        return 3;
        case 1: case 4: return 5;
        case 2: case 5: case 6: return 4;
        default:       return 0;
    }
}

// Solve (A + lambda*diag(A)) d = -g for the leading PxP SPD system.
// A/g are length-5 arrays (upper-tri packed not needed here — full).
bool lmSolve(std::array<std::array<double, 5>, 5>& A,
             const std::array<double, 5>& g, double lambda,
             uint32_t P, std::array<double, 5>& delta) {
    double L[5][5]{};
    for (uint32_t i = 0; i < 5; ++i)
        for (uint32_t j = 0; j <= i; ++j) {
            double a = (i < P && j < P) ? A[i][j]
                       : (i == j && i >= P ? 1.0 : 0.0);
            if (i == j) {
                double d = (i < P) ? std::max(a, 1e-12) : 1.0;
                a += lambda * d;
            }
            L[i][j] = a;
        }
    for (uint32_t i = 0; i < 5; ++i)
        for (uint32_t j = 0; j < i; ++j)
            L[j][i] = L[i][j];
    for (uint32_t i = 0; i < 5; ++i) {
        for (uint32_t j = 0; j <= i; ++j) {
            double s = L[i][j];
            for (uint32_t k = 0; k < j; ++k) s -= L[i][k] * L[j][k];
            if (i == j) {
                if (!(s > 0)) return false;
                L[i][i] = std::sqrt(s);
            } else {
                L[i][j] = s / L[j][j];
            }
        }
    }
    double y[5];
    for (uint32_t i = 0; i < 5; ++i) {
        double s = -(i < P ? g[i] : 0.0);
        for (uint32_t k = 0; k < i; ++k) s -= L[i][k] * y[k];
        y[i] = s / L[i][i];
    }
    for (int i = 4; i >= 0; --i) {
        double s = y[i];
        for (uint32_t k = uint32_t(i) + 1; k < 5; ++k)
            s -= L[k][i] * delta[k];
        delta[i] = s / L[i][i];
    }
    return true;
}

} // namespace

void lmFit(const LmFitInput& in, std::span<double> paramsOut,
           std::span<double> costOut) {
    const uint32_t nc = uint32_t(in.model.size());
    if (in.ptOff.size() < size_t(nc) + 1 || paramsOut.size() < size_t(nc) * 5 ||
        costOut.size() < nc)
        return;
    for (uint32_t c = 0; c < nc; ++c) {
        const uint32_t b = in.ptOff[c], e = in.ptOff[c + 1];
        const uint32_t m = in.model[c];
        const uint32_t P = lmPcount(m);
        const double T = in.xs[e - 1];
        const double y0 = in.ys[b], yend = in.ys[e - 1];
        std::array<double, 5> p{}, lo{}, hi{}, pt{};
        for (uint32_t j = 0; j < 5; ++j) {
            p[j] = in.p0[c * 5 + j];
            lo[j] = in.lo[c * 5 + j];
            hi[j] = in.hi[c * 5 + j];
        }
        double slam = 1e-3, cost = 1e300;
        for (uint32_t it = 0; it < in.maxIter; ++it) {
            std::array<std::array<double, 5>, 5> A{};
            std::array<double, 5> g{};
            for (uint32_t i = b; i < e; ++i) {
                double sw = std::sqrt(in.ws[i]);
                double f0 = lmPredict(m, in.xs[i], T, y0, yend, p.data());
                double r = sw * (f0 - in.ys[i]);
                double Jv[5];
                for (uint32_t j = 0; j < P; ++j) {
                    double h = 1e-5 * std::max(std::fabs(p[j]), 1e-2);
                    double pj = p[j];
                    p[j] = pj + h;
                    double fp = lmPredict(m, in.xs[i], T, y0, yend,
                                          p.data());
                    p[j] = pj - h;
                    double fm = lmPredict(m, in.xs[i], T, y0, yend,
                                          p.data());
                    p[j] = pj;
                    Jv[j] = sw * (fp - fm) / (2 * h);
                }
                for (uint32_t j = 0; j < P; ++j) {
                    g[j] += Jv[j] * r;
                    for (uint32_t k = j; k < P; ++k)
                        A[j][k] += Jv[j] * Jv[k];
                }
            }
            for (uint32_t j = 0; j < P; ++j)
                for (uint32_t k = 0; k < j; ++k) A[j][k] = A[k][j];
            std::array<double, 5> delta{};
            bool solved = false;
            for (uint32_t att = 0; att < 6 && !solved; ++att) {
                solved = lmSolve(A, g, slam, P, delta);
                if (!solved) slam *= 10;
            }
            if (!solved) { slam *= 10; delta.fill(0); }
            for (uint32_t j = 0; j < 5; ++j)
                pt[j] = std::min(std::max(p[j] + delta[j], lo[j]), hi[j]);
            double ct = 0;
            for (uint32_t i = b; i < e; ++i) {
                double f = lmPredict(m, in.xs[i], T, y0, yend, pt.data());
                double r = in.ws[i] > 0 ? std::sqrt(in.ws[i]) * (f - in.ys[i])
                                        : 0.0;
                ct += r * r;
            }
            if (ct < cost && !std::isnan(ct)) {
                p = pt;
                slam = std::max(slam * 0.3, 1e-9);
                cost = ct;
            } else {
                slam = std::min(slam * 5, 1e12);
                if (slam >= 1e12) break;
            }
        }
        // Final cost at the accepted params (cost var holds it).
        for (uint32_t j = 0; j < 5; ++j) paramsOut[c * 5 + j] = p[j];
        costOut[c] = cost;
    }
}

void bucketStats(std::span<const double> xs,
                 std::span<const double> vals,
                 std::span<const double> edges,
                 std::span<BucketStats> statsOut) {
    const size_t m = statsOut.size();
    for (size_t b = 0; b < m; ++b) {
        statsOut[b] = {};
        statsOut[b].min = kInf;
        statsOut[b].max = -kInf;
    }
    if (m == 0) return;
    const double lo = edges.front(), hi = edges.back();
    for (size_t i = 0; i < xs.size(); ++i) {
        const double x = xs[i], v = vals[i];
        if (!valid(x) || !valid(v) || x < lo || x >= hi) continue;
        // bucket = upper_bound(edges, x) - 1
        size_t b = std::upper_bound(edges.begin(), edges.end(), x)
                       - edges.begin() - 1;
        if (b >= m) continue;
        BucketStats& s = statsOut[b];
        ++s.count;
        s.sum += v;
        s.min = std::min(s.min, v);
        s.max = std::max(s.max, v);
    }
}

} // namespace volcano::compute::cpu

namespace volcano::compute {

uint64_t crc64(std::span<const std::byte> data, uint64_t crc) {
    // CRC-64/XZ: reflected, poly 0xC96C5795D7870F42, init/xorout all-ones.
    static const auto table = [] {
        std::array<uint64_t, 256> t{};
        for (uint64_t i = 0; i < 256; ++i) {
            uint64_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? (c >> 1) ^ 0xC96C5795D7870F42ull : (c >> 1);
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (std::byte b : data)
        crc = table[(crc ^ uint64_t(std::to_integer<uint8_t>(b))) & 0xff]
              ^ (crc >> 8);
    return ~crc;
}

} // namespace volcano::compute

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

// volcano/plot/TicksLog.cpp — log-scale locator implementations
#include "volcano/plot/Ticks.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <format>
#include <numeric>
#include <set>

namespace volcano::plot {

namespace {

/// matplotlib ticker._decade_less_equal / _decade_greater_equal: the
/// power of `base` just below/above x (inclusive).
double decadeLE(double x, double b);
double decadeGE(double x, double b);
double decadeLE(double x, double b) {
    if (x == 0.0) return 0.0;
    if (x < 0.0) return -decadeGE(-x, b);
    return std::pow(b, std::floor(std::log(x) / std::log(b)));
}
double decadeGE(double x, double b) {
    if (x == 0.0) return 0.0;
    if (x < 0.0) return -decadeLE(-x, b);
    return std::pow(b, std::ceil(std::log(x) / std::log(b)));
}
} // namespace

std::vector<float> LogLocator::tickValues(float vmin, float vmax) const {
    std::vector<float> out;
    float lo = std::min(vmin, vmax), hi = std::max(vmin, vmax);
    if (lo <= 0.0f) return MaxNLocator{}.tickValues(vmin, vmax);
    float lb = std::log(base_);
    int e0 = static_cast<int>(std::floor(std::log(lo) / lb));
    int e1 = static_cast<int>(std::ceil(std::log(hi) / lb));
    int stride = std::max(1, (e1 - e0 + numticks_ - 1) / numticks_);
    for (int e = e0; e <= e1; e += stride) {
        float t = std::pow(base_, static_cast<float>(e));
        if (t >= lo - 1e-9f && t <= hi * (1.0f + 1e-9f)) out.push_back(t);
    }
    return out;
}

std::vector<float> LogLocator::minorValues(float vmin, float vmax,
                                           std::span<const float> subs) const {
    std::vector<float> out;
    float lo = std::min(vmin, vmax), hi = std::max(vmin, vmax);
    if (lo <= 0.0f) return out;
    std::vector<float> s;
    if (subs.empty()) {
        for (int i = 2; i < int(base_ + 0.5f); ++i) s.push_back(float(i));
    } else {
        s.assign(subs.begin(), subs.end());
    }
    float lb = std::log(base_);
    int e0 = static_cast<int>(std::floor(std::log(lo) / lb));
    int e1 = static_cast<int>(std::ceil(std::log(hi) / lb));
    for (int e = e0; e <= e1; ++e) {
        float decade = std::pow(base_, static_cast<float>(e));
        for (float m : s) {
            float t = m * decade;
            if (t >= lo && t <= hi) out.push_back(t);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::pair<float, float> LogLocator::viewLimits(float vmin, float vmax,
                                               bool roundNumbers) const {
    // mpl LogLocator.view_limits: nonsingular, then (round_numbers)
    // _decade_less_equal/_decade_greater_equal.
    if (vmax < vmin) std::swap(vmin, vmax);
    if (!roundNumbers) return {vmin, vmax};
    if (!std::isfinite(vmin) || !std::isfinite(vmax)) return {1.0f, 10.0f};
    // mpl falls back to the axis minpos for nonpositive bounds; the
    // padded range can dip to <=0 when data hugs a decade edge.
    double lo = double(vmin), hi = double(vmax);
    if (!(lo > 0.0)) lo = hi > 0.0 ? decadeLE(hi, base_) * 1e-3
                                   : 1.0;
    if (!(hi > 0.0)) hi = 10.0;
    return {float(decadeLE(lo, base_)), float(decadeGE(hi, base_))};
}

std::vector<float> SymmetricalLogLocator::tickValues(float vmin,
                                                   float vmax) const {
    // matplotlib SymmetricalLogLocator.tick_values: the domain splits
    // into a) decades below -linthresh, b) the linear segment (labelled
    // only at 0), and c) decades above linthresh.
    const float t = linthresh_;
    if (vmax < vmin) std::swap(vmin, vmax);

    // "simple" mode: range entirely inside [-t, t] → (vmin, 0, vmax).
    if (-t <= vmin && vmin < vmax && vmax <= t)
        return {vmin, 0.0f, vmax};

    const bool hasA = (vmin < -t);
    const bool hasC = (vmax > t);
    const bool hasB = (hasA && vmax > -t) || (hasC && vmin < t);
    const float lb = std::log(base_);
    auto logRange = [&](float lo, float hi) {
        return std::pair{int(std::floor(std::log(lo) / lb)),
                         int(std::ceil(std::log(hi) / lb))};
    };
    int aLo = 0, aHi = 0, cLo = 0, cHi = 0;
    if (hasA) {
        const float aUpper = std::min(-t, vmax);  // mpl a_upper_lim
        std::tie(aLo, aHi) = logRange(std::abs(aUpper), -vmin + 1.0f);
    }
    if (hasC) std::tie(cLo, cHi) = logRange(std::max(t, vmin), vmax + 1.0f);

    int totalTicks = (aHi - aLo) + (cHi - cLo) + (hasB ? 1 : 0);
    const int stride = std::max(totalTicks / 14, 1);  // mpl numticks=15

    std::vector<float> decades;
    if (hasA)
        for (int e = aLo; e < aHi; e += stride)
            decades.push_back(-std::pow(base_, float(e)));
    if (hasB) decades.push_back(0.0f);
    if (hasC)
        for (int e = cLo; e < cHi; e += stride)
            decades.push_back(std::pow(base_, float(e)));

    std::vector<float> out;
    if (subs_.size() > 1 || subs_.empty() || subs_[0] != 1.0f) {
        for (float d : decades) {
            if (d == 0.0f) { out.push_back(d); continue; }
            for (float s : subs_) out.push_back(s * d);
        }
    } else {
        out = std::move(decades);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::pair<float, float> SymmetricalLogLocator::viewLimits(
        float vmin, float vmax, bool roundNumbers) const {
    // mpl SymmetricalLogLocator.view_limits: swap, then (round_numbers)
    // decade snap, then nonsingular.
    if (vmax < vmin) std::swap(vmin, vmax);
    if (!roundNumbers) return {vmin, vmax};
    if (!std::isfinite(vmin) || !std::isfinite(vmax))
        return {vmin, vmax};
    double lo = decadeLE(double(vmin), double(base_));
    double hi = decadeGE(double(vmax), double(base_));
    if (lo == hi) {
        // mpl: vmin == vmax → expand by one decade on each side.
        lo = decadeLE(lo / base_, base_);
        hi = decadeGE(hi * base_, base_);
    }
    return {float(lo), float(hi)};
}

std::vector<float> LogitLocator::tickValues(float vmin, float vmax) const {
    static const float kProbs[] = {0.5f, 0.9f, 0.99f, 0.999f, 0.9999f,
                                   0.1f, 0.01f, 0.001f, 0.0001f};
    std::vector<float> out;
    for (float p : kProbs)
        if (p >= vmin && p <= vmax) out.push_back(p);
    if (out.empty()) out = MaxNLocator{}.tickValues(vmin, vmax);
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<float> AutoMinorLocator::between(std::span<const float> majors,
                                             float vmin, float vmax) const {
    std::vector<float> out;
    if (majors.size() < 2) return out;
    float lo = std::min(vmin, vmax), hi = std::max(vmin, vmax);
    for (size_t i = 0; i + 1 < majors.size(); ++i) {
        float step = majors[i + 1] - majors[i];
        // matplotlib AutoMinorLocator: 5 subdivisions when the major
        // step's mantissa divides 5 (1, 2.5, 5 × 10^k), else 4.
        int nd = ndivs_ > 0 ? ndivs_ : 4;
        if (ndivs_ == 0) {
            float exp10 = std::floor(std::log10(step));
            float mant = step / std::pow(10.0f, exp10);
            if (std::abs(std::fmod(5.0f, mant)) < 1e-4f) nd = 5;
        }
        for (int k = 1; k < nd; ++k) {
            float t = majors[i] + step * k / nd;
            if (t >= lo && t <= hi) out.push_back(t);
        }
    }
    return out;
}

std::vector<float> AutoMinorLocator::tickValues(float vmin, float vmax) const {
    auto majors = MaxNLocator{}.tickValues(vmin, vmax);
    return between(majors, vmin, vmax);
}

std::vector<float> AsinhLocator::tickValues(float vmin, float vmax) const {
    // matplotlib AsinhLocator.__call__ + tick_values (mpl 3.10):
    // almost-symmetric ranges snap to exactly symmetric bounds.
    if (vmin * vmax < 0.0f &&
        std::abs(1.0 + double(vmax) / double(vmin)) < symthresh_) {
        float bound = std::max(std::abs(vmin), std::abs(vmax));
        vmin = -bound;
        vmax = bound;
    }
    const double lw = linearWidth_;
    double ymin = lw * std::asinh(double(vmin) / lw);
    double ymax = lw * std::asinh(double(vmax) / lw);
    int n = std::max(numticks_, 2);
    std::vector<double> ys;
    ys.reserve(size_t(n) + 1);
    for (int i = 0; i < n; ++i)
        ys.push_back(ymin + (ymax - ymin) * double(i) / double(n - 1));
    if (ymin * ymax < 0) {
        // Straddling zero: drop near-zero ticks and add an exact 0
        // (mpl keeps ticks whose relative deviation > 0.5/numticks).
        std::vector<double> keep;
        for (double y : ys)
            if (std::abs(y / (ymax - ymin)) > 0.5 / double(n))
                keep.push_back(y);
        keep.push_back(0.0);
        ys = std::move(keep);
    }
    std::set<double> ticks;
    for (double y : ys) {
        double x = lw * std::sinh(y / lw);
        if (base_ > 1) {
            // pows = sign(x) * base^floor(log_base|x|) — x==0 → 0.
            // Compute in double: log(10.0f) rounding can push the
            // ratio just below an integer boundary (100 → pows 10).
            const double base = base_;
            double p = x == 0.0
                           ? 0.0
                           : std::copysign(
                                 std::pow(base, std::floor(
                                                    std::log(std::abs(x)) /
                                                    std::log(base))),
                                 x);
            if (subs_.empty()) {
                ticks.insert(p);
            } else {
                for (double s : subs_) ticks.insert(p * s);
            }
        } else {
            double p = x == 0.0 ? 1.0
                                : std::pow(10.0, std::floor(
                                                     std::log10(
                                                         std::abs(x))));
            ticks.insert(p * std::round(x / p));
        }
    }
    if (ticks.size() >= 2)
        return std::vector<float>(ticks.begin(), ticks.end());
    std::vector<float> out;
    out.resize(size_t(n));
    for (int i = 0; i < n; ++i)
        out[size_t(i)] = vmin + (vmax - vmin) * float(i) / float(n - 1);
    return out;
}

} // namespace volcano::plot

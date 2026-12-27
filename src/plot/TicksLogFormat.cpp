// volcano/plot/TicksLogFormat.cpp — log/eng/percent formatter implementations
#include "volcano/plot/Ticks.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <format>
#include <numeric>
#include <set>
#include "TicksInternal.hpp"

namespace volcano::plot {

namespace {

/// Trim trailing zeros / decimal point: "1.500" → "1.5".
std::string trimZeros(std::string s) {
    if (s.find('.') == std::string::npos) return s;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}

/// Integer mantissa when v is an exact power: returns exponent or nullopt.
std::optional<int> exactPower(float v, float base) {
    if (v <= 0.0f || base <= 0.0f || base == 1.0f) return std::nullopt;
    float e = std::log(v) / std::log(base);
    float r = std::round(e);
    if (std::abs(e - r) < 1e-4f &&
        std::abs(std::pow(base, r) - v) <= std::abs(v) * 1e-4f)
        return static_cast<int>(r);
    return std::nullopt;
}

} // namespace

// ─── Log formatters ─────────────────────────────────────────────────────────

void LogFormatter::setViewInterval(float vmin, float vmax) {
    if (vmin > vmax) std::swap(vmin, vmax);
    // mpl: non-positive interval (e.g. a colorbar) labels only powers.
    if (vmin <= 0.0f) {
        sublabels_ = std::vector<int>{1};
        return;
    }
    float b = base_;
    float numdec = std::abs(std::log(vmax) / std::log(b) -
                            std::log(vmin) / std::log(b));
    if (numdec > minorThresholds.first) {
        sublabels_ = std::vector<int>{1};  // label only bases
    } else if (numdec > minorThresholds.second) {
        // mpl: geomspace(1, b, b//2 + 1) rounded — base 10 gives
        // {1, 2, 3, 4, 6, 10}.
        int n = static_cast<int>(b) / 2 + 1;
        std::vector<int> s;
        for (int i = 0; i < n; ++i)
            s.push_back(static_cast<int>(std::lround(
                std::pow(b, double(i) / (n - 1)))));
        std::ranges::sort(s);
        s.erase(std::unique(s.begin(), s.end()), s.end());
        sublabels_ = std::move(s);
    } else {
        std::vector<int> s;
        for (int i = 1; i <= static_cast<int>(b); ++i) s.push_back(i);
        sublabels_ = std::move(s);
    }
}

bool LogFormatter::passesSublabels(float v) const {
    if (v <= 0.0f) return true;  // let the subclass format it
    float fx = std::log(v) / std::log(base_);
    bool isDecade = std::abs(fx - std::round(fx)) < 1e-6f;
    float e = isDecade ? std::round(fx) : std::floor(fx);
    int coeff = static_cast<int>(
        std::lround(std::pow(base_, double(fx - e))));
    if (labelOnlyBase && !isDecade) return false;
    if (sublabels_ &&
        std::ranges::find(*sublabels_, coeff) == sublabels_->end())
        return false;
    return true;
}

std::string LogFormatter::format(float v, int) const {
    if (!passesSublabels(v)) return {};
    if (auto e = exactPower(v, base_))
        return std::format("${:g}^{{{}}}$", base_, *e);
    return gFormat(v);
}

std::string LogFormatterExponent::format(float v, int) const {
    if (v <= 0.0f) return gFormat(v);
    if (!passesSublabels(v)) return {};
    int e = static_cast<int>(std::round(std::log(v) / std::log(base_)));
    return std::format("${:g}^{{{}}}$", base_, e);
}

std::string LogFormatterMathtext::format(float v, int) const {
    if (v == 0.0f) return gFormat(v);
    // mpl LogFormatter.format_data handles negatives via log|x|: a
    // negative decade formats as "-b^{e}" (e.g. -1 → -10^{0}).
    float fx = std::log(std::abs(v)) / std::log(base_);
    if (v < 0.0f &&
        std::abs(fx - std::round(fx)) < 1e-6f)
        return std::format("$-{:g}^{{{}}}$", base_,
                           int(std::round(fx)));
    if (v < 0.0f || !passesSublabels(v)) return {};
    int e = static_cast<int>(std::round(fx));
    return std::format("${:g}^{{{}}}$", base_, e);
}

std::string LogFormatterSciNotation::format(float v, int) const {
    if (v == 0.0f) return gFormat(v);
    float fx = std::log(std::abs(v)) / std::log(base_);
    if (v < 0.0f &&
        std::abs(fx - std::round(fx)) < 1e-6f)
        return std::format("$-{:g}^{{{}}}$", base_,
                           int(std::round(fx)));
    if (v < 0.0f || !passesSublabels(v)) return {};
    int e = static_cast<int>(std::floor(fx));
    float m = v / std::pow(base_, static_cast<float>(e));
    if (std::abs(m - std::round(m)) < 1e-4f)
        return std::format("${}\\times{:g}^{{{}}}$", int(std::round(m)),
                           base_, e);
    return std::format("${:.3g}\\times{:g}^{{{}}}$", m, base_, e);
}

std::string LogitFormatter::format(float v, int) const {
    if (v <= 0.0f || v >= 1.0f) return {};
    if (v >= 0.01f && v <= 0.99f) {
        return trimZeros(std::format("{:.2f}", v));
    }
    return gFormat(v);
}

std::string EngFormatter::format(float v, int) const {
    // mpl EngFormatter.format_data: places=None → "%g" mantissa,
    // else "%.{places}f"; mantissas rounding up to 1000 roll over to
    // the next prefix.
    static const char* kPrefix[] = {"y","z","a","f","p","n","µ","m","",
                                    "k","M","G","T","P","E","Z","Y"};
    double value = snapF64(v);
    // mpl: pow10=0 for value 0, but the mantissa still goes through
    // the fmt string ('0.00' for places=2, '0' for 'g').
    int pow10 = value != 0.0
        ? int(std::floor(std::log10(std::abs(value)) / 3.0) * 3) : 0;
    pow10 = std::clamp(pow10, -24, 24);
    double mant = value / std::pow(10.0, pow10);
    char buf[64];
    auto fmtMant = [&](double m) {
        if (places_ < 0) return gFormat(float(m));
        std::snprintf(buf, sizeof(buf), "%.*f", places_, m);
        return std::string(buf);
    };
    // mpl: if the formatted mantissa rounds up to 1000, bump a decade.
    if (std::abs(std::atof(fmtMant(mant).c_str())) >= 1000.0 &&
        pow10 < 24) {
        mant /= 1000.0;
        pow10 += 3;
    }
    std::string s = fmtMant(mant);
    const char* pfx = kPrefix[pow10 / 3 + 8];
    if (*pfx == '\0' && unit_.empty()) return s;
    return std::format("{}{}{}{}", s, sep_, pfx, unit_);
}

std::string PercentFormatter::format(float v, int) const {
    // mpl PercentFormatter: pct = x*100/xmax; decimals=None →
    // clamp(ceil(2 - log10(2*scaled_range)), 0, 5) where scaled_range
    // is the display range in percent units.
    double pct = snapF64(v) * 100.0 / xmax_;
    int dec;
    if (decimals_ >= 0) {
        dec = decimals_;
    } else {
        double scaledRange = std::abs(double(vmax_) - vmin_) * 100.0 /
                             xmax_;
        // f32 view bounds perturb the log by ~1e-7; mpl computes in
        // f64 and lands on exact integers at decade boundaries, so
        // shave a small epsilon off before ceil.
        dec = scaledRange <= 0
                  ? 0
                  : std::clamp(int(std::ceil(
                                   2.0 - std::log10(2.0 * scaledRange) -
                                   1e-6)),
                               0, 5);
    }
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", dec, pct);
    return std::format("{}{}", buf, symbol_);
}

} // namespace volcano::plot

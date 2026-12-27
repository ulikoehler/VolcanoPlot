// volcano/plot/Ticks.cpp — locator/formatter implementations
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

/// matplotlib ticker.scale_range: a decade scale for the step staircase
/// and, when ticks cluster far from zero, a large constant offset that
/// is subtracted before locating ticks (precision fixup).
std::pair<double, double> scaleRange(double vmin, double vmax, double n) {
    double dv = std::abs(vmax - vmin);
    if (!(dv > 0)) dv = 1;  // mpl nonsingular guarantees dv > 0 upstream
    double meanv = (vmax + vmin) / 2.0;
    double offset = std::abs(meanv) / dv < 100.0
        ? 0.0
        : std::copysign(
              std::pow(10.0, std::floor(std::log10(std::abs(meanv)))),
              meanv);
    double scale = std::pow(10.0, std::floor(std::log10(dv / n)));
    return {scale, offset};
}

/// matplotlib ticker._Edge_integer: integer-multiple comparisons of
/// x/step with a tolerance widened when a large offset is in play.
struct EdgeInteger {
    double step, offset;
    /// mpl _Edge_integer.closeto, widened by the f32 quantization error
    /// of x (our data model is float32, mpl computes in float64).
    [[nodiscard]] bool closeto(double ms, double edge, double x) const {
        double tol = std::max(1e-10, std::abs(x) / step * 1.5e-7);
        if (offset > 0) {
            double digits = std::log10(offset / step);
            tol = std::max(tol, std::pow(10.0, digits - 12));
        }
        tol = std::min(0.4999, tol);
        return std::abs(ms - edge) < tol;
    }
    /// Largest n such that n·step <= x.
    [[nodiscard]] double le(double x) const {
        double d = std::floor(x / step);
        double m = x - d * step;
        if (closeto(m / step, 1.0, x)) return d + 1;
        return d;
    }
    /// Smallest n such that n·step >= x.
    [[nodiscard]] double ge(double x) const {
        double d = std::floor(x / step);
        double m = x - d * step;
        if (closeto(m / step, 0.0, x)) return d;
        return d + 1;
    }
};
} // namespace

// ─── Locators ───────────────────────────────────────────────────────────────

std::vector<float> FixedLocator::tickValues(float vmin, float vmax) const {
    // mpl FixedLocator returns all locs regardless of the view
    // interval; out-of-view ticks are clipped at draw time.
    (void)vmin; (void)vmax;
    return positions_;
}

std::vector<float> LinearLocator::tickValues(float vmin, float vmax) const {
    int n = numTicks_ > 0 ? numTicks_ : 9;
    std::vector<float> out;
    if (n <= 1 || vmin >= vmax) {
        out.push_back(vmin);
        return out;
    }
    for (int i = 0; i < n; ++i)
        out.push_back(vmin + (vmax - vmin) * i / (n - 1));
    return out;
}

std::vector<float> MultipleLocator::tickValues(float vmin, float vmax) const {
    // mpl MultipleLocator.tick_values: edge-align vmin, then emit one
    // step below it through at least one step above vmax (ticks may
    // extend beyond the view interval; drawing clips them).
    std::vector<float> out;
    double step = base_;
    if (!(step > 0.0) || !std::isfinite(step)) return out;
    if (vmax < vmin) std::swap(vmin, vmax);
    double lo = double(vmin) - offset_, hi = double(vmax) - offset_;
    EdgeInteger edge{step, std::abs(offset_)};
    lo = edge.ge(lo) * step;
    double n = std::floor((hi - lo) / step + 0.001);
    if (!(n >= 0) || n > 100000) return out;  // density guard
    for (double i = 0; i <= n + 2; ++i)
        out.push_back(float(lo + (i - 1.0) * step + offset_));
    return out;
}

std::vector<float> IndexLocator::tickValues(float vmin, float vmax) const {
    // mpl IndexLocator.tick_values: arange(vmin + offset, vmax + 1,
    // base) — ticks start at vmin+offset, not aligned to base.
    std::vector<float> out;
    double base = base_;
    if (!(base > 0.0) || !std::isfinite(base)) return out;
    if (vmax < vmin) std::swap(vmin, vmax);
    for (double v = double(vmin) + offset_; v < double(vmax) + 1.0;
         v += base) {
        out.push_back(float(v));
        if (out.size() > 100000) break;
    }
    return out;
}

void MaxNLocator::setSteps(std::vector<float> steps) {
    // mpl validates 1 <= s <= 10, strictly increasing, needs >= 2 entries
    // (the staircase uses steps[1] for the top extension).
    if (steps.size() < 2) return;
    std::ranges::sort(steps);
    if (steps.front() < 1.0f || steps.back() > 10.0f) return;
    steps_ = std::move(steps);
}

void MaxNLocator::setPrune(std::string_view p) {
    prune_ = (p == "lower" || p == "upper" || p == "both")
        ? std::string(p) : std::string{};
}

std::vector<float> MaxNLocator::tickValues(float vmin, float vmax) const {
    double dmin = vmin, dmax = vmax;
    if (symmetric_) {
        dmax = std::max(std::abs(dmin), std::abs(dmax));
        dmin = -dmax;
    }
    // mpl transforms.nonsingular(expander=1e-13, tiny=1e-14).
    if (!std::isfinite(dmin) || !std::isfinite(dmax)) {
        dmin = -1e-13; dmax = 1e-13;
    }
    if (dmax < dmin) std::swap(dmin, dmax);
    double maxabs = std::max(std::abs(dmin), std::abs(dmax));
    constexpr double kTiny = 1e-14, kExpander = 1e-13;
    if (maxabs < 1e6 / kTiny * std::numeric_limits<double>::denorm_min() ||
        maxabs == 0.0) {
        dmin = -kExpander; dmax = kExpander;
    } else if (dmax - dmin <= maxabs * kTiny) {
        dmin -= kExpander * std::abs(dmin);
        dmax += kExpander * std::abs(dmax);
    }

    auto locs = rawTicks(dmin, dmax);
    if (prune_ == "lower" && !locs.empty()) locs.erase(locs.begin());
    else if (prune_ == "upper" && !locs.empty()) locs.pop_back();
    else if (prune_ == "both" && locs.size() >= 2) {
        locs.erase(locs.begin());
        locs.pop_back();
    }
    return locs;
}

std::vector<float> MaxNLocator::rawTicks(double vmin, double vmax) const {
    // mpl: nbins='auto' without an axis resolves to 9; axisTicks
    // substitutes the tick-space-derived nbins for attached locators.
    int nbins = nbins_ <= 0 ? 9 : nbins_;
    auto [scale, offset] = scaleRange(vmin, vmax, double(nbins));
    double vminS = vmin - offset, vmaxS = vmax - offset;

    // mpl _extended_steps = concat(0.1*steps[:-1], steps, [10*steps[1]]).
    std::vector<double> steps;
    steps.reserve(steps_.size() * 2);
    for (size_t i = 0; i + 1 < steps_.size(); ++i)
        steps.push_back(0.1 * double(steps_[i]));
    for (float s : steps_) steps.push_back(s);
    if (steps_.size() > 1) steps.push_back(10.0 * steps_[1]);
    for (auto& s : steps) s *= scale;
    if (integer_)
        std::erase_if(steps, [](double s) {
            // mpl: for steps > 1 keep only integer values.
            return s >= 1.0 && std::abs(s - std::round(s)) >= 0.001;
        });
    if (steps.empty()) steps.push_back(scale > 0 ? scale : 1.0);

    double rawStep = (vmaxS - vminS) / nbins * rawStepScale_;
    // mpl: smallest step >= raw_step, else the largest step.
    size_t istep = steps.size() - 1;
    for (size_t i = 0; i < steps.size(); ++i)
        if (steps[i] >= rawStep) { istep = i; break; }

    // Try steps from istep down until one emits >= min_n_ticks ticks.
    std::vector<float> ticks;
    for (size_t k = istep + 1; k-- > 0;) {
        double step = steps[k];
        if (integer_ &&
            std::floor(vmaxS) - std::ceil(vminS) >= minNTicks_ - 1)
            step = std::max(1.0, step);
        double bestVmin = std::floor(vminS / step) * step;
        EdgeInteger edge{step, std::abs(offset)};
        double low = edge.le(vminS - bestVmin);
        double high = edge.ge(vmaxS - bestVmin);
        // Pathological density guard (e.g. step below the ulp of the
        // bounds): mpl relies on raise_if_exceeds; bail out instead.
        if (!(high - low < 100000)) continue;
        ticks.clear();
        int nticks = 0;
        for (double n = low; n <= high; n += 1.0) {
            double t = n * step + bestVmin;
            if (t >= vminS && t <= vmaxS) ++nticks;
            ticks.push_back(static_cast<float>(t));
        }
        if (nticks >= minNTicks_) break;
    }
    for (auto& t : ticks) t = static_cast<float>(double(t) + offset);
    return ticks;
}

std::pair<float, float> MaxNLocator::viewLimits(float vmin, float vmax,
                                                bool roundNumbers) const {
    double dmin = vmin, dmax = vmax;
    // mpl MaxNLocator.view_limits: symmetric about zero first, then
    // mtransforms.nonsingular(expander=1e-12, tiny=1e-13).
    if (symmetric_) {
        dmax = std::max(std::abs(dmin), std::abs(dmax));
        dmin = -dmax;
    }
    if (dmax < dmin) std::swap(dmin, dmax);
    if (!std::isfinite(dmin) || !std::isfinite(dmax)) {
        dmin = -1e-12; dmax = 1e-12;
    } else {
        constexpr double kTiny = 1e-13, kExpand = 1e-12;
        const double maxabs = std::max(std::abs(dmin), std::abs(dmax));
        if (maxabs == 0.0 ||
            maxabs < 1e6 / kTiny * std::numeric_limits<double>::min()) {
            dmin = -kExpand; dmax = kExpand;
        } else if (dmax - dmin <= maxabs * kTiny) {
            if (dmax == 0.0)      dmin -= kExpand;
            else if (dmin == 0.0) dmax += kExpand;
            else {
                dmin -= kExpand * std::abs(dmin);
                dmax += kExpand * std::abs(dmax);
            }
        }
    }
    if (!roundNumbers) return {float(dmin), float(dmax)};
    // mpl: _raw_ticks(dmin, dmax)[[0, -1]] — the outer edge ticks.
    auto locs = rawTicks(dmin, dmax);
    if (locs.empty()) return {float(dmin), float(dmax)};
    return {locs.front(), locs.back()};
}

} // namespace volcano::plot

// volcano/plot/Ticks.hpp — matplotlib-style tick locators and formatters
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Locators — split from Ticks.hpp; include Ticks.hpp for the base classes.
#include "Ticks.hpp"

namespace volcano::plot {
// ─── Locators ───────────────────────────────────────────────────────────────

/// No ticks at all.
class NullLocator : public Locator {
public:
    [[nodiscard]] std::vector<float> tickValues(float, float) const override {
        return {};
    }
};

/// Explicit tick positions.
class FixedLocator : public Locator {
public:
    explicit FixedLocator(std::vector<float> positions)
        : positions_(std::move(positions)) {}
    [[nodiscard]] std::vector<float> tickValues(float vmin,
                                                float vmax) const override;
private:
    std::vector<float> positions_;
};

/// Evenly spaced ticks including the endpoints (matplotlib LinearLocator).
class LinearLocator : public Locator {
public:
    explicit LinearLocator(int numTicks = 0) : numTicks_(numTicks) {}
    [[nodiscard]] std::vector<float> tickValues(float vmin,
                                                float vmax) const override;
private:
    int numTicks_; // 0 → auto (9)
};

/// Ticks at multiples of `base` plus `offset` (matplotlib MultipleLocator).
class MultipleLocator : public Locator {
public:
    explicit MultipleLocator(float base, float offset = 0.0f)
        : base_(base), offset_(offset) {}
    [[nodiscard]] std::vector<float> tickValues(float vmin,
                                                float vmax) const override;
private:
    float base_, offset_;
};

/// Ticks at integer multiples of `base` (matplotlib IndexLocator).
class IndexLocator : public Locator {
public:
    IndexLocator(float base, float offset = 0.0f) : base_(base), offset_(offset) {}
    [[nodiscard]] std::vector<float> tickValues(float vmin,
                                                float vmax) const override;
private:
    float base_, offset_;
};

/// Nice-number locator targeting at most `nbins` intervals
/// (matplotlib MaxNLocator; mpl default nbins=10).
class MaxNLocator : public Locator {
public:
    explicit MaxNLocator(int nbins = 10) : nbins_(nbins) {}
    [[nodiscard]] std::vector<float> tickValues(float vmin,
                                                float vmax) const override;

    // ── mpl MaxNLocator.set_params (forwarded by Axes::locatorParams) ──
    [[nodiscard]] int nbins() const { return nbins_; }
    void setNbins(int n) { nbins_ = n < 1 ? 1 : n; }
    /// mpl nbins='auto' (AutoLocator): the caller derives nbins from
    /// the axis' tick space (see axisTicks) instead of a fixed count.
    void setNbinsAuto() { nbins_ = 0; }
    [[nodiscard]] bool autoNbins() const { return nbins_ <= 0; }
    /// mpl `steps`: acceptable step multiples in [1, 10]; the extended
    /// staircase (0.1·steps, steps, 10·steps[1]) is derived from it.
    void setSteps(std::vector<float> steps);
    [[nodiscard]] const std::vector<float>& steps() const { return steps_; }
    /// mpl `integer`: ticks take only integer values.
    void setInteger(bool v) { integer_ = v; }
    [[nodiscard]] bool integer() const { return integer_; }
    /// mpl `symmetric`: the located range is symmetrized about zero.
    void setSymmetric(bool v) { symmetric_ = v; }
    /// mpl `prune`: "lower"/"upper"/"both" drop the edge tick(s);
    /// "none"/"" keeps them.
    void setPrune(std::string_view p);
    /// mpl `min_n_ticks`: relax the step until ≥ n ticks are emitted.
    void setMinNTicks(int n) { minNTicks_ = n < 1 ? 1 : n; }
    [[nodiscard]] int minNTicks() const { return minNTicks_; }
    /// mpl Axes3D._raw_ticks shrinks raw_step by 23/24 on 3D axes
    /// (automargin compensation). Scale applied to raw_step; 1.0 default.
    void setRawStepScale(double s) { rawStepScale_ = s; }
    [[nodiscard]] double rawStepScale() const { return rawStepScale_; }
    /// mpl MaxNLocator.view_limits: 'round_numbers' expands the padded
    /// range to the outer edge ticks of _raw_ticks.
    [[nodiscard]] std::pair<float, float>
    viewLimits(float vmin, float vmax, bool roundNumbers) const override;

private:
    /// mpl _raw_ticks: edge-inclusive ticks spanning [vmin, vmax].
    std::vector<float> rawTicks(double vmin, double vmax) const;
    int nbins_;
    /// mpl _raw_steps default: [1, 1.5, 2, 2.5, 3, 4, 5, 6, 8, 10].
    std::vector<float> steps_{1, 1.5f, 2, 2.5f, 3, 4, 5, 6, 8, 10};
    bool integer_ = false;
    bool symmetric_ = false;
    double rawStepScale_ = 1.0;
    std::string prune_;   ///< "", "lower", "upper" or "both"
    int minNTicks_ = 2;
};

/// mpl AutoLocator: MaxNLocator with nbins='auto' (derived from the
/// axis tick space by axisTicks) and the narrower staircase
/// steps=[1, 2, 2.5, 5, 10].
class AutoLocator : public MaxNLocator {
public:
    AutoLocator() : MaxNLocator(0) {
        setSteps({1.0f, 2.0f, 2.5f, 5.0f, 10.0f});
    }
};

/// Decade ticks for log axes (matplotlib LogLocator). `subs` are the
/// integer multipliers within each decade used by `minorValues()`
/// (default {2..base-1}).
class LogLocator : public Locator {
public:
    explicit LogLocator(float base = 10.0f, int numticks = 9)
        : base_(base), numticks_(numticks) {}
    [[nodiscard]] std::vector<float> tickValues(float vmin,
                                                float vmax) const override;
    /// Minor positions: subs × decade within the range (2,3,...,9 × 10^e).
    [[nodiscard]] std::vector<float> minorValues(float vmin, float vmax,
                                                 std::span<const float> subs = {}) const;
    /// mpl LogLocator.view_limits: 'round_numbers' snaps to decade
    /// bounds covering the range.
    [[nodiscard]] std::pair<float, float>
    viewLimits(float vmin, float vmax, bool roundNumbers) const override;
private:
    float base_;
    int numticks_;
};

/// Ticks for symlog axes (matplotlib SymmetricalLogLocator).
class SymmetricalLogLocator : public Locator {
public:
    explicit SymmetricalLogLocator(float linthresh = 2.0f,
                                   float base = 10.0f,
                                   std::vector<float> subs = {1.0f})
        : linthresh_(linthresh), base_(base), subs_(std::move(subs)) {}
    [[nodiscard]] std::vector<float> tickValues(float vmin,
                                                float vmax) const override;
    /// mpl SymmetricalLogLocator.view_limits: 'round_numbers' snaps to
    /// decade bounds covering the range.
    [[nodiscard]] std::pair<float, float>
    viewLimits(float vmin, float vmax, bool roundNumbers) const override;
private:
    float linthresh_;
    float base_;
    /// mpl `subs`: multiples of each decade (default [1]).
    std::vector<float> subs_;
};

/// Ticks for logit axes (matplotlib LogitLocator).
class LogitLocator : public Locator {
public:
    [[nodiscard]] std::vector<float> tickValues(float vmin,
                                                float vmax) const override;
};

/// Ticks spaced evenly on an inverse-sinh scale (matplotlib
/// AsinhLocator — used with asinh axes). `linearWidth` is the
/// quasi-linear region extent; `subs` are base multiples for minor
/// ticks.
class AsinhLocator : public Locator {
public:
    // Params are doubles: the asinh→sinh roundtrip is ulp-sensitive
    // (matplotlib computes in float64; float32 params visibly shift
    // the generated ticks at decade boundaries).
    explicit AsinhLocator(double linearWidth, int numticks = 11,
                          double symthresh = 0.2, double base = 10.0,
                          std::vector<double> subs = {})
        : linearWidth_(linearWidth), numticks_(numticks),
          symthresh_(symthresh), base_(base), subs_(std::move(subs)) {}
    [[nodiscard]] std::vector<float> tickValues(float vmin,
                                                float vmax) const override;
private:
    double linearWidth_, symthresh_, base_;
    int numticks_;
    std::vector<double> subs_;
};

/// Minor ticks between major ticks (matplotlib AutoMinorLocator).
/// tickValues() returns the *minor* positions. `ndivs` = subdivisions
/// per major interval (0 → auto: 5, or 4 when the step divides unevenly).
class AutoMinorLocator : public Locator {
public:
    explicit AutoMinorLocator(int ndivs = 0) : ndivs_(ndivs) {}
    /// Minor positions between the given major ticks (clipped to range).
    [[nodiscard]] std::vector<float> between(std::span<const float> majors,
                                             float vmin, float vmax) const;
    [[nodiscard]] std::vector<float> tickValues(float vmin,
                                                float vmax) const override;
private:
    int ndivs_;
};
} // namespace volcano::plot

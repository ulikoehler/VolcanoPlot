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

// Formatters — split from Ticks.hpp; include Ticks.hpp for the base classes.
#include "Ticks.hpp"

namespace volcano::plot {
// ─── Formatters ─────────────────────────────────────────────────────────────

/// Empty labels.
class NullFormatter : public Formatter {
public:
    [[nodiscard]] std::string format(float, int) const override { return {}; }
    [[nodiscard]] bool unicodeMinus() const override { return false; }
};

/// Explicit label per tick index.
class FixedFormatter : public Formatter {
public:
    explicit FixedFormatter(std::vector<std::string> labels)
        : labels_(std::move(labels)) {}
    [[nodiscard]] std::string format(float, int pos) const override;
    [[nodiscard]] bool unicodeMinus() const override { return false; }
private:
    std::vector<std::string> labels_;
};

/// Callback formatter (matplotlib FuncFormatter): func(value, pos).
class FuncFormatter : public Formatter {
public:
    explicit FuncFormatter(std::function<std::string(float, int)> fn)
        : fn_(std::move(fn)) {}
    /// C ABI bridge: callback receives a value, tick position and opaque
    /// context. The callback must return a pointer to a NUL-terminated
    /// string whose lifetime is valid until the next callback.
    using CCallback = const char* (*)(float value, int position, void* context);
    FuncFormatter(CCallback callback, void* context)
        : fn_([callback, context](float value, int position) {
              const char* text = callback ? callback(value, position, context) : nullptr;
              return text ? std::string(text) : std::string{};
          }) {}
    [[nodiscard]] std::string format(float v, int pos) const override {
        return fn_ ? fn_(v, pos) : std::string{};
    }
    [[nodiscard]] bool unicodeMinus() const override { return false; }
private:
    std::function<std::string(float, int)> fn_;
};

/// printf-style format string (matplotlib FormatStrFormatter): "%.2f".
class FormatStrFormatter : public Formatter {
public:
    explicit FormatStrFormatter(std::string fmt) : fmt_(std::move(fmt)) {}
    [[nodiscard]] std::string format(float v, int pos) const override;
    [[nodiscard]] bool unicodeMinus() const override { return false; }
private:
    std::string fmt_;
};

/// "{x}" / "{pos}" template (matplotlib StrMethodFormatter).
class StrMethodFormatter : public Formatter {
public:
    explicit StrMethodFormatter(std::string tmpl) : tmpl_(std::move(tmpl)) {}
    [[nodiscard]] std::string format(float v, int pos) const override;
    // mpl applies fix_minus to each substituted value, not literals.
    [[nodiscard]] bool unicodeMinus() const override { return false; }
private:
    std::string tmpl_;
};

/// Default scalar formatter with matplotlib ticklabel_format options:
/// scilimits, useMathText, useOffset. Produces an offsetText like
/// "+1e4" (or "×10^4" / mathtext "$1\times10^{4}$") for the axis end.
class ScalarFormatter : public Formatter {
public:
    std::pair<int, int> scilimits{-5, 6};  // axes.formatter.limits
    bool useMathText = false;
    bool useOffset = true;
    /// Force scientific/plain style (ticklabel_format style="sci"/"plain").
    bool forceSci = false;

    void setLocs(std::span<const float> locs) override;
    [[nodiscard]] std::string format(float v, int pos) const override;
    [[nodiscard]] std::string offsetText() const override { return offsetText_; }
    /// Exponent/offset applied to labels (for tests).
    [[nodiscard]] float offset() const noexcept { return offset_; }
    [[nodiscard]] int sciExponent() const noexcept { return sciExp_; }
private:
    float offset_ = 0.0f;
    int sciExp_ = 0;
    int decimals_ = -1;   // common precision across locs (-1 = per-value %g)
    bool useSci_ = false;
    std::string offsetText_;
};

/// Log-axis formatter: "$10^{k}$" for exact powers of the base,
/// plain "%g" otherwise (matplotlib LogFormatter family).
class LogFormatter : public Formatter {
public:
    /// matplotlib labelOnlyBase: only powers of the base get labels.
    bool labelOnlyBase = false;
    /// matplotlib minor_thresholds (subset, all): based on the number
    /// of decades in the view interval, controls which non-decade
    /// coefficients get labels — numdec > subset → bases only,
    /// numdec > all → log-spaced subset ({1,2,3,4,6,10} for base 10),
    /// else all integer multiples. Default (1, 0.4).
    std::pair<float, float> minorThresholds{1.0f, 0.4f};

    explicit LogFormatter(float base = 10.0f) : base_(base) {}
    /// Computes the allowed coefficient set from the view interval
    /// (matplotlib LogFormatter.set_locs).
    void setViewInterval(float vmin, float vmax) override;
    [[nodiscard]] std::string format(float v, int pos) const override;
protected:
    float base_;
    /// mpl __call__ filter: false → the label is suppressed for v.
    [[nodiscard]] bool passesSublabels(float v) const;
private:
    std::optional<std::vector<int>> sublabels_;
};

/// Always "$10^{k}$" exponent form.
class LogFormatterExponent : public LogFormatter {
public:
    using LogFormatter::LogFormatter;
    [[nodiscard]] std::string format(float v, int pos) const override;
};

/// "$b^{k}$" with the base shown (matplotlib LogFormatterMathtext).
class LogFormatterMathtext : public LogFormatter {
public:
    using LogFormatter::LogFormatter;
    [[nodiscard]] std::string format(float v, int pos) const override;
};

/// "$m\times10^{k}$" mantissa × exponent (matplotlib SciNotation).
class LogFormatterSciNotation : public LogFormatter {
public:
    using LogFormatter::LogFormatter;
    [[nodiscard]] std::string format(float v, int pos) const override;
};

/// Probability formatter for logit axes (matplotlib LogitFormatter).
class LogitFormatter : public Formatter {
public:
    [[nodiscard]] std::string format(float v, int pos) const override;
};

/// Engineering notation with SI prefixes (matplotlib EngFormatter):
/// 1234 → "1.234 k", 0.001 → "1 m". `unit` is appended (e.g. "Hz").
class EngFormatter : public Formatter {
public:
    /// mpl places=None (default) → "%g" mantissa; an int → "%.Nf".
    /// Pass -1 for mpl's None.
    explicit EngFormatter(std::string unit = "", int places = -1,
                          std::string sep = " ")
        : unit_(std::move(unit)), places_(places), sep_(std::move(sep)) {}
    [[nodiscard]] std::string format(float v, int pos) const override;
private:
    std::string unit_;
    int places_;
    std::string sep_;
};

/// Percent labels (matplotlib PercentFormatter): v/xmax → "50%".
class PercentFormatter : public Formatter {
public:
    explicit PercentFormatter(float xmax = 100.0f, int decimals = -1,
                              std::string symbol = "%")
        : xmax_(xmax), decimals_(decimals), symbol_(std::move(symbol)) {}
    void setViewInterval(float vmin, float vmax) override {
        vmin_ = vmin; vmax_ = vmax;
    }
    [[nodiscard]] std::string format(float v, int pos) const override;
private:
    float xmax_;
    int decimals_; // -1 → auto (mpl: derived from the display range)
    std::string symbol_;
    float vmin_ = 0.0f, vmax_ = 0.0f;
};
} // namespace volcano::plot

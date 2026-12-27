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

namespace volcano::plot {

/// Tick locator: computes tick positions for a data range [vmin, vmax].
/// Positions are in *data* coordinates.
class Locator {
public:
    virtual ~Locator() = default;
    [[nodiscard]] virtual std::vector<float> tickValues(float vmin,
                                                       float vmax) const = 0;
    /// Double-precision variant — date locators need float64 to
    /// resolve sub-day positions at epoch-day magnitudes (float32
    /// loses ~86 s at day 18000+).  Defaults to the float version.
    [[nodiscard]] virtual std::vector<double>
    tickValuesD(double vmin, double vmax) const {
        const auto f = tickValues(float(vmin), float(vmax));
        return {f.begin(), f.end()};
    }
    /// mpl Locator.view_limits(dmin, dmax): the bounds the locator
    /// prefers for the (already margin-padded) data range, applied by
    /// autoscale_view when not tight. With
    /// axes.autolimit_mode='round_numbers' locators expand to their
    /// outer edge ticks / decade bounds; the base implementation is
    /// mpl's nonsingular passthrough.
    [[nodiscard]] virtual std::pair<float, float>
    viewLimits(float vmin, float vmax, bool roundNumbers) const {
        (void)roundNumbers;
        if (vmax < vmin) std::swap(vmin, vmax);
        return {vmin, vmax};
    }
};

/// Tick formatter: produces the label for a tick value.
class Formatter {
public:
    virtual ~Formatter() = default;
    /// Called once per axis draw with the full set of located ticks
    /// (matplotlib set_locs). Used by offset/scientific formatters.
    virtual void setLocs(std::span<const float> locs) { (void)locs; }
    /// Called once per axis draw with the axis view interval
    /// (matplotlib set_locs uses axis.get_view_interval()). Log
    /// formatters use it for minor_thresholds label suppression.
    virtual void setViewInterval(float vmin, float vmax) {
        (void)vmin; (void)vmax;
    }
    [[nodiscard]] virtual std::string format(float v, int pos) const = 0;
    /// Optional offset text drawn at the axis end (e.g. "+1e5").
    [[nodiscard]] virtual std::string offsetText() const { return {}; }
    /// mpl Formatter.__call__ wraps format() output in fix_minus
    /// (ASCII '-' → U+2212) for most formatters; NullFormatter,
    /// FormatStrFormatter, FuncFormatter and FixedFormatter bypass it,
    /// and StrMethodFormatter applies it per substituted value.
    [[nodiscard]] virtual bool unicodeMinus() const { return true; }
};
} // namespace volcano::plot

#include "volcano/plot/TicksLocators.hpp"
#include "volcano/plot/TicksFormatters.hpp"

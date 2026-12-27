// Helper module: 17_markers_tables
#pragma once
#include "16_marker_spec.hpp"
namespace vpbind {
// ── mpl tick introspection helpers ───────────────────────────────
// Resolve the axis' current major tick positions in data coords —
// the same chain Renderer::drawAxesFrame uses (locator → fixed
// positions → scale-aware auto ticks with the axis-length cap).
inline std::vector<float> axisMajorTickLocs(plot::Axes& ax, bool isX) {
    const auto& as = isX ? ax.style().xAxis : ax.style().yAxis;
    const auto& tc = as.ticks;
    const auto& v = isX ? ax.viewport().x : ax.viewport().y;
    float lo = std::min(v.min, v.max), hi = std::max(v.min, v.max);
    const auto& sc = isX ? ax.xscale() : ax.yscale();
    // axisTicks handles the locator/positions/default chain including
    // the mpl 'auto' nbins cap from the axis pixel length.
    float lenPx = isX ? ax.rect.width : ax.rect.height;
    float dpi = ax.figure() ? ax.figure()->dpi() : 100.0f;
    return render::axisTicks(tc, sc, lo, hi, lenPx,
                           as.tickFont.size, dpi, !isX);
}
/// mpl Axis.get_majorticklocs / get_minorticklocs.
inline std::vector<float> axisTickLocs(plot::Axes& ax, bool isX,
                                       bool minor) {
    if (!minor) return axisMajorTickLocs(ax, isX);
    const auto& as = isX ? ax.style().xAxis : ax.style().yAxis;
    const auto& v = isX ? ax.viewport().x : ax.viewport().y;
    float lo = std::min(v.min, v.max), hi = std::max(v.min, v.max);
    const auto& sc = isX ? ax.xscale() : ax.yscale();
    auto majors = axisMajorTickLocs(ax, isX);
    return render::axisMinorTicks(as.ticks, sc, lo, hi, majors);
}
/// mpl Axis.get_major_ticks / get_minor_ticks — build the typed tick
/// proxies (PyTick/PyXTick/PyYTick) for the current tick positions.
template <typename T>
static std::vector<T> axisTickObjects(const PyAxis& s, bool minor,
                                      int numticks) {
    auto locs = axisTickLocs(*s.ax, s.isX, minor);
    if (numticks > 0 && (int)locs.size() > numticks)
        locs.resize(size_t(numticks));
    std::vector<T> out;
    out.reserve(locs.size());
    for (size_t i = 0; i < locs.size(); ++i) {
        T t;
        static_cast<PyTick&>(t) =
            PyTick{s.owner, s.ax, s.isX, minor, int(i), locs[i]};
        out.push_back(std::move(t));
    }
    return out;
}
/// Format the tick labels for the axis' current major tick positions
/// (matplotlib Axis.iter_ticklabels). Applies the same formatter chain
/// as the renderer: explicit formatter → legacy format string →
/// log-scale sci-notation → ScalarFormatter.
inline std::vector<std::string> axisTickLabels(plot::Axes& ax, bool isX,
                                             std::vector<float>& locs) {
    auto& as = isX ? ax.style().xAxis : ax.style().yAxis;
    auto& tc = as.ticks;
    const auto& v = isX ? ax.viewport().x : ax.viewport().y;
    float lo = std::min(v.min, v.max), hi = std::max(v.min, v.max);
    const auto& sc = isX ? ax.xscale() : ax.yscale();
    plot::ScalarFormatter scalarFmt;
    plot::FormatStrFormatter strFmt{""};
    plot::LogFormatterMathtext logFmt;
    auto* fmt = render::axisFormatter(tc, locs, ax.style(), sc, lo, hi,
                                      scalarFmt, strFmt, logFmt);
    std::vector<std::string> out;
    out.reserve(locs.size());
    for (size_t i = 0; i < locs.size(); ++i)
        out.push_back(render::tickLabel(tc, *fmt, locs[i], int(i)));
    return out;
}
/// mpl Text.set_rotation accepts degrees, 'horizontal', or 'vertical'.
inline float rotationDeg(const py::object& v) {
    if (py::isinstance<py::str>(v)) {
        auto s = v.cast<std::string>();
        if (s == "vertical") return 90.0f;
        if (s == "horizontal") return 0.0f;
        return std::stof(s);  // mpl also accepts numeric strings
    }
    return v.cast<float>();
}
/// mpl point-unit kwargs (linewidth, markersize, elinewidth, capsize,
/// capthick, markeredgewidth) → native pixels at the axes' figure dpi.
inline float pt2px(const plot::Axes& ax) {
    return (ax.figure() ? ax.figure()->dpi() : 100.0f) / 72.0f;
}
/// mpl ha/horizontalalignment string → HAlign.
inline plot::HAlign parseHAlign(const std::string& h) {
    if (h == "right") return plot::HAlign::Right;
    if (h == "left") return plot::HAlign::Left;
    return plot::HAlign::Center;
}
/// HAlign → mpl alignment name.
inline std::string halignName(plot::HAlign h) {
    switch (h) {
        case plot::HAlign::Left: return "left";
        case plot::HAlign::Right: return "right";
        default: return "center";
    }
}
/// mpl va/verticalalignment string → VAlign.
inline plot::VAlign parseVAlign(const std::string& v) {
    if (v == "top") return plot::VAlign::Top;
    if (v == "bottom") return plot::VAlign::Bottom;
    if (v == "center") return plot::VAlign::Center;
    return plot::VAlign::Baseline;  // 'baseline', 'center_baseline'
}
/// mpl font weight: int (100-900) or name → canonical name string.
inline std::string fontWeightName(const py::object& w) {
    if (py::isinstance<py::str>(w)) return w.cast<std::string>();
    int n = w.cast<int>();
    // mpl weight_dict anchors; nearest-bucket mapping.
    if (n >= 800) return "heavy";
    if (n >= 700) return "bold";
    if (n >= 600) return "semibold";
    if (n >= 500) return "medium";
    if (n >= 300) return "normal";
    if (n >= 200) return "light";
    return "ultralight";
}
/// Formatted label text for a PyTickLabel (shared by get_text and
/// Tick.get_label).
inline std::string tickLabelText(const PyTickLabel& t) {
    if (t.index < 0) return t.as().label;
    const auto& v =
        t.isX ? t.ax->viewport().x : t.ax->viewport().y;
    float lo = std::min(v.min, v.max), hi = std::max(v.min, v.max);
    if (t.minor) {
        auto locs = axisTickLocs(*t.ax, t.isX, true);
        if (t.index >= (int)locs.size()) return {};
        plot::LogFormatterSciNotation defFmt;
        plot::Formatter* f = t.tc().minorFormatter
                                 ? t.tc().minorFormatter.get()
                                 : &defFmt;
        f->setViewInterval(lo, hi);
        f->setLocs(locs);
        return f->format(locs[t.index], t.index);
    }
    auto locs = axisTickLocs(*t.ax, t.isX, false);
    auto labels = axisTickLabels(*t.ax, t.isX, locs);
    return t.index < (int)labels.size() ? labels[t.index]
                                        : std::string{};
}
/// mpl font size names → points (rcParams font.size=10 base).
inline float fontSizePt(const py::object& v) {
    if (v.is_none()) return -1.0f;
    if (py::isinstance<py::str>(v)) {
        static const std::pair<const char*, float> sizes[] = {
            {"xx-small", 5.79f}, {"x-small", 6.94f}, {"small", 8.33f},
            {"medium", 10.0f}, {"large", 12.0f}, {"x-large", 14.4f},
            {"xx-large", 17.28f}, {"smaller", 8.33f}, {"larger", 12.0f}};
        auto s = v.cast<std::string>();
        for (auto& [n, p] : sizes)
            if (s == n) return p;
        throw std::invalid_argument("unknown font size '" + s + "'");
    }
    return v.cast<float>();
}
/// Shared mpl Axis.set_ticks / Axes.set_xticks / plt.xticks
/// implementation: FixedLocator (+FixedFormatter for labels), minor
/// support, and view-interval expansion to cover the ticks (mpl
/// _set_tick_locations → set_view_interval, preserving inversion).
inline void axisSetTicks(plot::Axes& ax, bool isX,
                         const py::object& ticks, const py::object& labels,
                         bool minor, const py::kwargs& kw) {
    if (labels.is_none() && kw.size())
        throw std::invalid_argument(std::format(
            "Keyword argument '{}' can only be used if 'labels' are "
            "passed as well",
            kw.begin()->first.cast<std::string>()));
    auto& tc = isX ? ax.style().xAxis.ticks : ax.style().yAxis.ticks;
    if (ticks.is_none()) {
        // mpl: ticks=None restores the default locator.
        if (minor) {
            tc.minorLocator.reset();
            tc.minor = false;
        } else {
            tc.positions.reset();
            tc.locator.reset();
        }
        ax.touch();
        return;
    }
    auto locs = toFloats(ticks);
    // mpl: the view interval expands to cover the given ticks
    // (set_view_interval). It does not disable autoscaling, so write
    // the viewport directly rather than going through setXlim/setYlim.
    if (!locs.empty()) {
        auto [tlo, thi] = std::ranges::minmax(locs);
        auto& v = isX ? ax.viewport().x : ax.viewport().y;
        if (v.min <= v.max) {
            v.min = std::min({tlo, v.min});
            v.max = std::max({thi, v.max});
        } else {
            // Inverted axis keeps its inversion.
            v.min = std::max({thi, v.min});
            v.max = std::min({tlo, v.max});
        }
    }
    if (minor) {
        tc.minor = true;
        tc.minorLocator =
            std::make_shared<plot::FixedLocator>(locs);
        if (!labels.is_none())
            tc.minorFormatter =
                std::make_shared<plot::FixedFormatter>(
                    toStrings(labels));
    } else {
        tc.positions = locs;
        tc.locator.reset();
        if (!labels.is_none())
            tc.labels = toStrings(labels);
        else
            tc.labels.reset();
        ax.markMajorTicksSet(isX);
    }
    ax.touch();
}
/// Shared mpl tick_params(**kwargs) → TickConfig/AxisStyle/AxisFurniture.
/// Implements mpl's Axis._translate_tick_params keymap: length→size,
/// direction→tickdir, rotation→labelrotation, left/bottom→tick1On,
/// right/top→tick2On, labelleft/labelbottom→label1On,
/// labelright/labeltop→label2On, colors→color+labelcolor.
/// mpl Figure.subplots redundancy removal: with sharex 'all'/'col'
/// every non-bottom-row axes hides its x tick labels; with sharey
/// 'all'/'row' every non-first-column axes hides its y tick labels.
/// Ticks themselves stay visible (labelbottom/labeltop=False only).
inline void hideSharedTickLabels(
    const std::vector<std::vector<plot::Axes*>>& grid,
    const std::string& sx, const std::string& sy) {
    int nrows = int(grid.size());
    int ncols = nrows ? int(grid[0].size()) : 0;
    if (sx == "all" || sx == "true" || sx == "col")
        for (int r = 0; r + 1 < nrows; ++r)
            for (int c = 0; c < ncols; ++c) {
                auto& furn = grid[r][c]->xFurniture();
                furn.labelsNear = false;
                furn.labelsFar = false;
            }
    if (sy == "all" || sy == "true" || sy == "row")
        for (int r = 0; r < nrows; ++r)
            for (int c = 1; c < ncols; ++c) {
                auto& furn = grid[r][c]->yFurniture();
                furn.labelsNear = false;
                furn.labelsFar = false;
            }
}
/// mpl Text-property kwargs applied to tick labels via
/// set_xticklabels/setp: rotation (deg), ha/horizontalalignment,
/// va/verticalalignment, fontsize/size, color. Unknown kwargs are
/// ignored (mpl raises, but silently accepting keeps user code
/// portable — the plot still renders).
inline void applyTickFontKwargs(plot::FontProperties& font,
                                plot::TickConfig& ticks, const py::kwargs& kw) {
    for (auto item : kw) {
        auto k = item.first.cast<std::string>();
        py::object v = py::reinterpret_borrow<py::object>(item.second);
        if (k == "rotation") {
            font.rotation = rotationDeg(v) * float(M_PI) / 180.0f;
        } else if (k == "ha" || k == "horizontalalignment") {
            auto s = v.cast<std::string>();
            if (s == "right") font.halign = plot::HAlign::Right;
            else if (s == "left") font.halign = plot::HAlign::Left;
            else font.halign = plot::HAlign::Center;
        } else if (k == "va" || k == "verticalalignment") {
            auto s = v.cast<std::string>();
            if (s == "top") font.valign = plot::VAlign::Top;
            else if (s == "bottom") font.valign = plot::VAlign::Bottom;
            else if (s == "baseline") font.valign = plot::VAlign::Baseline;
            else font.valign = plot::VAlign::Center;
        } else if (k == "fontsize" || k == "size") {
            font.size = fontSizePt(v);
        } else if (k == "color") {
            ticks.labelColor = parseColor(v);
        }
    }
}
} // namespace vpbind

// volcano/plot/RcParams.cpp — rcParam key/value dispatch (split from Rc.cpp)
#include "volcano/plot/Rc.hpp"
#include "RcInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace volcano::plot {

bool applyRcParam(FigureStyle& s, std::string_view key, std::string_view value) {
    key = trim(key);
    value = trim(value);
    if (key.empty() || value.empty()) return false;

    // Strip inline comments after the value ('#') — but not a leading '#'
    // (hex color) or '#' inside quotes, so only strip when preceded by
    // whitespace.
    auto hash = value.find('#');
    while (hash != std::string_view::npos) {
        if (hash > 0 && std::isspace(static_cast<unsigned char>(value[hash - 1]))) {
            value = trim(value.substr(0, hash));
            break;
        }
        hash = value.find('#', hash + 1);
    }

    // ── figure ──
    if (key == "figure.facecolor") {
        auto c = parseColor(value); if (!c) return false; s.faceColor = *c; return true;
    }
    if (key == "axes.facecolor") {
        auto c = parseColor(value); if (!c) return false; s.axesFaceColor = *c; return true;
    }
    if (key == "figure.edgecolor") {
        auto c = parseColor(value); if (!c) return false; s.edgeColor = *c; return true;
    }
    if (key == "figure.dpi" || key == "savefig.dpi") {
        float f; if (!parseFloat(value, f)) return false; s.dpi = f; return true;
    }
    // mpl figure.subplot.* → top-level GridSpec geometry.
    if (key == "figure.subplot.left")   { float f; if (!parseFloat(value, f)) return false; s.subplotLeft = f; return true; }
    if (key == "figure.subplot.right")  { float f; if (!parseFloat(value, f)) return false; s.subplotRight = f; return true; }
    if (key == "figure.subplot.bottom") { float f; if (!parseFloat(value, f)) return false; s.subplotBottom = f; return true; }
    if (key == "figure.subplot.top")    { float f; if (!parseFloat(value, f)) return false; s.subplotTop = f; return true; }
    if (key == "figure.subplot.wspace") { float f; if (!parseFloat(value, f)) return false; s.subplotWspace = f; return true; }
    if (key == "figure.subplot.hspace") { float f; if (!parseFloat(value, f)) return false; s.subplotHspace = f; return true; }

    // ── axes ──
    if (key == "axes.edgecolor" || key == "axes.spines.color") {
        auto c = parseColor(value); if (!c) return false;
        s.xAxis.color = *c; s.yAxis.color = *c; return true;
    }
    if (key == "axes.linewidth") {
        float f; if (!parseFloat(value, f)) return false;
        s.xAxis.lineWidth = f; s.yAxis.lineWidth = f; return true;
    }
    if (key == "axes.grid") {
        if (!isBoolValue(value)) return false;
        s.xAxis.grid = parseBool(value); s.yAxis.grid = s.xAxis.grid; return true;
    }
    if (key == "axes.axisbelow") {
        // 'line' maps to the default grid-below behavior.
        s.axisBelow = (value == "true" || value == "True" ||
                       value == "line" || value == "1"); return true;
    }
    if (key == "axes.labelcolor") {
        auto c = parseColor(value); if (!c) return false;
        s.xAxis.labelColor = *c; s.yAxis.labelColor = *c; return true;
    }
    if (key == "axes.labelsize") {
        float f; if (!parseFontSize(value, s.fontSize, f)) return false;
        s.xAxis.labelFont.size = f; s.yAxis.labelFont.size = f; return true;
    }
    if (key == "axes.labelpad") {
        float f; if (!parseFloat(value, f)) return false;
        s.xAxis.labelPad = f; s.yAxis.labelPad = f; return true;
    }
    if (key == "axes.xmargin" || key == "axes.ymargin") {
        float f; if (!parseFloat(value, f)) return false;
        (key[5] == 'x' ? s.xMargin : s.yMargin) = f; return true;
    }
    if (key == "axes.autolimit_mode") {
        s.autolimitMode = std::string(value); return true;
    }
    if (key == "_internal.classic_mode") {
        if (!isBoolValue(value)) return false;
        s.classicMode = parseBool(value); return true;
    }
    if (key == "axes.prop_cycle") {
        auto cyc = parsePropCycle(value);
        if (cyc.empty()) return false;
        // Mirror color entries into colorCycle for compat.
        s.colorCycle.colors.clear();
        s.propCycle.clear();
        s.propCycle.reserve(cyc.length());
        for (size_t i = 0; i < cyc.length(); ++i) {
            const auto& p = cyc.at(i);
            s.propCycle.push_back(p);
            if (p.color) s.colorCycle.colors.push_back(*p.color);
        }
        return true;
    }
    if (key == "axes.titlesize") {
        float f; if (!parseFontSize(value, s.fontSize, f)) return false;
        s.title.font.size = f; return true;
    }
    if (key == "axes.titleweight" || key == "figure.titleweight") {
        s.title.weight = std::string(value);
        s.title.font.weight = std::string(value); return true;
    }
    if (key == "axes.titlepad") {
        float f; if (!parseFloat(value, f)) return false;
        s.title.pad = f; return true;
    }

    // ── text / font ──
    if (key == "text.color") {
        auto c = parseColor(value); if (!c) return false; s.textColor = *c; return true;
    }
    if (key == "font.family") {
        std::string f(value);
        // font.family may be a list: ['sans-serif'] — take first quoted item.
        auto q1 = f.find_first_of("'\"");
        if (q1 != std::string::npos) {
            auto q2 = f.find(f[q1], q1 + 1);
            if (q2 != std::string::npos) f = f.substr(q1 + 1, q2 - q1 - 1);
        }
        s.fontFamily = f; return true;
    }
    if (key == "font.size") {
        float f; if (!parseFloat(value, f)) return false; s.fontSize = f; return true;
    }

    // ── ticks ──
    if (key == "xtick.direction" || key == "ytick.direction") {
        auto& a = (key[0] == 'x') ? s.xAxis : s.yAxis;
        a.ticks.direction = std::string(value); return true;
    }
    if (key == "xtick.major.size" || key == "ytick.major.size") {
        float f; if (!parseFloat(value, f)) return false;
        (key[0] == 'x' ? s.xAxis : s.yAxis).ticks.majorSize = f; return true;
    }
    if (key == "xtick.minor.size" || key == "ytick.minor.size") {
        float f; if (!parseFloat(value, f)) return false;
        (key[0] == 'x' ? s.xAxis : s.yAxis).ticks.minorSize = f; return true;
    }
    if (key == "xtick.major.width" || key == "ytick.major.width") {
        float f; if (!parseFloat(value, f)) return false;
        (key[0] == 'x' ? s.xAxis : s.yAxis).ticks.majorWidth = f; return true;
    }
    if (key == "xtick.minor.width" || key == "ytick.minor.width") {
        float f; if (!parseFloat(value, f)) return false;
        (key[0] == 'x' ? s.xAxis : s.yAxis).ticks.minorWidth = f; return true;
    }
    if (key == "xtick.labelsize" || key == "ytick.labelsize") {
        float f; if (!parseFontSize(value, s.fontSize, f)) return false;
        (key[0] == 'x' ? s.xAxis : s.yAxis).tickFont.size = f; return true;
    }
    if (key == "xtick.color" || key == "ytick.color") {
        auto c = parseColor(value); if (!c) return false;
        (key[0] == 'x' ? s.xAxis : s.yAxis).labelColor = *c; return true;
    }
    if (key == "xtick.major.pad" || key == "ytick.major.pad") {
        float f; if (!parseFloat(value, f)) return false;
        (key[0] == 'x' ? s.xAxis : s.yAxis).ticks.majorPad = f; return true;
    }
    if (key == "xtick.minor.pad" || key == "ytick.minor.pad") {
        float f; if (!parseFloat(value, f)) return false;
        (key[0] == 'x' ? s.xAxis : s.yAxis).ticks.minorPad = f; return true;
    }
    if (key == "xtick.minor.visible" || key == "ytick.minor.visible") {
        bool on = value == "True" || value == "true" || value == "1" ||
                  value == "on";
        (key[0] == 'x' ? s.xAxis : s.yAxis).ticks.minor = on; return true;
    }
    if (key == "axes.grid.which") {
        s.xAxis.gridWhich = std::string(value);
        s.yAxis.gridWhich = std::string(value); return true;
    }

    // ── ScalarFormatter defaults (axes.formatter.*) ──
    if (key == "axes.formatter.limits") {
        // Value: "[lo, hi]" or "lo, hi" (e.g. "[-7, 7]").
        std::string v(value);
        v.erase(std::remove_if(v.begin(), v.end(),
                    [](char c) { return c == '[' || c == ']' || c == ' '; }),
                v.end());
        auto comma = v.find(',');
        if (comma == std::string::npos) return false;
        s.formatterLimits = {std::stoi(v.substr(0, comma)),
                             std::stoi(v.substr(comma + 1))};
        return true;
    }
    if (key == "axes.formatter.use_mathtext") {
        s.formatterUseMathText = value == "True" || value == "true" ||
                                 value == "1"; return true;
    }
    if (key == "axes.formatter.useoffset") {
        s.formatterUseOffset = value != "False" && value != "false" &&
                               value != "0"; return true;
    }

    // ── grid ──
    if (key == "grid.color") {
        auto c = parseColor(value); if (!c) return false;
        s.xAxis.gridColor = *c; s.yAxis.gridColor = *c; return true;
    }
    if (key == "grid.linewidth") {
        float f; if (!parseFloat(value, f)) return false;
        s.xAxis.gridLineWidth = f; s.yAxis.gridLineWidth = f; return true;
    }
    if (key == "grid.linestyle") {
        s.xAxis.gridLineStyle = std::string(value);
        s.yAxis.gridLineStyle = std::string(value); return true;
    }
    if (key == "grid.alpha") {
        float f; if (!parseFloat(value, f)) return false;
        s.xAxis.gridColor.a = f; s.yAxis.gridColor.a = f; return true;
    }

    // ── lines ──
    if (key == "lines.linewidth") {
        float f; if (!parseFloat(value, f)) return false;
        s.lines.lineWidth = f; return true;
    }
    if (key == "lines.solid_capstyle") {
        s.lines.solidCapStyle = std::string(value); return true;
    }
    if (key == "lines.dash_capstyle") {
        s.lines.dashCapStyle = std::string(value); return true;
    }
    if (key == "lines.solid_joinstyle") {
        s.lines.solidJoinStyle = std::string(value); return true;
    }
    if (key == "lines.dash_joinstyle") {
        s.lines.dashJoinStyle = std::string(value); return true;
    }

    // ── patch ──
    if (key == "patch.linewidth") {
        float f; if (!parseFloat(value, f)) return false;
        s.patch.lineWidth = f; return true;
    }
    if (key == "patch.facecolor") {
        auto c = parseColor(value); if (!c) return false;
        s.patch.faceColor = *c; return true;
    }
    if (key == "patch.edgecolor") {
        auto c = parseColor(value); if (!c) return false;
        s.patch.edgeColor = *c; return true;
    }
    if (key == "patch.force_edgecolor") {
        if (!isBoolValue(value)) return false;
        s.patch.forceEdgeColor = parseBool(value); return true;
    }

    // ── legend ──
    if (key == "legend.frameon") {
        if (!isBoolValue(value)) return false;
        s.legend.frameOn = parseBool(value); return true;
    }
    if (key == "legend.framealpha") {
        // mpl 'None' → the frame draws opaque (no alpha applied).
        if (value == "None" || value == "none") {
            s.legend.frameAlpha = 1.0f; return true;
        }
        float f; if (!parseFloat(value, f)) return false;
        s.legend.frameAlpha = f; return true;
    }
    if (key == "legend.facecolor") {
        // mpl 'inherit' → axes.facecolor.
        if (value == "inherit") { s.legend.faceColor = s.axesFaceColor; return true; }
        auto c = parseColor(value); if (!c) return false;
        s.legend.faceColor = *c; return true;
    }
    if (key == "legend.edgecolor") {
        // mpl 'inherit' → axes.edgecolor.
        if (value == "inherit") { s.legend.edgeColor = s.xAxis.color; return true; }
        auto c = parseColor(value); if (!c) return false;
        s.legend.edgeColor = *c; return true;
    }
    if (key == "legend.numpoints" || key == "legend.scatterpoints" ||
        key == "legend.markerscale" || key == "legend.handleheight" ||
        key == "legend.labelspacing") {
        float f; if (!parseFloat(value, f)) return false;
        if (key == "legend.numpoints")          s.legend.numpoints = int(f);
        else if (key == "legend.scatterpoints") s.legend.scatterpoints = int(f);
        else if (key == "legend.markerscale")   s.legend.markerScale = f;
        else if (key == "legend.handleheight")  s.legend.handleHeight = f;
        else s.legend.labelSpacing = f;
        return true;
    }
    if (key == "legend.fontsize") {
        float f; if (!parseFontSize(value, s.fontSize, f)) return false;
        s.legend.font.size = f; return true;
    }
    if (key == "legend.loc") {
        s.legend.location = std::string(value); return true;
    }
    if (key == "legend.ncols" || key == "legend.ncol") {
        float f; if (!parseFloat(value, f) || f < 1) return false;
        s.legend.ncols = static_cast<int>(f); return true;
    }
    if (key == "legend.title_fontsize") {
        float f; if (!parseFontSize(value, s.fontSize, f)) return false;
        s.legend.titleFont.size = f; return true;
    }
    if (key == "legend.labelcolor") {
        if (value == "inherit" || value == "None" || value == "none") {
            s.legend.labelColor.reset(); return true;
        }
        auto c = parseColor(value); if (!c) return false;
        s.legend.labelColor = *c; return true;
    }
    if (key == "legend.fancybox") {
        if (!isBoolValue(value)) return false;
        s.legend.fancyBox = parseBool(value); return true;
    }
    if (key == "legend.shadow") {
        if (!isBoolValue(value)) return false;
        s.legend.shadow = parseBool(value); return true;
    }
    if (key == "legend.handlelength" || key == "legend.handletextpad" ||
        key == "legend.borderpad" || key == "legend.columnspacing" ||
        key == "legend.borderaxespad") {
        float f; if (!parseFloat(value, f)) return false;
        if (key == "legend.handlelength")      s.legend.handleLength = f;
        else if (key == "legend.handletextpad")   s.legend.handleTextPad = f;
        else if (key == "legend.borderpad")       s.legend.borderPad = f;
        else if (key == "legend.columnspacing")   s.legend.columnSpacing = f;
        else s.legend.borderAxesPad = f;
        return true;
    }

    // ── image ──
    if (key == "image.cmap") {
        s.colorbar.colormap = std::string(value); return true;
    }

    return false;
}
} // namespace volcano::plot

// volcano/plot/Style.cpp — matplotlib-style presets
// Implements all matplotlib built-in style sheets by translating the
// rcParams from the .mplstyle files into FigureStyle structs.
#include "volcano/plot/Style.hpp"
#include "volcano/plot/Colormap.hpp"
#include "StyleInternal.hpp"

#include <algorithm>
#include <cstring>

namespace volcano::plot {

namespace {

/// Set seaborn common parameters (shared by all seaborn variants).
/// Matches the "Seaborn common parameters" block of mpl's seaborn-v0_8-*
/// .mplstyle files: no font sizes, no line widths, no palette, no tick
/// sizes (those live in the variant/context blocks).
void seabornCommon(FigureStyle& s) {
    s.styleName = "seaborn";
    s.faceColor = Color::white();
    s.textColor = gray(0.15f);
    s.axisBelow = true;
    s.fontFamily = "sans-serif";
    s.xAxis.labelColor = gray(0.15f);
    s.yAxis.labelColor = gray(0.15f);
    s.xAxis.color = gray(0.15f);
    s.yAxis.color = gray(0.15f);
    // mpl xtick.color/ytick.color: .15 (tick marks + tick labels).
    s.xAxis.ticks.labelColor = gray(0.15f);
    s.yAxis.ticks.labelColor = gray(0.15f);
    s.xAxis.ticks.direction = "out";
    s.yAxis.ticks.direction = "out";
    s.legend.frameOn = false;
    s.lines.solidCapStyle = "round";
}

/// Apply seaborn context scaling (paper/notebook/talk/poster).
void seabornContext(FigureStyle& s, float scale) {
    s.xAxis.labelFont.size = 11.0f * scale;
    s.yAxis.labelFont.size = 11.0f * scale;
    s.title.font.size = 12.0f * scale;
    s.xAxis.tickFont.size = 10.0f * scale;
    s.yAxis.tickFont.size = 10.0f * scale;
    s.legend.font.size = 10.0f * scale;
    s.xAxis.gridLineWidth = 1.0f * scale;
    s.yAxis.gridLineWidth = 1.0f * scale;
    s.lines.lineWidth = 1.75f * scale;
    s.patch.lineWidth = 0.3f * scale;
    s.xAxis.ticks.majorWidth = 1.0f * scale;
    s.yAxis.ticks.majorWidth = 1.0f * scale;
    s.xAxis.ticks.minorWidth = 0.5f * scale;
    s.yAxis.ticks.minorWidth = 0.5f * scale;
    // mpl context sheets also set xtick.major.pad / ytick.major.pad: 7*s.
    s.xAxis.ticks.majorPad = 7.0f * scale;
    s.yAxis.ticks.majorPad = 7.0f * scale;
}
} // namespace

namespace styles {

// ─── seaborn variants ─────────────────────────────────────────────────────

FigureStyle seabornStyle() {
    // default seaborn = darkgrid + deep palette + notebook context
    FigureStyle s;
    seabornCommon(s);
    s.styleName = "seaborn-v0_8";
    // darkgrid
    s.xAxis.grid = true;
    s.yAxis.grid = true;
    s.xAxis.gridColor = Color::white();
    s.yAxis.gridColor = Color::white();
    s.xAxis.gridLineWidth = 1.0f;
    s.yAxis.gridLineWidth = 1.0f;
    s.xAxis.gridLineStyle = "-";
    s.yAxis.gridLineStyle = "-";
    // axes.facecolor = EAEAF2 (light gray-blue); figure stays white.
    s.axesFaceColor = hex("EAEAF2");
    s.xAxis.color = Color::white();
    s.yAxis.color = Color::white();
    s.xAxis.lineWidth = 0.0f;
    s.yAxis.lineWidth = 0.0f;
    s.xAxis.ticks.majorSize = 0;
    s.yAxis.ticks.majorSize = 0;
    s.xAxis.ticks.minorSize = 0;
    s.yAxis.ticks.minorSize = 0;
    // deep palette
    s.colorCycle.colors = {
        hex("4C72B0"), hex("55A868"), hex("C44E52"), hex("8172B2"),
        hex("CCB974"), hex("64B5CD"),
    };
    s.patch.faceColor = hex("4C72B0");
    seabornContext(s, 1.0f); // notebook
    return s;
}

FigureStyle seabornDarkgrid() {
    // mpl seaborn-v0_8-darkgrid.mplstyle: common + darkgrid block only —
    // no palette (default prop_cycle) and no context (default font sizes).
    FigureStyle s;
    seabornCommon(s);
    s.styleName = "seaborn-v0_8-darkgrid";
    s.xAxis.grid = true;
    s.yAxis.grid = true;
    s.xAxis.gridColor = Color::white();
    s.yAxis.gridColor = Color::white();
    s.xAxis.gridLineStyle = "-";
    s.yAxis.gridLineStyle = "-";
    s.axesFaceColor = hex("EAEAF2");
    s.xAxis.color = Color::white();
    s.yAxis.color = Color::white();
    s.xAxis.lineWidth = 0.0f;
    s.yAxis.lineWidth = 0.0f;
    s.xAxis.ticks.majorSize = 0;
    s.yAxis.ticks.majorSize = 0;
    s.xAxis.ticks.minorSize = 0;
    s.yAxis.ticks.minorSize = 0;
    return s;
}

FigureStyle seabornWhitegrid() {
    FigureStyle s;
    seabornCommon(s);
    s.styleName = "seaborn-v0_8-whitegrid";
    s.xAxis.grid = true;
    s.yAxis.grid = true;
    s.axesFaceColor = Color::white();
    s.xAxis.color = gray(0.8f);
    s.yAxis.color = gray(0.8f);
    s.xAxis.lineWidth = 1.0f;
    s.yAxis.lineWidth = 1.0f;
    s.xAxis.gridColor = gray(0.8f);
    s.yAxis.gridColor = gray(0.8f);
    s.xAxis.gridLineWidth = 1.0f;
    s.yAxis.gridLineWidth = 1.0f;
    s.xAxis.ticks.majorSize = 0;
    s.yAxis.ticks.majorSize = 0;
    s.xAxis.ticks.minorSize = 0;
    s.yAxis.ticks.minorSize = 0;
    return s;
}

FigureStyle seabornDark() {
    FigureStyle s;
    seabornCommon(s);
    s.styleName = "seaborn-v0_8-dark";
    s.xAxis.grid = false;
    s.yAxis.grid = false;
    s.axesFaceColor = hex("EAEAF2");
    s.xAxis.color = Color::white();
    s.yAxis.color = Color::white();
    s.xAxis.lineWidth = 0.0f;
    s.yAxis.lineWidth = 0.0f;
    s.xAxis.ticks.majorSize = 0;
    s.yAxis.ticks.majorSize = 0;
    s.xAxis.ticks.minorSize = 0;
    s.yAxis.ticks.minorSize = 0;
    return s;
}

FigureStyle seabornWhite() {
    FigureStyle s;
    seabornCommon(s);
    s.styleName = "seaborn-v0_8-white";
    s.xAxis.grid = false;
    s.yAxis.grid = false;
    s.axesFaceColor = Color::white();
    s.xAxis.color = gray(0.15f);
    s.yAxis.color = gray(0.15f);
    s.xAxis.lineWidth = 1.25f;
    s.yAxis.lineWidth = 1.25f;
    s.xAxis.ticks.majorSize = 0;
    s.yAxis.ticks.majorSize = 0;
    s.xAxis.ticks.minorSize = 0;
    s.yAxis.ticks.minorSize = 0;
    return s;
}

FigureStyle seabornTicks() {
    FigureStyle s = seabornWhite();
    s.styleName = "seaborn-v0_8-ticks";
    s.xAxis.ticks.majorSize = 6;
    s.yAxis.ticks.majorSize = 6;
    s.xAxis.ticks.minorSize = 3;
    s.yAxis.ticks.minorSize = 3;
    return s;
}

// mpl context sheets (paper/notebook/talk/poster) are pure deltas on top
// of the current params — they set only font/line/tick metrics.
FigureStyle seabornPaper(const FigureStyle& base) {
    FigureStyle s = base;
    s.styleName = "seaborn-v0_8-paper";
    seabornContext(s, 0.8f);
    return s;
}

FigureStyle seabornNotebook(const FigureStyle& base) {
    FigureStyle s = base;
    s.styleName = "seaborn-v0_8-notebook";
    seabornContext(s, 1.0f);
    return s;
}

FigureStyle seabornTalk(const FigureStyle& base) {
    FigureStyle s = base;
    s.styleName = "seaborn-v0_8-talk";
    seabornContext(s, 1.3f);
    return s;
}

FigureStyle seabornPoster(const FigureStyle& base) {
    FigureStyle s = base;
    s.styleName = "seaborn-v0_8-poster";
    seabornContext(s, 1.6f);
    return s;
}

// ─── seaborn palettes (color-only overrides) ──────────────────────────────
// mpl palette sheets (bright/colorblind/dark-palette/deep/muted/pastel)
// set only axes.prop_cycle + patch.facecolor — pure deltas on `base`.

FigureStyle seabornBright(const FigureStyle& base) {
    FigureStyle s = base;
    s.styleName = "seaborn-v0_8-bright";
    s.colorCycle.colors = {
        hex("003FFF"), hex("03ED3A"), hex("E8000B"), hex("8A2BE2"),
        hex("FFC400"), hex("00D7FF"),
    };
    s.patch.faceColor = hex("003FFF");
    return s;
}

FigureStyle seabornColorblind(const FigureStyle& base) {
    FigureStyle s = base;
    s.styleName = "seaborn-v0_8-colorblind";
    s.colorCycle.colors = {
        hex("0072B2"), hex("009E73"), hex("D55E00"), hex("CC79A7"),
        hex("F0E442"), hex("56B4E9"),
    };
    s.patch.faceColor = hex("0072B2");
    return s;
}

FigureStyle seabornDarkPalette(const FigureStyle& base) {
    FigureStyle s = base;
    s.styleName = "seaborn-v0_8-dark-palette";
    s.colorCycle.colors = {
        hex("001C7F"), hex("017517"), hex("8C0900"), hex("7600A1"),
        hex("B8860B"), hex("006374"),
    };
    s.patch.faceColor = hex("001C7F");
    return s;
}

FigureStyle seabornDeep(const FigureStyle& base) {
    FigureStyle s = base;
    s.styleName = "seaborn-v0_8-deep";
    s.colorCycle.colors = {
        hex("4C72B0"), hex("55A868"), hex("C44E52"), hex("8172B2"),
        hex("CCB974"), hex("64B5CD"),
    };
    s.patch.faceColor = hex("4C72B0");
    return s;
}

FigureStyle seabornMuted(const FigureStyle& base) {
    FigureStyle s = base;
    s.styleName = "seaborn-v0_8-muted";
    s.colorCycle.colors = {
        hex("4878CF"), hex("6ACC65"), hex("D65F5F"), hex("B47CC7"),
        hex("C4AD66"), hex("77BEDB"),
    };
    s.patch.faceColor = hex("4878CF");
    return s;
}

FigureStyle seabornPastel(const FigureStyle& base) {
    FigureStyle s = base;
    s.styleName = "seaborn-v0_8-pastel";
    s.colorCycle.colors = {
        hex("92C6FF"), hex("97F0AA"), hex("FF9F9A"), hex("D0BBFF"),
        hex("FFFEA3"), hex("B0E0E6"),
    };
    s.patch.faceColor = hex("92C6FF");
    return s;
}

} // namespace styles

} // namespace volcano::plot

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

/// matplotlib tab10 palette (the default color cycle).
const std::vector<Color>& tab10() {
    static const std::vector<Color> c = {
        Color::fromRgba8(31, 119, 180),   // C0 blue
        Color::fromRgba8(255, 127, 14),   // C1 orange
        Color::fromRgba8(44, 160, 44),    // C2 green
        Color::fromRgba8(214, 39, 40),    // C3 red
        Color::fromRgba8(148, 103, 189),  // C4 purple
        Color::fromRgba8(140, 86, 75),    // C5 brown
        Color::fromRgba8(227, 119, 194),  // C6 pink
        Color::fromRgba8(127, 127, 127),  // C7 gray
        Color::fromRgba8(188, 189, 34),   // C8 olive
        Color::fromRgba8(23, 190, 207),   // C9 cyan
    };
    return c;
}
} // namespace

const std::vector<Color>& defaultPropCycle() { return tab10(); }

namespace styles {

// ─── default ──────────────────────────────────────────────────────────────
FigureStyle defaultStyle() {
    FigureStyle s;
    s.styleName = "default";
    s.faceColor = Color::white();
    s.edgeColor = Color::white();
    s.textColor = Color::black();
    s.axisBelow = false;
    s.fontSize = 10.0f;
    s.fontFamily = "sans-serif";
    s.colorCycle.colors = tab10();
    s.xAxis.color = Color::black();
    s.yAxis.color = Color::black();
    s.xAxis.lineWidth = 0.8f;
    s.yAxis.lineWidth = 0.8f;
    s.xAxis.grid = false;
    s.yAxis.grid = false;
    s.xAxis.gridColor = Color::fromRgba8(176, 176, 176);
    s.yAxis.gridColor = Color::fromRgba8(176, 176, 176);
    s.xAxis.gridLineWidth = 0.8f;
    s.yAxis.gridLineWidth = 0.8f;
    s.xAxis.labelColor = Color::black();
    s.yAxis.labelColor = Color::black();
    s.xAxis.ticks.direction = "out";
    s.yAxis.ticks.direction = "out";
    // mpl rcParams: xtick/ytick.labelsize='medium' (font.size=10),
    // axes.labelsize='medium', axes.titlesize='large' (12).
    s.xAxis.tickFont.size = 10.0f;
    s.yAxis.tickFont.size = 10.0f;
    s.xAxis.labelFont.size = 10.0f;
    s.yAxis.labelFont.size = 10.0f;
    s.title.font.size = 12.0f;
    s.lines.lineWidth = 1.5f;
    s.lines.solidCapStyle = "projecting";
    s.lines.dashCapStyle = "butt";
    s.patch.faceColor = hex("1F77B4"); // tab:blue
    s.patch.edgeColor = Color::black();
    s.patch.lineWidth = 1.0f;
    s.legend.frameOn = true;
    // mpl legend.facecolor 'inherit' → axes.facecolor (white); the
    // frame's alpha comes from legend.framealpha (0.8) at draw time.
    // mpl legend.edgecolor '0.8' → #ccc (LegendStyle default).
    s.legend.faceColor = Color::white();
    return s;
}

// ─── classic ──────────────────────────────────────────────────────────────
FigureStyle classicStyle() {
    FigureStyle s;
    s.styleName = "classic";
    s.faceColor = Color::white();
    s.edgeColor = Color::white();
    s.textColor = Color::black();
    s.axisBelow = false;
    s.fontSize = 12.0f;
    s.fontFamily = "sans-serif";
    // mpl classic prop_cycle: 'bgrcmyk' single-letter mpl1.x colors.
    s.colorCycle.colors = {
        hex("0000FF"), hex("008000"), hex("FF0000"), hex("00BFBF"),
        hex("BF00BF"), hex("BFBF00"), hex("000000"),
    };
    s.xAxis.color = Color::black();
    s.yAxis.color = Color::black();
    s.xAxis.lineWidth = 1.0f;
    s.yAxis.lineWidth = 1.0f;
    s.xAxis.grid = false;
    s.yAxis.grid = false;
    s.xAxis.gridColor = Color::black();
    s.yAxis.gridColor = Color::black();
    s.xAxis.gridLineWidth = 0.5f;
    s.yAxis.gridLineWidth = 0.5f;
    s.xAxis.labelColor = Color::black();
    s.yAxis.labelColor = Color::black();
    s.xAxis.ticks.direction = "in";
    s.yAxis.ticks.direction = "in";
    // mpl classic: xtick/ytick.major.size 4, minor 2, width 0.5, pad 4;
    // labelsize 'medium'=12, titlesize 'large'=14.4, legend 'large'.
    s.xAxis.ticks.majorSize = 4.0f;
    s.yAxis.ticks.majorSize = 4.0f;
    s.xAxis.ticks.minorSize = 2.0f;
    s.yAxis.ticks.minorSize = 2.0f;
    s.xAxis.ticks.majorWidth = 0.5f;
    s.yAxis.ticks.majorWidth = 0.5f;
    s.xAxis.ticks.minorWidth = 0.5f;
    s.yAxis.ticks.minorWidth = 0.5f;
    s.xAxis.ticks.majorPad = 4.0f;
    s.yAxis.ticks.majorPad = 4.0f;
    s.xAxis.ticks.minorPad = 4.0f;
    s.yAxis.ticks.minorPad = 4.0f;
    s.xAxis.tickFont.size = 12.0f;
    s.yAxis.tickFont.size = 12.0f;
    s.xAxis.labelFont.size = 12.0f;
    s.yAxis.labelFont.size = 12.0f;
    s.title.font.size = 14.4f;
    s.legend.font.size = 14.4f;
    s.lines.lineWidth = 1.0f;
    s.lines.solidCapStyle = "projecting";
    s.lines.dashCapStyle = "butt";
    s.lines.solidJoinStyle = "round";
    s.lines.dashJoinStyle = "round";
    s.patch.faceColor = hex("0000FF"); // blue
    s.patch.edgeColor = Color::black();
    s.patch.lineWidth = 1.0f;
    s.patch.forceEdgeColor = true;
    // mpl classic: axes.xmargin/ymargin 0 + axes.autolimit_mode
    // 'round_numbers' (view limits snap to outer edge ticks) and
    // _internal.classic_mode (locator steps [1,2,5,10], scatter
    // margins restore).
    s.xMargin = 0.0f;
    s.yMargin = 0.0f;
    s.autolimitMode = "round_numbers";
    s.classicMode = true;
    // mpl classic figure.subplot.bottom/top: 0.1/0.9.
    s.subplotBottom = 0.1f;
    s.subplotTop = 0.9f;
    // mpl classic: axes.formatter.limits [-7,7], image.cmap jet,
    // axes.titlepad/labelpad 5.
    s.formatterLimits = {-7, 7};
    s.colorbar.colormap = "jet";
    s.title.pad = 5.0f;
    s.xAxis.labelPad = 5.0f;
    s.yAxis.labelPad = 5.0f;
    s.legend.frameOn = true;
    // mpl classic legend: fancybox off, loc 'upper right', numpoints 2,
    // facecolor/edgecolor 'inherit' → axes.facecolor w / axes.edgecolor
    // k, framealpha None → opaque.
    s.legend.fancyBox = false;
    s.legend.location = "upper right";
    s.legend.numpoints = 2;
    s.legend.scatterpoints = 3;
    s.legend.faceColor = Color::white();
    s.legend.edgeColor = Color::black();
    s.legend.frameAlpha = 1.0f;
    // mpl classic grid.linestyle ':' (grid off by default).
    s.xAxis.gridLineStyle = ":";
    s.yAxis.gridLineStyle = ":";
    return s;
}

// ─── ggplot ───────────────────────────────────────────────────────────────
FigureStyle ggplotStyle() {
    FigureStyle s;
    s.styleName = "ggplot";
    s.faceColor = Color::white();
    s.edgeColor = gray(0.50f);
    s.textColor = Color::black();
    s.axisBelow = true;
    s.fontSize = 10.0f;
    s.fontFamily = "sans-serif";
    s.colorCycle.colors = {
        hex("E24A33"), hex("348ABD"), hex("988ED5"), hex("777777"),
        hex("FBC15E"), hex("8EBA42"), hex("FFB5B8"),
    };
    s.axesFaceColor = hex("E5E5E5");
    s.xAxis.color = Color::white();   // axes.edgecolor
    s.yAxis.color = Color::white();
    // mpl ggplot: xtick.color/ytick.color = 555555 (tick marks stay
    // visible while the spines are white).
    s.xAxis.tickColor = hex("555555");
    s.yAxis.tickColor = hex("555555");
    s.xAxis.lineWidth = 1.0f;
    s.yAxis.lineWidth = 1.0f;
    s.xAxis.grid = true;
    s.yAxis.grid = true;
    s.xAxis.gridColor = Color::white();
    s.yAxis.gridColor = Color::white();
    s.xAxis.gridLineWidth = 1.0f;
    s.yAxis.gridLineWidth = 1.0f;
    s.xAxis.gridLineStyle = "-";
    s.yAxis.gridLineStyle = "-";
    s.xAxis.labelColor = hex("555555");
    s.yAxis.labelColor = hex("555555");
    s.xAxis.ticks.direction = "out";
    s.yAxis.ticks.direction = "out";
    // mpl ggplot: xtick.color/ytick.color 555555, axes.labelsize 'large'=12.
    s.xAxis.ticks.labelColor = hex("555555");
    s.yAxis.ticks.labelColor = hex("555555");
    s.xAxis.labelFont.size = 12.0f;
    s.yAxis.labelFont.size = 12.0f;
    s.title.font.size = 18.0f; // mpl: axes.titlesize 'x-large'
    s.lines.lineWidth = 1.5f;
    s.patch.faceColor = hex("348ABD");
    s.patch.edgeColor = hex("EEEEEE");
    s.patch.lineWidth = 0.5f;
    s.legend.frameOn = true;
    // mpl legend.facecolor 'inherit' → axes.facecolor (E5E5E5).
    s.legend.faceColor = hex("E5E5E5");
    return s;
}

// ─── dark_background ──────────────────────────────────────────────────────
FigureStyle darkBackground() {
    FigureStyle s;
    s.styleName = "dark_background";
    s.faceColor = Color::black();
    s.axesFaceColor = Color::black();
    s.edgeColor = Color::black();
    s.textColor = Color::white();
    s.axisBelow = false;
    s.colorCycle.colors = {
        hex("8dd3c7"), hex("feffb3"), hex("bfbbd9"), hex("fa8174"),
        hex("81b1d2"), hex("fdb462"), hex("b3de69"), hex("bc82bd"),
        hex("ccebc4"), hex("ffed6f"),
    };
    s.xAxis.color = Color::white();
    s.yAxis.color = Color::white();
    s.xAxis.lineWidth = 0.8f;
    s.yAxis.lineWidth = 0.8f;
    s.xAxis.grid = false;
    s.yAxis.grid = false;
    s.xAxis.gridColor = Color::white();
    s.yAxis.gridColor = Color::white();
    s.xAxis.labelColor = Color::white();
    s.yAxis.labelColor = Color::white();
    s.xAxis.ticks.direction = "out";
    s.yAxis.ticks.direction = "out";
    s.title.color = Color::white();
    s.lines.lineWidth = 1.5f;
    s.lines.solidCapStyle = "projecting";
    s.patch.faceColor = hex("8dd3c7");
    s.patch.edgeColor = Color::white();
    // mpl dark_background doesn't set legend colors: facecolor
    // 'inherit' → axes.facecolor (black), edgecolor '0.8' (#ccc).
    s.legend.faceColor = Color::black();
    s.legend.frameOn = true;
    return s;
}

// ─── grayscale ────────────────────────────────────────────────────────────
FigureStyle grayscaleStyle() {
    FigureStyle s = defaultStyle();
    s.styleName = "grayscale";
    // mpl: axes.facecolor white; figure.facecolor 0.75 is overridden by
    // savefig.facecolor white on save — the rendered PNG is all-white.
    s.faceColor = Color::white();
    s.axesFaceColor = Color::white();
    s.edgeColor = Color::white();
    s.textColor = Color::black();
    s.colorCycle.colors = {
        gray(0.00f), gray(0.40f), gray(0.60f), gray(0.70f),
    };
    s.xAxis.color = Color::black();
    s.yAxis.color = Color::black();
    s.xAxis.gridColor = Color::black();
    s.yAxis.gridColor = Color::black();
    s.xAxis.labelColor = Color::black();
    s.yAxis.labelColor = Color::black();
    s.patch.faceColor = gray(0.5f);
    s.patch.edgeColor = Color::black();
    return s;
}

// ─── byName ───────────────────────────────────────────────────────────────
// mpl styles are sparse rcParam dicts applied over the current params.
// Complete sheets (ggplot, dark_background, ...) fully rewrite the style;
// palette/context sheets (seaborn-v0_8-deep, -talk, tableau-colorblind10,
// petroff*, fast, xkcd) are deltas applied on top of the current style.
namespace {
template<FigureStyle (*F)()>
FigureStyle applySheet(const FigureStyle&) { return F(); }
} // namespace

StyleSheet byName(const std::string& name) {
    if (name == "default") return &applySheet<defaultStyle>;
    if (name == "classic") return &applySheet<classicStyle>;
    if (name == "ggplot") return &applySheet<ggplotStyle>;
    if (name == "seaborn" || name == "seaborn-v0_8") return &applySheet<seabornStyle>;
    if (name == "seaborn-v0_8-darkgrid" || name == "seaborn-darkgrid") return &applySheet<seabornDarkgrid>;
    if (name == "seaborn-v0_8-whitegrid" || name == "seaborn-whitegrid") return &applySheet<seabornWhitegrid>;
    if (name == "seaborn-v0_8-dark" || name == "seaborn-dark") return &applySheet<seabornDark>;
    if (name == "seaborn-v0_8-white" || name == "seaborn-white") return &applySheet<seabornWhite>;
    if (name == "seaborn-v0_8-ticks" || name == "seaborn-ticks") return &applySheet<seabornTicks>;
    if (name == "seaborn-v0_8-paper" || name == "seaborn-paper") return seabornPaper;
    if (name == "seaborn-v0_8-notebook" || name == "seaborn-notebook") return seabornNotebook;
    if (name == "seaborn-v0_8-talk" || name == "seaborn-talk") return seabornTalk;
    if (name == "seaborn-v0_8-poster" || name == "seaborn-poster") return seabornPoster;
    if (name == "seaborn-v0_8-bright" || name == "seaborn-bright") return seabornBright;
    if (name == "seaborn-v0_8-colorblind" || name == "seaborn-colorblind") return seabornColorblind;
    if (name == "seaborn-v0_8-dark-palette" || name == "seaborn-dark-palette") return seabornDarkPalette;
    if (name == "seaborn-v0_8-deep" || name == "seaborn-deep") return seabornDeep;
    if (name == "seaborn-v0_8-muted" || name == "seaborn-muted") return seabornMuted;
    if (name == "seaborn-v0_8-pastel" || name == "seaborn-pastel") return seabornPastel;
    if (name == "dark_background") return &applySheet<darkBackground>;
    if (name == "grayscale") return &applySheet<grayscaleStyle>;
    if (name == "bmh") return &applySheet<bmhStyle>;
    if (name == "fivethirtyeight") return &applySheet<fivethirtyeightStyle>;
    if (name == "Solarize_Light2") return &applySheet<solarizeLight2Style>;
    if (name == "fast") return fastStyle;
    if (name == "tableau-colorblind10") return tableauColorblind10;
    if (name == "petroff6") return petroff6Style;
    if (name == "petroff8") return petroff8Style;
    if (name == "petroff10") return petroff10Style;
    if (name == "xkcd") return xkcdStyle;
    return nullptr;
}

} // namespace styles

FigureStyle& FigureStyle::colorblindSafe() {
    colorCycle.colors = colormaps::okabe_ito().stops;
    for (auto& p : propCycle) p.color.reset();
    return *this;
}

} // namespace volcano::plot

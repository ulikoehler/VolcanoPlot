// volcano/plot/Style.cpp — matplotlib-style presets
// Implements all matplotlib built-in style sheets by translating the
// rcParams from the .mplstyle files into FigureStyle structs.
#include "volcano/plot/Style.hpp"
#include "volcano/plot/Colormap.hpp"
#include "StyleInternal.hpp"

#include <algorithm>
#include <cstring>

namespace volcano::plot {

namespace styles {

// ─── bmh ──────────────────────────────────────────────────────────────────
FigureStyle bmhStyle() {
    FigureStyle s;
    s.styleName = "bmh";
    s.axesFaceColor = hex("EEEEEE");
    s.edgeColor = Color::white();
    s.textColor = Color::black();
    s.axisBelow = false;
    s.colorCycle.colors = {
        hex("348ABD"), hex("A60628"), hex("7A68A6"), hex("467821"),
        hex("D55E00"), hex("CC79A7"), hex("56B4E9"), hex("009E73"),
        hex("F0E442"), hex("0072B2"),
    };
    s.xAxis.color = hex("BCBCBC");
    s.yAxis.color = hex("BCBCBC");
    s.xAxis.lineWidth = 0.8f;
    s.yAxis.lineWidth = 0.8f;
    s.xAxis.grid = true;
    s.yAxis.grid = true;
    s.xAxis.gridColor = hex("B2B2B2");
    s.yAxis.gridColor = hex("B2B2B2");
    s.xAxis.gridLineWidth = 0.5f;
    s.yAxis.gridLineWidth = 0.5f;
    s.xAxis.gridLineStyle = "--";
    s.yAxis.gridLineStyle = "--";
    s.xAxis.ticks.direction = "in";
    s.yAxis.ticks.direction = "in";
    s.lines.lineWidth = 2.0f;
    s.patch.faceColor = hex("0000FF"); // mpl patch.facecolor: blue
    s.patch.edgeColor = hex("EEEEEE");
    s.patch.lineWidth = 0.5f;
    s.legend.frameOn = true;
    // mpl legend.facecolor 'inherit' → axes.facecolor (EEEEEE).
    s.legend.faceColor = hex("EEEEEE");
    // mpl axes.titlesize 'x-large'=1.44*10, axes.labelsize 'large'=1.2*10.
    s.title.font.size = 14.4f;
    s.xAxis.labelFont.size = 12.0f;
    s.yAxis.labelFont.size = 12.0f;
    return s;
}

// ─── fivethirtyeight ──────────────────────────────────────────────────────
FigureStyle fivethirtyeightStyle() {
    FigureStyle s;
    s.styleName = "fivethirtyeight";
    s.faceColor = hex("F0F0F0");
    s.axesFaceColor = hex("F0F0F0");
    s.edgeColor = hex("F0F0F0");
    s.textColor = Color::black();
    s.axisBelow = true;
    s.fontSize = 14.0f;
    s.colorCycle.colors = {
        hex("008fd5"), hex("fc4f30"), hex("e5ae38"), hex("6d904f"),
        hex("8b8b8b"), hex("810f7c"),
    };
    s.xAxis.color = hex("F0F0F0");
    s.yAxis.color = hex("F0F0F0");
    s.xAxis.lineWidth = 3.0f;
    s.yAxis.lineWidth = 3.0f;
    s.xAxis.grid = true;
    s.yAxis.grid = true;
    s.xAxis.gridColor = hex("CBCBCB");
    s.yAxis.gridColor = hex("CBCBCB");
    s.xAxis.gridLineWidth = 1.0f;
    s.yAxis.gridLineWidth = 1.0f;
    s.xAxis.gridLineStyle = "-";
    s.yAxis.gridLineStyle = "-";
    s.xAxis.ticks.majorSize = 0;
    s.yAxis.ticks.majorSize = 0;
    s.xAxis.ticks.minorSize = 0;
    s.yAxis.ticks.minorSize = 0;
    s.lines.lineWidth = 4.0f;
    s.lines.solidCapStyle = "butt";
    s.patch.edgeColor = hex("F0F0F0");
    s.patch.lineWidth = 0.5f;
    s.legend.frameOn = true;
    // mpl legend.facecolor 'inherit' → axes.facecolor (F0F0F0).
    s.legend.faceColor = hex("F0F0F0");
    // mpl figure.subplot.* (top stays at the 0.88 default).
    s.subplotLeft = 0.08f;
    s.subplotRight = 0.95f;
    s.subplotBottom = 0.07f;
    // mpl: axes.titlesize 'x-large'=1.44*font.size(14), labelsize 'large',
    // tick labels 'medium'=font.size.
    s.title.font.size = 20.16f;
    s.xAxis.labelFont.size = 16.8f;
    s.yAxis.labelFont.size = 16.8f;
    s.xAxis.tickFont.size = 14.0f;
    s.yAxis.tickFont.size = 14.0f;
    return s;
}

// ─── Solarize_Light2 ──────────────────────────────────────────────────────
FigureStyle solarizeLight2Style() {
    FigureStyle s;
    s.styleName = "Solarize_Light2";
    // mpl: figure.facecolor FDF6E3, axes.facecolor EEE8D5.
    s.faceColor = hex("FDF6E3");
    s.axesFaceColor = hex("EEE8D5");
    s.textColor = hex("657B83");
    s.axisBelow = true;
    s.colorCycle.colors = {
        hex("268BD2"), hex("2AA198"), hex("859900"), hex("B58900"),
        hex("CB4B16"), hex("DC322F"), hex("D33682"), hex("6C71C4"),
    };
    s.xAxis.color = hex("EEE8D5");
    s.yAxis.color = hex("EEE8D5");
    s.xAxis.lineWidth = 0.8f;
    s.yAxis.lineWidth = 0.8f;
    s.xAxis.grid = true;
    s.yAxis.grid = true;
    s.xAxis.gridColor = hex("FDF6E3");
    s.yAxis.gridColor = hex("FDF6E3");
    s.xAxis.gridLineWidth = 1.0f;
    s.yAxis.gridLineWidth = 1.0f;
    s.xAxis.gridLineStyle = "-";
    s.yAxis.gridLineStyle = "-";
    s.xAxis.labelColor = hex("657B83");
    s.yAxis.labelColor = hex("657B83");
    s.xAxis.ticks.direction = "out";
    s.yAxis.ticks.direction = "out";
    // mpl xtick.color/ytick.color: 657b83.
    s.xAxis.ticks.labelColor = hex("657B83");
    s.yAxis.ticks.labelColor = hex("657B83");
    s.title.font.size = 16.0f;
    s.title.color = hex("657B83");
    s.lines.lineWidth = 2.0f;
    s.lines.solidCapStyle = "butt";
    s.patch.faceColor = hex("268BD2");
    s.patch.edgeColor = hex("EEE8D5");
    // mpl legend.facecolor 'inherit' → axes.facecolor (EEE8D5).
    s.legend.faceColor = hex("EEE8D5");
    return s;
}

// ─── fast ─────────────────────────────────────────────────────────────────
FigureStyle fastStyle(const FigureStyle& base) {
    // mpl's fast.mplstyle only sets path.simplify/path.simplify_threshold
    // and agg.path.chunksize — rendering optimizations not represented as
    // style params here. Pure delta on `base`, matching mpl semantics.
    FigureStyle s = base;
    s.styleName = "fast";
    return s;
}

// ─── tableau-colorblind10 ─────────────────────────────────────────────────
FigureStyle tableauColorblind10(const FigureStyle& base) {
    FigureStyle s = base;
    s.styleName = "tableau-colorblind10";
    s.colorCycle.colors = {
        hex("006BA4"), hex("FF800E"), hex("ABABAB"), hex("595959"),
        hex("5F9ED1"), hex("C85200"), hex("898989"), hex("A2C8EC"),
        hex("FFBC79"), hex("CFCFCF"),
    };
    s.patch.faceColor = hex("006BA4");
    return s;
}

// ─── petroff6 ─────────────────────────────────────────────────────────────
FigureStyle petroff6Style(const FigureStyle& base) {
    FigureStyle s = base;
    s.styleName = "petroff6";
    s.colorCycle.colors = {
        hex("5790fc"), hex("f89c20"), hex("e42536"), hex("964a8b"),
        hex("9c9ca1"), hex("7a21dd"),
    };
    s.patch.faceColor = hex("5790fc");
    return s;
}

// ─── petroff8 ─────────────────────────────────────────────────────────────
FigureStyle petroff8Style(const FigureStyle& base) {
    FigureStyle s = base;
    s.styleName = "petroff8";
    s.colorCycle.colors = {
        hex("1845fb"), hex("ff5e02"), hex("c91f16"), hex("c849a9"),
        hex("adad7d"), hex("86c8dd"), hex("578dff"), hex("656364"),
    };
    s.patch.faceColor = hex("1845fb");
    return s;
}

// ─── petroff10 ────────────────────────────────────────────────────────────
FigureStyle petroff10Style(const FigureStyle& base) {
    FigureStyle s = base;
    s.styleName = "petroff10";
    s.colorCycle.colors = {
        hex("3f90da"), hex("ffa90e"), hex("bd1f01"), hex("94a4a2"),
        hex("832db6"), hex("a96b59"), hex("e76300"), hex("b9ac70"),
        hex("717581"), hex("92dadd"),
    };
    s.patch.faceColor = hex("3f90da");
    return s;
}

// ─── xkcd ─────────────────────────────────────────────────────────────────
FigureStyle xkcdStyle(const FigureStyle& base) {
    // Captures the rcParams portion of plt.xkcd(): hand-drawn-looking font,
    // larger sizes, thicker spines. The actual path-sketch wobble
    // (path.sketch) is a renderer feature, not a style.
    // plt.xkcd() applies its rc dict over the current params — delta.
    FigureStyle s = base;
    s.styleName = "xkcd";
    s.fontFamily = "Comic Sans MS";
    s.fontSize = 14.0f;
    s.xAxis.lineWidth = 1.25f;
    s.yAxis.lineWidth = 1.25f;
    s.xAxis.grid = false;
    s.yAxis.grid = false;
    s.xAxis.ticks.direction = "out";
    s.yAxis.ticks.direction = "out";
    s.lines.lineWidth = 2.0f;
    s.sketchScale = 1.0f; // path.sketch wobble
    s.legend.frameOn = false;
    s.title.font.size = 18.0f;
    s.title.font.weight = "bold";
    return s;
}

} // namespace styles

} // namespace volcano::plot

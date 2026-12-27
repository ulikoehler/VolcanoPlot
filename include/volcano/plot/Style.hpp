// volcano/plot/Style.hpp — matplotlib-style plot styling
#pragma once

#include "volcano/plot/Types.hpp"
#include "volcano/plot/Cycler.hpp"
#include "volcano/plot/Normalize.hpp"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <typeindex>
#include <unordered_map>
#include <vector>

namespace volcano::plot {

struct Colormap;

/// Font description (matplotlib font_properties equivalent).
struct FontProperties {
    std::string family = "DejaVu Sans";
    std::string style = "normal";    // normal, italic, oblique
    /// mpl fontvariant: "normal" or "small-caps" (stored for parity;
    /// the bitmap renderer does not synthesize small-caps).
    std::string variant = "normal";
    std::string weight = "normal";   // normal, bold, light
    /// mpl fontstretch: name or numeric 0-1000 as a string ("condensed",
    /// "expanded", "700"); stored for parity.
    std::string stretch = "normal";
    /// mpl fname: explicit font file path (overrides family lookup).
    std::string file;
    float size = 10.0f;              // points (mpl font.size)
    /// Text rotation in radians (screen space, Y-down; added to any
    /// built-in rotation such as the y-label's -90°).
    float rotation = 0.0f;
    /// Horizontal/vertical alignment (matplotlib ha/va).
    HAlign halign = HAlign::Center;
    VAlign valign = VAlign::Baseline;
};

/// Tick configuration for one axis.
struct TickConfig {
    /// Number of major ticks to aim for (matplotlib 'MaxNLocator' style).
    /// matplotlib's AutoLocator defaults to nbins=9.
    int nbins = 9;
    /// If set, fixed tick positions.
    std::optional<std::vector<float>> positions;
    /// If set, fixed tick labels (parallel to positions).
    std::optional<std::vector<std::string>> labels;
    /// Whether to show minor ticks (matplotlib default: off for linear,
    /// on for log-family scales — handled automatically in rendering).
    bool minor = false;
    /// Label format, e.g. "%.2f" or "%.1e" (used when no formatter set).
    std::string format = "%g";
    /// Tick direction: "in", "out", or "inout".
    std::string direction = "out";
    /// Gap between the major tick mark and its label, in points
    /// (matplotlib xtick.major.pad / ytick.major.pad = 3.5).
    float majorPad = 3.5f;
    /// Gap between the minor tick mark and its label, in points
    /// (matplotlib xtick.minor.pad / ytick.minor.pad = 3.4).
    float minorPad = 3.4f;
    /// Major tick size in points.
    float majorSize = 3.5f;
    /// Minor tick size in points.
    float minorSize = 2.0f;
    /// Major tick width in points.
    float majorWidth = 0.8f;
    /// Minor tick width in points.
    float minorWidth = 0.6f;
    /// Tick-label color override (matplotlib tick_params labelcolor /
    /// colors). nullopt → axis color. Also colors the offset text
    /// (matplotlib applies labelcolor to offsetText).
    std::optional<Color> labelColor;
    /// mpl tick_params rotation_mode ("default" / "anchor"). Stored for
    /// introspection; rotated labels already anchor at the baseline end.
    std::string labelRotationMode = "default";
    /// Tick-label indices suppressed via label.set_visible(False) —
    /// indices into the current major/minor tick list (unlike mpl's
    /// persistent Tick artists, these reset semantics follow the tick
    /// list, so they only stay valid while positions are stable).
    std::set<int> hiddenLabels;
    std::set<int> hiddenMinorLabels;
    /// Locator/formatter overrides (matplotlib set_major_locator,
    /// set_minor_locator, set_major_formatter, set_minor_formatter).
    /// Null → automatic (scale-aware nice ticks / ScalarFormatter /
    /// AutoMinorLocator / no minor labels).
    std::shared_ptr<class Locator> locator;
    std::shared_ptr<class Locator> minorLocator;
    std::shared_ptr<class Formatter> formatter;
    std::shared_ptr<class Formatter> minorFormatter;
};

/// Axis appearance configuration.
struct AxisStyle {
    bool visible = true;
    Color color = Color::black();
    float lineWidth = 0.8f;
    std::string label;       // axis label text
    FontProperties labelFont;
    FontProperties tickFont;
    TickConfig ticks;
    /// Grid lines on this axis.
    bool grid = false;
    /// Which ticks produce grid lines: "major", "minor", or "both"
    /// (matplotlib grid(which=...)).
    std::string gridWhich = "major";
    Color gridColor = Color::fromRgba8(176, 176, 176);
    float gridLineWidth = 0.8f;
    /// Grid line style: "-", "--", ":", "-."
    std::string gridLineStyle = "-";
    /// Minor-grid styling (used when gridWhich is "minor"/"both").
    /// mpl draws minor grid lines with the same grid.* style as majors.
    Color minorGridColor = Color::fromRgba8(176, 176, 176);
    float minorGridLineWidth = 0.8f;
    std::string minorGridLineStyle = "-";
    /// Log scale.
    bool logScale = false;
    /// Space between the axis label and the tick labels, in points
    /// (matplotlib axes.labelpad = 4.0).
    float labelPad = 4.0f;
    /// Label color (defaults to axis color if not set).
    Color labelColor = Color::black();
    /// Tick mark color (mpl xtick.color/ytick.color; unset → axis color).
    std::optional<Color> tickColor;
};

class IPlot;

} // namespace volcano::plot

#include "volcano/plot/StyleBlocks.hpp"

namespace volcano::plot {
/// Overall figure style (matplotlib rcParams subset).
struct FigureStyle {
    /// mpl figure.facecolor — canvas background under everything.
    Color faceColor = Color::white();
    /// mpl axes.facecolor — the patch behind each axes' artists.
    /// Kept separate from faceColor: styles like ggplot/bmh/seaborn set
    /// the axes background but leave the figure white.
    Color axesFaceColor = Color::white();
    Color edgeColor = Color::white();
    /// mpl `figure.frameon` — when false the figure patch isn't drawn
    /// (the canvas stays at the clear color).
    bool frameOn = true;
    float dpi = 100.0f;
    /// mpl figure.subplot.* — GridSpec margins/spacing for the top-level
    /// grid. Figure applies these to its GridSpec at construction.
    float subplotLeft = 0.125f, subplotRight = 0.9f;
    float subplotBottom = 0.11f, subplotTop = 0.88f;
    float subplotWspace = 0.2f, subplotHspace = 0.2f;
    /// mpl `axes.xmargin`/`axes.ymargin` — autoscale padding fraction
    /// applied to the data limits (default 0.05). Read at Axes
    /// construction (mpl reads them in Axes.__init__/cla).
    float xMargin = 0.05f, yMargin = 0.05f;
    /// mpl `axes.autolimit_mode`: "data" (default) or "round_numbers" —
    /// the latter snaps autoscaled view limits to the major locator's
    /// outer edge ticks (mpl Locator.view_limits).
    std::string autolimitMode = "data";
    /// mpl `_internal.classic_mode` (set by the "classic" sheet): the
    /// default linear locator becomes MaxNLocator(nbins=9,
    /// steps=[1,2,5,10]) and scatter() restores a >=0.05 margin to make
    /// room for the finite marker size.
    bool classicMode = false;
    std::string styleName = "default"; // ggplot, seaborn, default, ...
    TitleStyle title;
    LegendStyle legend;
    ColorbarStyle colorbar;
    AxisStyle xAxis;
    AxisStyle yAxis;
    AxisStyle zAxis; // for 3D

    /// Text color (matplotlib text.color).
    Color textColor = Color::black();

    /// mpl `mathtext.fontset`: "dejavusans" (default) or "dejavuserif".
    /// cm/stix/stixsans/custom are accepted but degrade to dejavusans —
    /// only the DejaVu faces ship with the atlas pipeline.
    std::string mathFontset = "dejavusans";

    /// Whether the grid draws below the plot artists (axes.axisbelow).
    /// true = below (matplotlib's default 'line' behavior), false =
    /// grid drawn over the artists.
    bool axisBelow = true;

    /// Color cycle for automatic plot coloring (axes.prop_cycle).
    /// Mirrors the 'color' key of a parsed cycler expression.
    ColorCycleStyle colorCycle;

    /// Accessibility option: swap the prop_cycle to the Okabe-Ito
    /// colorblind-safe palette (clears any parsed propCycle colors so
    /// the cycle takes effect). Named-style equivalents already exist
    /// ("seaborn-v0_8-colorblind", "tableau-colorblind10").
    FigureStyle& colorblindSafe();

    /// Full multi-key prop_cycle entries parsed from axes.prop_cycle
    /// (e.g. cycler('color',[...]) * cycler('linestyle',[...])). When
    /// non-empty, Axes seeds its Cycler from these instead of colorCycle.
    std::vector<CycleProps> propCycle;

    /// Line style defaults.
    LineStyleDefaults lines;

    /// Patch style defaults.
    PatchStyleDefaults patch;

    /// Font family override (font.family).
    std::string fontFamily = "sans-serif";

    /// Default font size (font.size).
    float fontSize = 10.0f;

    /// Default ScalarFormatter options (axes.formatter.* rcParams),
    /// applied when no explicit formatter is set on an axis.
    std::pair<int, int> formatterLimits{-5, 6};
    bool formatterUseOffset = true;
    bool formatterUseMathText = false;

    /// Path sketch wobble amplitude in pixels (mpl `path.sketch` /
    /// plt.xkcd). 0 = off; xkcd style sets ~1.0.
    float sketchScale = 0.0f;
    /// mpl `path.sketch`[1]: wobble wavelength in pixels.
    float sketchLength = 128.0f;
    /// mpl `path.sketch`[2]: wavelength jitter factor (stored for parity;
    /// the wobble currently uses scale+length only).
    float sketchRandomness = 16.0f;
};

/// Built-in style presets (matplotlib style sheets equivalent).
namespace styles {
    /// matplotlib "default" style (modern matplotlib defaults).
    FigureStyle defaultStyle();
    /// matplotlib "classic" style (pre-2.0 defaults).
    FigureStyle classicStyle();
    /// ggplot style.
    FigureStyle ggplotStyle();
    /// seaborn-v0_8 default (darkgrid + deep palette + notebook context).
    FigureStyle seabornStyle();
    /// seaborn-v0_8-darkgrid.
    FigureStyle seabornDarkgrid();
    /// seaborn-v0_8-whitegrid.
    FigureStyle seabornWhitegrid();
    /// seaborn-v0_8-dark.
    FigureStyle seabornDark();
    /// seaborn-v0_8-white.
    FigureStyle seabornWhite();
    /// seaborn-v0_8-ticks.
    FigureStyle seabornTicks();
    /// seaborn-v0_8-paper context (smaller fonts). In mpl these are pure
    /// context styles applied on top of the current rcParams — pass `base`
    /// to compose (e.g. seabornPaper(seabornDarkgrid())).
    FigureStyle seabornPaper(const FigureStyle& base = defaultStyle());
    /// seaborn-v0_8-notebook context (medium fonts, default).
    FigureStyle seabornNotebook(const FigureStyle& base = defaultStyle());
    /// seaborn-v0_8-talk context (larger fonts).
    FigureStyle seabornTalk(const FigureStyle& base = defaultStyle());
    /// seaborn-v0_8-poster context (largest fonts).
    FigureStyle seabornPoster(const FigureStyle& base = defaultStyle());
    /// seaborn-v0_8-bright palette (axes.prop_cycle only).
    FigureStyle seabornBright(const FigureStyle& base = defaultStyle());
    /// seaborn-v0_8-colorblind palette.
    FigureStyle seabornColorblind(const FigureStyle& base = defaultStyle());
    /// seaborn-v0_8-dark-palette.
    FigureStyle seabornDarkPalette(const FigureStyle& base = defaultStyle());
    /// seaborn-v0_8-deep palette.
    FigureStyle seabornDeep(const FigureStyle& base = defaultStyle());
    /// seaborn-v0_8-muted palette.
    FigureStyle seabornMuted(const FigureStyle& base = defaultStyle());
    /// seaborn-v0_8-pastel palette.
    FigureStyle seabornPastel(const FigureStyle& base = defaultStyle());
    /// dark_background style.
    FigureStyle darkBackground();
    /// grayscale style.
    FigureStyle grayscaleStyle();
    /// bmh (Bayesian Methods for Hackers) style.
    FigureStyle bmhStyle();
    /// fivethirtyeight style.
    FigureStyle fivethirtyeightStyle();
    /// Solarize_Light2 style.
    FigureStyle solarizeLight2Style();
    /// fast style (path simplification params only — a pure delta in mpl).
    FigureStyle fastStyle(const FigureStyle& base = defaultStyle());
    /// tableau-colorblind10 palette (axes.prop_cycle only).
    FigureStyle tableauColorblind10(const FigureStyle& base = defaultStyle());
    /// petroff6 color cycle.
    FigureStyle petroff6Style(const FigureStyle& base = defaultStyle());
    /// petroff8 color cycle.
    FigureStyle petroff8Style(const FigureStyle& base = defaultStyle());
    /// petroff10 color cycle.
    FigureStyle petroff10Style(const FigureStyle& base = defaultStyle());
    /// xkcd style (plt.xkcd rcParams: Comic Sans-ish font, thicker axes).
    /// Note: the hand-drawn path sketching itself is a separate feature;
    /// this captures the rcParams portion only.
    FigureStyle xkcdStyle(const FigureStyle& base = defaultStyle());

    /// Style-sheet application function: maps the current params to the
    /// styled params (matplotlib style.use applies a sheet's keys on top
    /// of the current rcParams; palette/context sheets are pure deltas).
    using StyleSheet = FigureStyle (*)(const FigureStyle&);
    /// Look up a style sheet by name (returns nullptr if not found).
    StyleSheet byName(const std::string& name);
} // namespace styles

} // namespace volcano::plot

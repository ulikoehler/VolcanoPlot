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

// Legend/colorbar/title/line/patch/cycle style blocks — split from
// Style.hpp. Include Style.hpp for FontProperties/TickConfig/AxisStyle.
#include "Style.hpp"

namespace volcano::plot {
class Axes;
/// Legend configuration.
struct LegendStyle {
    bool visible = false;
    /// Location: "best", "upper right", "upper left", "lower left",
    /// "lower right", "right"/"center right", "center left",
    /// "lower center", "upper center", "center", or code "0".."10".
    std::string location = "best";
    /// bbox_to_anchor: anchor point for the loc-specified corner/edge of
    /// the legend box. Unused when either coordinate is negative.
    /// anchorSpace selects the coordinate space (matplotlib bbox_transform).
    float anchorX = -1.0f, anchorY = -1.0f;
    CoordSystem anchorSpace = CoordSystem::Axes;
    /// Column/row layout (matplotlib ncols/nrows). nrows=0 → auto.
    int ncols = 1;
    int nrows = 0;
    /// Legend title row (matplotlib legend title / title_fontproperties).
    std::string title;
    FontProperties titleFont{.size = 10.0f};
    /// mpl legend.fontsize defaults to 'medium' (rcParams font.size).
    FontProperties font{.size = 10.0f};
    /// Label color override; nullopt → inherit style text color.
    std::optional<Color> labelColor;
    /// mpl legend.facecolor: default 'inherit' → axes.facecolor
    /// (opaque); the frame's transparency comes from frameAlpha at
    /// draw time (faceColor.a * frameAlpha).
    Color faceColor = Color::white();
    /// mpl legend.edgecolor = '0.8' (gray), drawn at patch.linewidth 0.8pt.
    Color edgeColor = Color::fromRgba8(204, 204, 204, 255);
    float frameAlpha = 0.8f;
    /// Whether to draw a frame around the legend.
    bool frameOn = true;
    /// Rounded box corners (matplotlib fancybox). Adds slight padding.
    bool fancyBox = true;
    /// Draw a drop shadow behind the legend box.
    bool shadow = false;
    /// Spacing parameters in multiples of the legend font size
    /// (matplotlib legend.handlelength / handletextpad / borderpad /
    /// columnspacing / borderaxespad).
    float handleLength = 2.0f;
    float handleTextPad = 0.8f;
    /// Height of the legend handle box in font-size units
    /// (matplotlib legend.handleheight = 0.7).
    float handleHeight = 0.7f;
    float borderPad = 0.4f;
    /// Vertical space between legend rows, in font-size units
    /// (matplotlib legend.labelspacing).
    float labelSpacing = 0.5f;
    float columnSpacing = 2.0f;
    float borderAxesPad = 0.5f;
    /// Markers on a Line handle (mpl legend.numpoints; only when the
    /// source artist carries markers — see LegendHandle::points).
    int numpoints = 1;
    /// Marker count on scatter/Circle handles (mpl legend.scatterpoints;
    /// rcdefault 1, classic style sets 3).
    int scatterpoints = 1;
    /// Scale applied to handle markers (mpl legend.markerscale).
    float markerScale = 1.0f;
    /// Handle left of the label (mpl legend.markerfirst). False → label
    /// first, handle right-aligned at the column edge.
    bool markerFirst = true;
    /// Reverse the entry order (mpl legend.reverse).
    bool reverse = false;
    /// mpl mode="expand": the legend box expands horizontally to fill
    /// the anchor (bbox_to_anchor width, else the axes width).
    bool expand = false;
    /// mpl alignment: "left"/"center"/"right" — aligns the entry block
    /// and title within the legend box.
    std::string alignment = "center";
    /// bbox_to_anchor 4-tuple extent (x, y, w, h): when anchorW/anchorH
    /// >= 0 the anchor point is resolved inside that sub-box instead of
    /// the full axes/figure (mpl (x0, y0, width, height) form).
    float anchorW = -1.0f, anchorH = -1.0f;
    /// mpl handles=: explicit handles replace axes collection. Entries
    /// are snapshotted at legend() time (labels/colors/markers).
    std::optional<std::vector<LegendHandle>> explicitHandles;
    /// mpl labels=: labels applied positionally over the collected (or
    /// explicit) handles.
    std::vector<std::string> explicitLabels;
    /// Whether the legend may be dragged (mpl legend.draggable()).
    /// While dragged, `dragOffset` accumulates the pixel displacement
    /// applied to the loc/anchor position.
    bool draggable = false;
    /// Pixel-space drag displacement applied to the resolved legend
    /// anchor. Updated by the interaction layer while dragging; users
    /// may set it to reposition the legend programmatically.
    Point2D dragOffset{0.0f, 0.0f};
    /// mpl `handler_map`: per-plot-type handlers producing legend
    /// handles. Keyed on `typeid(plot)`; a handler receives the IPlot
    /// and its owning Axes and returns one or more handles (a plot may
    /// expand to several entries, e.g. errorbar → line + caps). Plots
    /// with no handler and no label are skipped.
    std::unordered_map<std::type_index,
        std::function<std::vector<LegendHandle>(const IPlot&, const Axes&)>>
        handlerMap;
};

/// Colorbar configuration.
struct ColorbarStyle {
    bool visible = false;
    std::string colormap = "viridis";
    /// matplotlib colorbar `orientation`: "vertical" (strip right of the
    /// axes, default) or "horizontal" (strip below the axes).
    std::string orientation = "vertical";
    Color edgeColor = Color::black();
    /// Fraction of the parent axes width reserved for the colorbar
    /// region (matplotlib colorbar fraction = 0.15). Together with
    /// `pad` this drives how much the parent axes shrinks.
    float fraction = 0.15f;
    /// Fraction of the parent axes width between the shrunk axes and
    /// the colorbar region (matplotlib colorbar pad = 0.05 vertical).
    float pad = 0.05f;
    /// Vertical shrink of the strip relative to the axes height
    /// (matplotlib colorbar shrink = 1.0).
    float shrink = 1.0f;
    float width = 0.0f;        // pixel width override; 0 → auto
    float aspect = 20.0f;      // mpl colorbar aspect (height/width)
    /// Pixel gap after the shrunk axes; <= 0 → auto (pad fraction).
    float padding = -1.0f;
    FontProperties labelFont;
    Color labelColor = Color::black();
    /// matplotlib colorbar.set_label text (rotated alongside a vertical
    /// strip, centered below a horizontal one).
    std::string label;
    /// matplotlib `extend`: "neither" (default), "min", "max", or "both" —
    /// triangular extensions at the strip ends for out-of-range values.
    std::string extend = "neither";
    /// Optional custom normalization (matplotlib colorbar `norm`). When
    /// set, strip colors and tick positions map through it.
    std::shared_ptr<Normalize> norm;
    /// mpl `fig.colorbar(mappable)` — the scalar-mappable plot this
    /// colorbar describes. nullptr → the first plot with a valueRange.
    /// Non-owning; the plot is owned by the axes.
    const IPlot* mappable = nullptr;
    /// Explicit colormap (mpl `fig.colorbar(cm.ScalarMappable)` or a
    /// mappable's cmap) — overrides `colormap` when set.
    const Colormap* cmapPtr = nullptr;
    /// Scalar range for a standalone ScalarMappable (no axes plot).
    std::optional<Range> explicitRange;
    /// mpl `Colorbar.set_ticks` — explicit major tick values (data
    /// units); empty → auto-located ticks.
    std::vector<float> ticks;
    /// mpl `Colorbar.set_ticklabels` — positional labels for `ticks`.
    std::vector<std::string> tickLabels;
    /// mpl `Colorbar.minorticks_on` — draw minor tick marks (unlabeled)
    /// between the major ticks.
    bool minorTicksOn = false;
    /// mpl `fig.colorbar(format=...)` — printf-style format applied to
    /// auto/explicit tick labels; empty → default formatting.
    std::string format;
    /// mpl `fig.colorbar(alpha=...)` — strip alpha multiplier.
    float alpha = 1.0f;
    /// mpl `location` ("right"/"left"/"bottom"/"top") — recorded;
    /// `orientation` carries the resolved direction.
    std::string location;
    /// mpl `ticklocation`: "auto" | "left" | "right" | "top" | "bottom".
    std::string ticklocation = "auto";
    /// mpl `spacing`: "uniform" | "proportional" (BoundaryNorm strips).
    std::string spacing = "uniform";
    /// mpl `extendfrac`: extension length as a fraction of the strip;
    /// <= 0 → auto (0.05 of the strip length, or 0.025 for boundaries).
    float extendfrac = -1.0f;
    /// mpl `extendrect`: rectangular (not triangular) extensions.
    bool extendrect = false;
    /// mpl `drawedges`: stroke boundaries inside the strip.
    bool drawedges = false;
    /// mpl `fig.colorbar(cax=...)` / `colorbar.make_axes`: this axes IS
    /// the colorbar axes — the strip fills its rect (no shrink, no
    /// parent chrome, no spines/tick labels of its own).
    bool caxMode = false;
};

/// Title configuration.
struct TitleStyle {
    std::string text;
    /// mpl axes.titlesize / figure.titlesize = 'large' (12pt).
    FontProperties font{.size = 12.0f};
    Color color = Color::black();
    float pad = 6.0f;
    /// mpl title.set_y: vertical anchor in axes-fraction coordinates
    /// (1.0 = axes top; spy/matshow use 1.05).
    float y = 1.0f;
    /// Font weight for the title (e.g. "normal", "bold").
    std::string weight = "normal";
};

/// Line style defaults (matplotlib lines.* rcParams).
struct LineStyleDefaults {
    float lineWidth = 1.5f;
    /// Solid cap style: "butt", "round", "projecting"
    std::string solidCapStyle = "projecting";
    /// Dash cap style: "butt", "round", "projecting"
    std::string dashCapStyle = "butt";
    /// Solid join style: "miter", "round", "bevel"
    std::string solidJoinStyle = "round";
    /// Dash join style: "miter", "round", "bevel"
    std::string dashJoinStyle = "round";
};

/// Patch style defaults (matplotlib patch.* rcParams).
struct PatchStyleDefaults {
    float lineWidth = 1.0f;
    Color faceColor = Color::fromRgba8(31, 119, 180); // tab:blue = C0
    Color edgeColor = Color::black();
    bool forceEdgeColor = false;
};

/// matplotlib's default axes.prop_cycle colors (tab10). Style sheets that
/// do not set prop_cycle keep this default — matching mpl semantics where
/// the default rcParam is the tab10 cycle.
[[nodiscard]] const std::vector<Color>& defaultPropCycle();

/// A color cycle (matplotlib axes.prop_cycle equivalent).
struct ColorCycleStyle {
    /// mpl default: tab10 (empty vector = take the renderer fallback).
    std::vector<Color> colors = defaultPropCycle();
    [[nodiscard]] Color at(size_t i) const {
        if (colors.empty()) return Color::black();
        return colors[i % colors.size()];
    }
    [[nodiscard]] size_t size() const { return colors.size(); }
};
} // namespace volcano::plot

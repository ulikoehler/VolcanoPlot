// volcano/plot/Annotation.hpp — text annotations and arrows
//
// Provides matplotlib-style ax.text() and ax.annotate() functionality.
// Text can be placed in data, axes-fraction, figure-fraction, or display
// (pixel) coordinates. Annotations connect a text label to a data point
// with an optional arrow.
//
// Usage:
//   ax.text(3.0, 4.0, "peak", CoordSystem::Data);
//   ax.annotate(3.0, 4.0, 5.0, 7.0, "maximum", CoordSystem::Data);
#pragma once

#include "volcano/plot/Path.hpp"
#include "volcano/plot/Style.hpp"
#include "volcano/plot/Transform.hpp"
#include "volcano/plot/Types.hpp"

#include <array>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

// Anchored artists (AnchoredText, InsetIndicator, SizeBar) and their
// pixel-space layouts — split from Annotation.hpp.
#include "Annotation.hpp"

namespace volcano::plot {
/// Text metrics for anchored-artist layout (width/height/ascent, px).
struct SizeBarTextMeasure { float width = 0, height = 0, ascent = 0; };

/// An anchored text box (mpl_toolkits.axes_grid1 `AnchoredText`):
/// text anchored at `loc` inside the axes with an optional frame.
struct AnchoredText {
    /// Text content (multi-line via '\n').
    std::string text;
    /// Anchor location — mpl loc names or numeric codes ("1".."10").
    std::string loc = "upper left";
    /// Padding inside the frame, fraction of font size (mpl pad=0.4).
    float pad = 0.4f;
    /// Padding between frame and axes edge, fraction of font size
    /// (mpl borderpad=0.5).
    float borderpad = 0.5f;
    /// Draw a frame box (mpl frameon=True).
    bool frameon = true;
    /// Font size in points (mpl prop fontsize; default 10pt).
    float fontSize = 10.0f;
    /// mpl AnchoredText prop= fontproperties.
    FontProperties font{.size = 10.0f};
    Color color = Color::black();
    /// mpl AnchoredOffsetbox patch defaults: facecolor='w',
    /// edgecolor='k' (opaque).
    Color frameFaceColor{1.0f, 1.0f, 1.0f, 1.0f};
    Color frameEdgeColor{0.0f, 0.0f, 0.0f, 1.0f};
    /// mpl `Artist.remove()`: detached boxes are skipped by renderers
    /// and excluded from artist listings.
    bool detached = false;
};

/// Pixel-space layout of an AnchoredText (shared by raster + vector).
struct AnchoredTextLayout {
    Rect2Df box;                          ///< frame rect
    std::vector<Point2D> lineBaselines;   ///< one baseline origin per line
    bool valid = false;
};

/// `measure` takes the text size in *points* (mpl semantics).
AnchoredTextLayout layoutAnchoredText(
    const AnchoredText& at, const Axes& axes, Rect2D axesRect,
    float dpi,
    const std::function<SizeBarTextMeasure(std::string_view,
                                           float)>& measure);

/// Pixel-space layout of a SizeBar (shared by raster + vector paths).
/// A zoom indicator rectangle + connectors drawn on a parent axes,
/// marking the data region shown by an inset axes
/// (mpl `Axes.indicate_inset` / `indicate_inset_zoom`).
struct InsetIndicator {
    /// The inset axes this indicator points to (owns rect + viewport).
    /// May be null when explicit `bounds` are given without connectors.
    const Axes* inset = nullptr;
    /// Explicit rectangle in this axes' data coords (mpl `bounds`,
    /// transData default). When false, the inset axes' viewport limits
    /// supply the rectangle.
    bool hasBounds = false;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    /// Rectangle fill (mpl facecolor; 'none' default → transparent).
    Color faceColor = Color::transparent();
    /// Rectangle edge + connector color (mpl edgecolor '0.5').
    Color edgeColor{0.5f, 0.5f, 0.5f, 1.0f};
    /// mpl alpha (multiplies both colors).
    float alpha = 0.5f;
    /// Connector line width in points (mpl linewidth, patch default 1.0).
    float lineWidth = 1.0f;
    /// Per-corner connector visibility [LL, UL, LR, UR]; nullopt = auto
    /// (mpl picks the two corners that don't overlap the inset box).
    std::optional<std::array<bool, 4>> connectors;
};

/// Pixel-space layout of an InsetIndicator (shared by raster + vector).
struct InsetIndicatorLayout {
    Rect2Df rect;   ///< indicator rectangle, figure px
    /// px segments: rect-corner → inset-axes corner, order LL,UL,LR,UR.
    std::array<std::pair<Point2D, Point2D>, 4> connectors{};
    std::array<bool, 4> connVisible{};
    bool valid = false;
};

InsetIndicatorLayout layoutInsetIndicator(const InsetIndicator& ind,
                                          const Axes& parent,
                                          Rect2D parentRect,
                                          Extent2D figExtent);

struct SizeBarLayout {
    Rect2Df box;            ///< frame rect (== content when !frameon)
    Rect2Df bar;            ///< bar rect
    Point2D labelBaseline;  ///< left end of the label baseline
    bool fill = true;       ///< bar filled vs. stroked outline
    bool valid = false;     ///< false when size <= 0 or label empty path
};

/// Text metrics needed by `layoutSizeBar` (matches TextRenderer's
/// TextMetrics / text::TextMeasure shape) — declared above with the
/// anchored-artist structs.

/// Lay out a SizeBar inside `axesRect` (figure pixels, Y-down).
/// `measure` returns {width, height, ascent} for the label given its
/// size in *points* (callers convert pt → their canvas scale).
[[nodiscard]] SizeBarLayout
layoutSizeBar(const SizeBar& bar, const Axes& axes, Rect2D axesRect,
              Extent2D figExtent, float dpi,
              const std::function<SizeBarTextMeasure(std::string_view,
                                                   float)>& measure);

/// Convert a position from a coordinate system to display (pixel) coordinates.
/// `axesRect` is the pixel rect of the axes, `figExtent` is the full framebuffer,
/// `axes` provides the scale/projection-aware data mapping, `dpi` is the figure DPI.
Point2D toDisplay(float x, float y, CoordSystem coords,
                  Rect2D axesRect, Extent2D figExtent,
                  const Axes& axes, float dpi = 100.0f,
                  float xyOffsetX = 0.0f, float xyOffsetY = 0.0f);

/// Compute the pixel position of text given alignment and text metrics.
/// `metrics` = {width, height, ascent} from TextRenderer::measureText.
Point2D alignText(Point2D pos, HAlign ha, VAlign va,
                  float width, float height, float ascent,
                  float lastBaseline = 0.0f);

} // namespace volcano::plot

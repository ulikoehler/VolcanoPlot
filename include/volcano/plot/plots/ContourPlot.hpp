// volcano/plot/plots/ContourPlot.hpp — contour and contourf plots
// Isolines and filled bands of a 2D scalar field via CPU marching squares.
#pragma once
#include "volcano/plot/Plot.hpp"
#include "volcano/plot/DataSeries.hpp"
#include "volcano/plot/Colormap.hpp"
#include "volcano/render/primitives/LineSegmentRenderer.hpp"
#include "volcano/render/primitives/FillRenderer.hpp"
#include "volcano/render/primitives/ContourfEvalRenderer.hpp"
#include <map>
#include <vector>
#include <string>

namespace volcano::plot {

/// Configuration for contour and contourf plots.
/// Defined outside the class to avoid nested-struct default-member-initializer
/// build issues (see ErrorbarConfig, BoxPlotConfig).
struct ContourConfig {
    /// Explicit contour levels. If empty, levels are auto-computed.
    std::vector<float> levels;
    /// Number of auto levels if `levels` is empty.
    int numLevels = 10;
    /// Colormap for coloring. If nullptr, contour lines use `lineColor`
    /// and filled bands use a grayscale ramp.
    const Colormap* cmap = nullptr;
    /// Color for contour lines when no colormap is set.
    Color lineColor = Color::black();
    /// Line width for contour lines.
    float lineWidth = 1.5f;
    /// matplotlib `clabel`: draw level-value labels on the contour lines.
    bool clabel = false;
    /// Label text scale for clabel (TextRenderer scale, ~0.6 default size).
    float clabelFontScale = 0.45f;
    /// Label color (default: lineColor).
    Color clabelColor = Color{0, 0, 0, 0};   // alpha 0 → use lineColor
    /// Which levels get labels (empty → all levels).
    std::vector<float> clabelLevels;
    /// mpl contourf `hatches`: one hatch pattern per level band
    /// (cycled); empty = no hatching.
    std::vector<std::string> hatches;
    /// Hatch line spacing in px (matches the collection default).
    float hatchSpacing = 24.0f;
};

/// Contour plot — isolines of a 2D scalar field.
/// Uses CPU marching squares to generate line segments for each contour
/// level, rendered via LineSegmentRenderer with a uniform color.
class ContourPlot : public IPlot {
public:
    ContourPlot(Grid2D grid, ContourConfig config = {});

    void prepare(render::Renderer& r) override;
    void draw(render::Cmd& cmd, render::Renderer& r,
              const Axes& axes, Rect2D rect) override;
    void contributeToAutoscale(Viewport& v) const override;
    /// mpl contour sets tight autoscale on the grid extent.
    [[nodiscard]] bool tightAutoscale() const override { return true; }
    [[nodiscard]] std::string label() const override { return label_; }
    [[nodiscard]] Color legendColor() const override { return config_.lineColor; }
    void setLabel(std::string l) { label_ = std::move(l); }
    /// mpl ContourSet attribute access for clabel & introspection.
    [[nodiscard]] const ContourConfig& config() const { return config_; }
    [[nodiscard]] ContourConfig& mutableConfig() { return config_; }
    /// mpl ContourSet.extent — the input grid.
    [[nodiscard]] const Grid2D& grid() const { return grid_; }
    /// mpl computes levels eagerly at construction.
    void ensureLevels() { computeLevels(); }
    /// mpl ContourSet.allsegs — segment endpoints + per-segment level
    /// (segments_ holds consecutive endpoint pairs).
    [[nodiscard]] const std::vector<Point2D>& segments() const {
        return segments_;
    }
    [[nodiscard]] const std::vector<float>& segLevels() const {
        return segLevels_;
    }
    [[nodiscard]] bool canEmitVector() const override { return true; }
    void emitVector(render::VectorCanvas& c, const Axes& axes,
                    Rect2D rect) override;

private:
    /// Device contour tessellation (see prepare/draw).
    void drawGpuTess(render::Cmd& cmd, render::Renderer& r,
                     const Axes& axes, Rect2D rect);

    Grid2D grid_;
    ContourConfig config_;
    std::string label_;
    std::unique_ptr<render::primitives::LineSegmentRenderer> renderer_;
    /// Device-tessellated mesh (see draw()): when set, the CPU segment
    /// list is never built and the contour is drawn straight from the
    /// compute output.
    bool gpuTess_ = false;
    render::GpuBuf gpuSoup_ = 0;
    render::GpuBuf gpuCount_ = 0;
    std::vector<Point2D> segments_;  // computed in prepare()
    std::vector<float> segLevels_;   // level of each segment pair (size = segments_/2)
    bool prepared_ = false;

    void computeLevels();
    void marchingSquares();
    /// Representative data-space anchor point per labeled level (midpoint
    /// of the segment closest to the level's centroid of midpoints).
    [[nodiscard]] std::map<float, Point2D> clabelAnchors() const;
    /// Draw clabel text at the representative midpoint of each level.
    void drawClabels(render::Cmd& cmd, render::Renderer& r,
                     const Axes& axes, Rect2D rect);
};

/// Filled contour plot — filled bands between contour levels.
/// Large grids use GPU per-pixel band evaluation (ContourfEvalRenderer);
/// smaller grids, hatches, and non-affine scales fall back to CPU
/// marching squares with Sutherland-Hodgman polygon clipping rendered
/// via FillRenderer with per-vertex colormap colours.
class ContourfPlot : public IPlot {
public:
    ContourfPlot(Grid2D grid, ContourConfig config = {});

    void prepare(render::Renderer& r) override;
    void draw(render::Cmd& cmd, render::Renderer& r,
              const Axes& axes, Rect2D rect) override;
    void contributeToAutoscale(Viewport& v) const override;
    /// mpl contour sets tight autoscale on the grid extent.
    [[nodiscard]] bool tightAutoscale() const override { return true; }
    [[nodiscard]] std::string label() const override { return label_; }
    [[nodiscard]] Color legendColor() const override;
    /// Level range (drives the colorbar; mpl normalizes to the levels).
    [[nodiscard]] std::optional<Range> valueRange() const override {
        if (config_.levels.size() < 2) return {};
        return Range{config_.levels.front(), config_.levels.back()};
    }
    void setLabel(std::string l) { label_ = std::move(l); }
    [[nodiscard]] const ContourConfig& config() const { return config_; }
    [[nodiscard]] ContourConfig& mutableConfig() { return config_; }
    /// mpl ContourSet.extent — the input grid.
    [[nodiscard]] const Grid2D& grid() const { return grid_; }
    /// mpl computes levels eagerly at construction.
    void ensureLevels() { computeLevels(); }
    /// mpl ContourSet.allsegs — per-band polygon rings (data space).
    [[nodiscard]] const std::vector<std::vector<std::vector<Point2D>>>&
    bandRings() const {
        return bandRings_;
    }
    [[nodiscard]] bool canEmitVector() const override { return true; }
    void emitVector(render::VectorCanvas& c, const Axes& axes,
                    Rect2D rect) override;

private:

    Grid2D grid_;
    ContourConfig config_;
    std::string label_;
    std::unique_ptr<render::primitives::FillRenderer> renderer_;
    /// GPU per-pixel band evaluator (see prepare/draw): when set, the
    /// CPU band polygons are never built.
    bool gpuEval_ = false;
    /// Latched when draw() downgrades to CPU for a non-affine scale —
    /// avoids re-uploading the field every prepare.
    bool gpuEvalDisabled_ = false;
    std::unique_ptr<render::primitives::ContourfEvalRenderer> gpuRenderer_;
    /// Upload signature: grid_ values are immutable after construction,
    /// so the field texture only needs re-upload when these change.
    std::vector<float> uploadedLevels_;
    const Colormap* uploadedCmap_ = nullptr;
    uint32_t uploadedW_ = 0, uploadedH_ = 0;
    std::vector<Point2D> positions_;  // triangle vertices
    std::vector<Color> colors_;       // per-vertex colors
    /// Data-space cell rings per level band (only when hatches set).
    std::vector<std::vector<std::vector<Point2D>>> bandRings_;
    bool prepared_ = false;

    void computeLevels();
    void marchingSquaresFilled();
};

} // namespace volcano::plot

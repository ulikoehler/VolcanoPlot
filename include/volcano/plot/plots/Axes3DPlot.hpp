// volcano/plot/plots/Axes3DPlot.hpp — mplot3d-style axes box
#pragma once
#include "volcano/plot/Plot.hpp"
#include "volcano/plot/Transform.hpp"
#include "volcano/render/primitives/FillRenderer.hpp"
#include "volcano/render/primitives/LineSegmentRenderer.hpp"

namespace volcano::plot {

/// Configuration for the 3D axes box (matplotlib mplot3d panes).
struct Axes3DConfig {
    /// Pane face color (matplotlib default pane color ~0.95 gray).
    Color paneColor = Color::fromRgba8(242, 242, 242, 255);
    /// Box edge / pane border color.
    Color edgeColor = Color::fromRgba8(160, 160, 160, 255);
    /// Axis line + tick mark color (the three edges carrying ticks;
    /// matplotlib draws these darker than the pane edges).
    Color axisColor = Color::black();
    /// Pane gridline color.
    Color gridColor = Color::fromRgba8(178, 178, 178, 255);
    /// Tick label color.
    Color labelColor = Color::black();
    /// Edge/grid line width (px).
    float lineWidth = 1.0f;
    /// Draw pane fills, pane gridlines, box edges, tick labels.
    bool panes = true;
    bool grid = true;
    bool edges = true;
    bool tickLabels = true;
    /// Number of tick bins per axis (matplotlib AutoLocator nbins=9).
    int tickBins = 9;
    /// Tick mark length and label offset, in NDC units (~2/axes-span).
    float tickSize = 0.018f;
    float labelPad = 0.05f;
    /// Axis labels (matplotlib set_xlabel/set_ylabel/set_zlabel). Drawn
    /// centered on the corresponding tick edge, offset outward past the
    /// tick labels by axisLabelPad (NDC).
    std::string xLabel, yLabel, zLabel;
    float axisLabelPad = 0.10f;
    /// mpl set_xticks/set_yticks/set_zticks: explicit tick values per
    /// axis (empty → MaxNLocator auto). Parallel label vectors override
    /// the formatted text when non-empty (mpl labels= kwarg).
    std::vector<float> xTicks, yTicks, zTicks;
    std::vector<std::string> xTickLabels, yTickLabels, zTickLabels;
};

/// Draws the matplotlib Axes3D box: three pane faces (light gray), pane
/// gridlines at tick positions, the 12 box edges, and tick labels along
/// the three outer axis edges. Everything is CPU-projected through the
/// Camera3D view-projection, then rendered with 2D primitives (like
/// WireframePlot). Add it before the 3D data plots so panes sit behind
/// the data; give it a low zorder.
class Axes3DPlot : public IPlot {
public:
    Axes3DPlot(Camera3D camera, Viewport dataRange,
               Axes3DConfig config = {});

    void prepare(render::Renderer& r) override;
    void draw(render::Cmd& cmd, render::Renderer& r,
              const Axes& axes, Rect2D rect) override;
    void contributeToAutoscale(Viewport& v) const override;
    [[nodiscard]] bool is3D() const override { return true; }
    Camera3D* camera3D() noexcept override { return &camera_; }

    /// The data range the box spans (raw autoscale union, unmargined).
    [[nodiscard]] const Viewport& range() const noexcept { return range_; }
    /// The range the box actually displays: `range_` padded by the
    /// axes autoscale margins (xmargin/ymargin/zmargin) on every axis
    /// that is not manually limited — mpl get_*lim / get_w_lims and
    /// the camera data box all see this.
    [[nodiscard]] Viewport displayRange() const;
    /// matplotlib set_zlim-style update: replace the data range and
    /// re-derive box geometry on the next prepare(). `manual` marks the
    /// given axes as explicitly limited (no autoscale margin, and
    /// cameraFor3D stops unioning them).
    void setRange(const Viewport& v, bool manualX = false,
                  bool manualY = false, bool manualZ = false) {
        range_ = v;
        manualX_ = manualX; manualY_ = manualY; manualZ_ = manualZ;
        invalidate();
    }
    [[nodiscard]] bool manualX() const noexcept { return manualX_; }
    [[nodiscard]] bool manualY() const noexcept { return manualY_; }
    [[nodiscard]] bool manualZ() const noexcept { return manualZ_; }
    /// mpl auto_scale_xyz: rebuild the box range from every 3D plot's
    /// data contribution and clear the manual-limit flags.
    void recomputeRange();
    /// mpl set_xticks/set_yticks/set_zticks on the 3D axes.
    void setXTickValues(std::vector<float> v,
                        std::vector<std::string> labels = {});
    void setYTickValues(std::vector<float> v,
                        std::vector<std::string> labels = {});
    void setZTickValues(std::vector<float> v,
                        std::vector<std::string> labels = {});
    /// mpl get_xticks/get_yticks/get_zticks: configured values when
    /// set, else the last locator-computed ticks.
    [[nodiscard]] const std::vector<float>& xTickValues() const;
    [[nodiscard]] const std::vector<float>& yTickValues() const;
    [[nodiscard]] const std::vector<float>& zTickValues() const;
    /// matplotlib set_xlabel/set_ylabel/set_zlabel.
    void setXLabel(std::string s) { config_.xLabel = std::move(s); invalidate(); }
    void setYLabel(std::string s) { config_.yLabel = std::move(s); invalidate(); }
    void setZLabel(std::string s) { config_.zLabel = std::move(s); invalidate(); }

private:
    struct TickLabel { float x, y; std::string text; };

    /// Drop cached box geometry — the next prepare() rebuilds it.
    void invalidate() {
        prepared_ = false;
        paneTris_.clear();
        lineSegs_.clear();
        axisSegs_.clear();
        labels_.clear();
    }

    Camera3D camera_;
    Viewport range_;
    Axes3DConfig config_;
    bool manualX_ = false, manualY_ = false, manualZ_ = false;
    /// Last locator-computed tick values (for get_*ticks round-trip).
    std::vector<float> lastXTicks_, lastYTicks_, lastZTicks_;
    /// Raw world-space pane fills / grid+box edges — projected by the
    /// renderer (vertex shader on capable backends, CPU otherwise).
    std::vector<Point3D> paneTris_;
    std::vector<Point3D> lineSegs_;
    std::vector<Point2D> axisSegs_;  // tick edges + tick marks (axisColor)
    std::array<float, 16> vp_{};
    std::vector<TickLabel> labels_;
    std::unique_ptr<render::primitives::FillRenderer> fillRenderer_;
    std::unique_ptr<render::primitives::LineSegmentRenderer> lineRenderer_;
    std::unique_ptr<render::primitives::LineSegmentRenderer> axisRenderer_;
    bool prepared_ = false;
};

} // namespace volcano::plot

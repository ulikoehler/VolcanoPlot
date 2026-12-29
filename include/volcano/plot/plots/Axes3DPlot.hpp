// volcano/plot/plots/Axes3DPlot.hpp — mplot3d-style axes box
#pragma once
#include "volcano/plot/Plot.hpp"
#include "volcano/plot/Transform.hpp"
#include "volcano/render/primitives/FillRenderer.hpp"
#include "volcano/render/primitives/LineSegmentRenderer.hpp"

namespace volcano::plot {

/// Configuration for the 3D axes box (matplotlib mplot3d panes).
struct Axes3DConfig {
    /// Pane face colors — matplotlib axes3d.{x,y,z}axis.panecolor
    /// (0.95/0.9/0.925 gray at alpha 0.5), one per box axis.
    Color paneColorX = Color::fromRgba8(242, 242, 242, 128);
    Color paneColorY = Color::fromRgba8(230, 230, 230, 128);
    Color paneColorZ = Color::fromRgba8(236, 236, 236, 128);
    /// Box edge / pane border color. matplotlib sets the pane edgecolor
    /// equal to the facecolor, so pane boundaries are invisible — the
    /// default here is a faint tone for standalone (non-mpl) use.
    Color edgeColor = Color::fromRgba8(200, 200, 200, 255);
    /// Axis line + tick mark color (the three edges carrying ticks;
    /// matplotlib draws these darker than the pane edges).
    Color axisColor = Color::black();
    /// Pane gridline color (matplotlib grid.color = #b0b0b0).
    Color gridColor = Color::fromRgba8(176, 176, 176, 255);
    /// Tick label color.
    Color labelColor = Color::black();
    /// Edge/grid/axis line width in points (matplotlib 0.8).
    float lineWidth = 0.8f;
    /// Draw pane fills, pane gridlines, box edges, tick labels.
    /// `edges` defaults off: matplotlib's pane edgecolor equals the
    /// facecolor, so mplot3d has no visible box-edge strokes.
    bool panes = true;
    bool grid = true;
    bool edges = false;
    bool tickLabels = true;
    /// Number of tick bins per axis (matplotlib AutoLocator nbins=9).
    int tickBins = 9;
    /// mpl xtick.major.pad (points) — tick labels sit this far plus
    /// mpl's +8pt constant beyond the axis edge (axis3d.py
    /// _get_updated_ticks).
    float tickPad = 3.5f;
    /// Axis labels (matplotlib set_xlabel/set_ylabel/set_zlabel).
    std::string xLabel, yLabel, zLabel;
    /// mpl axes.labelpad (points) — axis labels sit this far plus
    /// mpl's +21pt constant beyond the axis edge.
    float axisLabelPad = 4.0f;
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
    /// axes autoscale margins (xmargin/ymargin/zmargin) plus mpl's
    /// 1/48 view margin on every axis that is not manually limited —
    /// mpl get_*lim / get_w_lims and the camera data box all see this.
    [[nodiscard]] Viewport displayRange() const;
    /// matplotlib set_zlim-style update: replace the data range and
    /// re-derive box geometry on the next prepare(). `manual` marks the
    /// given axes as explicitly limited (cameraFor3D stops unioning
    /// them; mpl _set_lim3d applies no view margin while
    /// axes3d.automargin stays at its False default).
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
    /// matplotlib axes3d.xaxis/yaxis/zaxis pane face colors.
    void setPaneColor(int axis, Color color) {
        if (axis == 0) config_.paneColorX = color;
        else if (axis == 1) config_.paneColorY = color;
        else if (axis == 2) config_.paneColorZ = color;
        invalidate();
    }

private:
    /// A tick/axis label anchor in view-limit space, resolved to pixels
    /// in draw() where the axes rect (and hence mpl's deltas_per_point)
    /// is known. `p` is the pre-offset position (mpl _move_from_center
    /// input); `axis` is the masked-out axis index; `off` is mpl's
    /// (pad + 8) or (labelpad + 21) point offset.
    struct LabelAnchor {
        float p[3];
        uint8_t axis;
        float off;
        bool axisLabel;
        float rotation = 0.0f;  // VP radians, y-down clockwise
        std::string text;
    };

    /// Drop cached box geometry — the next prepare() rebuilds it.
    void invalidate() {
        prepared_ = false;
        paneTris_.clear();
        gridSegs_.clear();
        edgeSegs_.clear();
        axisSegs_.clear();
        anchors_.clear();
    }

    Camera3D camera_;
    /// Raw data union (mpl dataLim) — displayRange() derives the view.
    Viewport range_;
    Axes3DConfig config_;
    bool manualX_ = false, manualY_ = false, manualZ_ = false;
    /// Last locator-computed tick values (for get_*ticks round-trip).
    std::vector<float> lastXTicks_, lastYTicks_, lastZTicks_;
    /// Raw world-space pane fills / grid+box edges — projected by the
    /// renderer (vertex shader on capable backends, CPU otherwise).
    std::vector<Point3D> paneTris_;
    std::vector<Point3D> gridSegs_;   // pane gridlines (gridColor)
    std::vector<Point3D> edgeSegs_;   // 12 box edges (edgeColor)
    std::vector<Point2D> axisSegs_;  // axis lines + tick marks (axisColor)
    std::array<float, 16> vp_{};
    /// mpl _calc_centers_deltas: view-limit centers and the 0.08-scaled
    /// per-axis deltas used by tick/label offsets.
    float centers_[3]{};
    float deltas_[3]{};
    std::vector<LabelAnchor> anchors_;
    std::unique_ptr<render::primitives::FillRenderer> fillRenderer_;
    std::unique_ptr<render::primitives::LineSegmentRenderer> gridRenderer_;
    std::unique_ptr<render::primitives::LineSegmentRenderer> edgeRenderer_;
    std::unique_ptr<render::primitives::LineSegmentRenderer> axisRenderer_;
    bool prepared_ = false;
};

} // namespace volcano::plot

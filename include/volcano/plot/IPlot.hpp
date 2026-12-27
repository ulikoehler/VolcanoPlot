// volcano/plot/Plot.hpp — IPlot interface + Figure
#pragma once

#include "volcano/plot/Axes.hpp"
#include "volcano/plot/Cycler.hpp"
#include "volcano/plot/Events.hpp"
#include "volcano/plot/GridSpec.hpp"
#include "volcano/plot/Style.hpp"


#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace volcano::render { class Renderer; class VectorCanvas; class Cmd; }

namespace volcano::render::primitives { class ReduceRenderer; }
namespace volcano::plot {

class Navigation;
class Widget;
/// Interface implemented by all plot types (scatter, line, bar, pie, ...).
class IPlot {
public:
    virtual ~IPlot() = default;
    /// Called once to upload GPU resources (buffers, pipelines).
    virtual void prepare(render::Renderer& renderer) = 0;
    /// Called every frame BEFORE the render pass begins, on a dedicated
    /// pre-pass command buffer submitted ahead of the frame on the same
    /// queue. Use it for compute work that feeds vertex input (e.g. GPU
    /// line tessellation); the results must be consumed by draw() in the
    /// same frame. Default: no pre-pass work.
    virtual void preDraw(render::Cmd& cmd,
                         render::Renderer& renderer,
                         const Axes& axes, Rect2D rect) {
        (void)cmd; (void)renderer; (void)axes; (void)rect;
    }
    /// Called every frame to record draw commands.
    virtual void draw(render::Cmd& cmd, render::Renderer& renderer,
                      const Axes& axes, Rect2D rect) = 0;
    /// Contribute to autoscale (extend the viewport).
    virtual void contributeToAutoscale(Viewport& v) const = 0;
    /// Scale-aware autoscale contribution: called with the axes' scales
    /// so point-series plots can drop out-of-domain data (e.g.
    /// non-positive values on log axes). The default forwards to
    /// `contributeToAutoscale`.
    virtual void contributeToAutoscaleScaled(Viewport& v,
                                             const AxisScale& xscale,
                                             const AxisScale& yscale) const {
        (void)xscale; (void)yscale;
        contributeToAutoscale(v);
    }
    /// GPU-side autoscale contribution. Runs a parallel min/max reduce over
    /// the plot's uploaded GPU buffers when available. The default
    /// implementation falls back to the CPU `contributeToAutoscale`.
    /// Called only after `prepare()` has uploaded GPU resources.
    virtual void contributeToAutoscaleGpu(render::primitives::ReduceRenderer& reducer,
                                          Viewport& v) const;
    /// Legend label.
    [[nodiscard]] virtual std::string label() const { return {}; }
    /// Legend marker color.
    [[nodiscard]] virtual Color legendColor() const { return Color::black(); }
    /// Legend marker shape (default: filled square).
    [[nodiscard]] virtual LegendMarker legendMarker() const { return LegendMarker::Square; }
    /// mpl: line handles inherit the artist's linewidth (points).
    /// 0 → renderer default. Only used for LegendMarker::Line handles.
    [[nodiscard]] virtual float legendLineWidthPt() const { return 0.0f; }
    /// Legend entries. Default: a single handle from label()/legendColor()/
    /// legendMarker() when label() is non-empty; plots with several legend
    /// items (per-series) override to return multiple handles.
    [[nodiscard]] virtual std::vector<LegendHandle> legendEntries() const {
        if (label().empty()) return {};
        LegendHandle h{label(), legendColor(), legendMarker()};
        h.lineWidthPt = legendLineWidthPt();
        return {h};
    }
    /// mpl "sticky edges": image/quadmesh-style artists disable the 5%
    /// autoscale margin (imshow/pcolormesh/hist2d/hexbin request tight
    /// autoscaling). If any plot returns true, axes margins are skipped.
    [[nodiscard]] virtual bool tightAutoscale() const { return false; }
    /// True for 3D plots (matplotlib projection="3d") — the renderer
    /// suppresses the 2D spine rectangle and axis tick labels since
    /// mplot3d draws its own box/panes instead.
    [[nodiscard]] virtual bool is3D() const { return false; }
    /// mpl Axes3D.apply_aspect renders 3D content into a square region
    /// (centered within the axes rect). Returns the rect a plot should
    /// actually draw into; identity for 2D plots.
    [[nodiscard]] Rect2D drawRect(Rect2D r) const {
        if (!is3D() || r.width == r.height) return r;
        const int32_t s = int32_t(std::min(r.width, r.height));
        return {r.x + (int32_t(r.width) - s) / 2,
                r.y + (int32_t(r.height) - s) / 2,
                uint32_t(s), uint32_t(s)};
    }
    /// Mutable camera for 3D plots — used by interactive 3D rotation
    /// (Navigation drags update every 3D plot's camera on an axes).
    [[nodiscard]] virtual Camera3D* camera3D() noexcept { return nullptr; }
    /// Scalar value range for colormap-mapped plots (the "mappable"'s norm
    /// range in matplotlib — drives the colorbar's tick range). Empty for
    /// plots without a scalar mapping.
    [[nodiscard]] virtual std::optional<Range> valueRange() const { return {}; }

    // ── mpl ScalarMappable protocol ──────────────────────────────────
    /// Colormapped artists (imshow, scatter with a scalar `c` array,
    /// pcolormesh) expose their norm/colormap/array/clim here.
    /// `norm()` returning nullptr marks the artist as non-mappable.
    [[nodiscard]] virtual std::shared_ptr<Normalize> norm() const {
        return nullptr;
    }
    /// mpl `set_norm` — replace the normalization.
    virtual void setNorm(std::shared_ptr<Normalize>) {}
    /// mpl `cmap` — the colormap in use; nullptr when not colormapped.
    [[nodiscard]] virtual const Colormap* cmap() const { return nullptr; }
    /// mpl `set_cmap` — replace the colormap.
    virtual void setCmap(const Colormap&) {}
    /// mpl `set_array` — replace the scalar array driving colormapping.
    virtual void setArray(std::vector<float>) {}
    /// mpl `get_array` — the scalar array (empty when none).
    [[nodiscard]] virtual std::vector<float> array() const { return {}; }
    /// mpl `set_clim(vmin, vmax)` — explicit norm bounds; a nullopt
    /// bound keeps/derives the current one (autoscale).
    virtual void setClim(std::optional<float>, std::optional<float>) {}
    /// Apply style defaults that mpl resolves at artist construction
    /// (e.g. `lines.linewidth` as the Line2D lw default). Called by
    /// Axes::addPlot after applyCycleProps so precedence stays
    /// explicit > prop_cycle > rcParam default.
    virtual void applyStyleDefaults(const FigureStyle&) {}
    /// Apply one entry of the axes' property cycler (matplotlib
    /// axes.prop_cycle). Return true when the entry was consumed — the
    /// cycle position only advances for consuming plots. Called by
    /// Axes::addPlot before the plot is stored.
    virtual bool applyCycleProps(const CycleProps&) { return false; }
    /// How much of this artist's data lies inside the data-space box
    /// `xr`×`yr`, as a fraction 0..1. Used to score candidate corners
    /// for legend loc="best" (matplotlib picks the least-overlapping
    /// placement). Default 0 = no occupancy information.
    [[nodiscard]] virtual float occupancy(Range, Range) const {
        return 0.0f;
    }

    /// matplotlib `zorder`: plots are drawn in ascending zorder
    /// (stable — equal zorder keeps insertion order). Default 1.0 =
    /// mpl Collection/Patch; LinePlot overrides to 2.0, image plots
    /// (AxesImage) to 0.0.
    float zorder = 1.0f;
    /// matplotlib `rasterized`: stored for vector backends (PDF/SVG) which
    /// may embed the layer as a bitmap. No effect on raster rendering.
    bool rasterized = false;
    /// matplotlib `animated`: when blitting is active, animated artists
    /// are excluded from the captured background and re-drawn each frame
    /// over the restored snapshot.
    bool animated = false;
    /// matplotlib `visible`: invisible artists are skipped by the
    /// renderers (and by relim(visible_only=True)).
    bool visible = true;
    /// matplotlib `clip_on`: when false, the artist is not clipped to
    /// the axes rect — it may draw anywhere on the figure canvas.
    bool clipOn = true;
    /// mpl `sticky_edges`: data-space values the autoscale margin must
    /// not cross (e.g. a bar's baseline at 0 keeps ylim from padding
    /// below it). Only consulted when Axes::useStickyEdges is set.
    [[nodiscard]] virtual StickyEdges stickyEdges() const { return {}; }
    /// mpl `path_effects`: under-draw passes applied before the artist
    /// draws (matplotlib.patheffects). Empty = normal draw only.
    std::vector<PathEffect> pathEffects;
    /// mpl `transform=`: maps this artist's input coordinates to display
    /// pixels. null = the axes' data transform (default). Bound
    /// transforms (transAxes/transFigure/blended) read layout live.
    TransformPtr transform;
    /// mpl `transform.contains_branch(transData)`: whether the artist's
    /// transform feeds the axes' x/y data limits. Default = both axes.
    [[nodiscard]] std::pair<bool, bool> feedsData(const Axes& axes) const;
    /// Effective clip rect for raster draws: `axesRect` when clipOn,
    /// else the full canvas.
    [[nodiscard]] Rect2D clipRect(Rect2D axesRect,
                                  Extent2D canvas) const {
        return clipOn ? axesRect
                      : Rect2D{0, 0, canvas.width, canvas.height};
    }
    /// Same as clipRect, as a Vulkan scissor.
    [[nodiscard]] Rect2D clipRectVk(Rect2D axesRect,
                                        Extent2D canvas) const {
        auto r = clipRect(axesRect, canvas);
        return {r.x, r.y, r.width, r.height};
    }
    /// Hit-test (matplotlib `contains` / pick): true when the data-space
    /// point hits this layer. Default: never hit.
    virtual bool contains(const Axes&, Point2D) const { return false; }
    /// Owning axes — set by Axes::addPlot. Lets data mutators propagate
    /// the stale flag (matplotlib `artist.axes.stale`).
    void setOwner(Axes* ax) noexcept { owner_ = ax; }
    [[nodiscard]] Axes* owner() const noexcept { return owner_; }
    /// Mark the owning axes (and figure) stale — call from data mutators.
    void touch() noexcept;
    /// Whether this layer can emit native vector primitives
    /// (see emitVector). Used by the exporter to group raster fallback
    /// runs; `rasterized=true` forces fallback even when true.
    [[nodiscard]] virtual bool canEmitVector() const { return false; }
    /// Emit native vector primitives (PDF/SVG/EPS/PGF export) in figure
    /// pixel space, clipped to `rect` (the axes rect). Only called when
    /// canEmitVector() is true and `rasterized` is false. Non-const like
    /// draw(): geometry may be built lazily.
    virtual void emitVector(render::VectorCanvas&, const Axes&, Rect2D) {}

private:
    Axes* owner_ = nullptr;
};
} // namespace volcano::plot

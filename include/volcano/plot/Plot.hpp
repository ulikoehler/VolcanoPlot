// volcano/plot/Plot.hpp — IPlot interface + Figure
#pragma once

#include "volcano/plot/Axes.hpp"
#include "volcano/plot/Cycler.hpp"
#include "volcano/plot/Events.hpp"
#include "volcano/plot/GridSpec.hpp"
#include "volcano/plot/Style.hpp"


#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace volcano::render { class Renderer; class VectorCanvas; class Cmd; }

namespace volcano::render::primitives { class ReduceRenderer; }
#include "volcano/plot/IPlot.hpp"

namespace volcano::plot {

/// A Figure holds one or more Axes arranged in a grid.
enum class PlacementMode {
    Grid,            ///< Positioned via SubplotSpec in a GridSpec
    FigureFraction,  ///< Fraction of the figure rect (matplotlib add_axes([l,b,w,h]))
    Inset,           ///< Fraction of a parent axes' rect (inset_axes)
    Overlay,         ///< Same rect as a parent axes (twinx/twiny)
    Located,         ///< Adjacent to a parent axes (make_axes_locatable)
};

/// Side for located axes / twin ticks.
enum class Side { Left, Right, Bottom, Top };

struct AxesPlacement {
    std::unique_ptr<Axes> axes;
    SubplotSpec spec{};               ///< used when mode == Grid
    PlacementMode mode = PlacementMode::Grid;
    Axes* relTo = nullptr;            ///< parent axes for Inset/Overlay/Located
    // FigureFraction / Inset: fractional rect (of figure / parent rect)
    float fx = 0, fy = 0, fw = 0, fh = 0;
    // Located: which side of the parent, size fraction of parent extent,
    // pad fraction of figure.
    Side side = Side::Right;
    float locatedSize = 0.05f, locatedPad = 0.02f;
};

struct SubfigPlacement {
    std::unique_ptr<Figure> figure;
    SubplotSpec spec;
};

class Figure {
public:
    Figure();
    explicit Figure(uint32_t rows, uint32_t cols);
    explicit Figure(std::shared_ptr<GridSpec> grid);
    ~Figure(); // out-of-line: unique_ptrs to incomplete types

    /// Add an Axes at grid position (row, col), spanning rowSpan×colSpan.
    Axes* addAxes(uint32_t row = 0, uint32_t col = 0,
                  uint32_t rowSpan = 1, uint32_t colSpan = 1);
    /// Add an Axes for a SubplotSpec (from any GridSpec, incl. nested).
    /// For specs from a GridSpec the figure doesn't own, call
    /// adoptGrid() first to keep it alive (Python bindings do this
    /// automatically).
    Axes* addAxes(const SubplotSpec& spec);
    /// Retain a foreign GridSpec for the figure's lifetime — SubplotSpec
    /// holds raw GridSpec pointers, so the grid must outlive the figure.
    void adoptGrid(std::shared_ptr<GridSpec> g) {
        if (g) retiredGrids_.push_back(std::move(g));
    }
    /// Add an Axes at a figure-fraction rect [left, bottom, width, height]
    /// (matplotlib fig.add_axes([l, b, w, h])).
    Axes* addAxesFraction(float l, float b, float w, float h);

    /// matplotlib subplot2grid: create/reset the top grid to `shape` and
    /// add an axes at `loc` spanning (rowSpan, colSpan).
    Axes* subplot2grid(std::pair<uint32_t, uint32_t> shape,
                       std::pair<uint32_t, uint32_t> loc,
                       uint32_t rowSpan = 1, uint32_t colSpan = 1);

    /// matplotlib subplot_mosaic: grid of string labels. Each unique label
    /// becomes an axes spanning its cells; "." leaves a cell empty.
    /// Returns label → Axes* in insertion order.
    std::map<std::string, Axes*>
    subplotMosaic(const std::vector<std::vector<std::string>>& layout);

    /// Add a nested figure covering `spec` (matplotlib subfigures).
    Figure* addSubfigure(const SubplotSpec& spec,
                         uint32_t rows = 1, uint32_t cols = 1);
    /// Split the whole figure into rows×cols subfigures.
    std::vector<Figure*> subfigures(uint32_t rows, uint32_t cols);

    /// Overlay axes sharing `parent`'s rect; sharesX links the x viewport
    /// (twinx: shared x, y ticks on right) or the y viewport (twiny).
    Axes* twinx(Axes& parent);
    Axes* twiny(Axes& parent);
    /// Inset axes: fraction rect (x, y, w, h) inside `parent` (inset_axes).
    Axes* insetAxes(Axes& parent, float x, float y, float w, float h);
    /// Axes adjacent to `parent` (make_axes_locatable append_axes).
    /// `size` is a fraction of the parent's extent, `pad` a fraction of the
    /// figure extent.
    Axes* appendAxes(Axes& parent, Side side, float size, float pad);

    /// Layout all axes within the given pixel extent.
    void layout(Extent2D extent);
    /// Layout within an explicit rect (used for subfigures).
    void layoutInRect(Rect2D rect);

    /// matplotlib subplots_adjust: set the top-level grid margins and gaps.
    void subplotsAdjust(float left, float bottom, float right, float top,
                        float wspace, float hspace);
    /// matplotlib tight_layout / constrained_layout toggles.
    void setTightLayout(bool on) { tightLayout_ = on; markStale(); }
    void setConstrainedLayout(bool on) { constrainedLayout_ = on; markStale(); }
    /// mpl `fig.get_tight_layout` / `get_constrained_layout`.
    [[nodiscard]] bool tightLayout() const noexcept { return tightLayout_; }
    [[nodiscard]] bool constrainedLayout() const noexcept {
        return constrainedLayout_;
    }
    /// mpl layout-engine parameters (matplotlib.layout_engine):
    /// tight `rect` (l, b, r, t figure fractions the subplots fit
    /// into), `pad` scale relative to the mpl default 1.08, and
    /// constrained inter-axes spacing (figure fractions).
    std::optional<std::array<float, 4>> tightRect;
    float tightPadScale = 1.0f;
    float constrainedWSpace = 0.15f;
    float constrainedHSpace = 0.15f;

    [[nodiscard]] const std::vector<AxesPlacement>& placements() const noexcept { return placements_; }
    /// mpl draw order: placements sorted by axes zorder (stable).
    [[nodiscard]] std::vector<const AxesPlacement*> axesDrawOrder() const;
    [[nodiscard]] const std::vector<SubfigPlacement>& subfigs() const noexcept { return subfigs_; }
    [[nodiscard]] GridSpec& grid() noexcept { return *grid_; }
    [[nodiscard]] const GridSpec& grid() const noexcept { return *grid_; }
    [[nodiscard]] FigureStyle& style() noexcept { return style_; }
    [[nodiscard]] const FigureStyle& style() const noexcept { return style_; }

    void setTitle(std::string t) { style_.title.text = std::move(t); markStale(); }
    /// matplotlib fig.autofmt_xdate: rotate bottom x tick labels and reserve
    /// space for date labels when every axes is a grid subplot.
    void autofmtXDate(float bottom = 0.2f, float rotation = 30.0f,
                      std::string_view halign = "right",
                      std::string_view which = "major");

    /// matplotlib `fig.suptitle` — figure-level centered title.
    void suptitle(std::string t) { style_.title.text = std::move(t); markStale(); }
    /// mpl `fig.text(x, y, s)` — a figure-fraction TextAnnotation
    /// (x, y in figure coords, Y-up). Returns the stored text.
    TextAnnotation& text(float x, float y, std::string s);
    /// mpl `fig.texts` — figure-level text artists.
    [[nodiscard]] const std::vector<TextAnnotation>& texts() const noexcept {
        return figTexts_;
    }
    [[nodiscard]] std::vector<TextAnnotation>& texts() noexcept {
        return figTexts_;
    }
    /// mpl `fig.clear()` / `plt.clf` — remove all axes, subfigures,
    /// texts, legends and sup-labels; keep figure style/dpi.
    void clear();
    /// matplotlib `fig.supxlabel` / `fig.supylabel` — figure-level axis
    /// labels (bottom center / left center, rotated).
    void supxlabel(std::string t) { supXlabel_ = std::move(t); markStale(); }
    void supylabel(std::string t) { supYlabel_ = std::move(t); markStale(); }
    /// mpl fig.supxlabel(t, **fontkwargs) fonts + colors.
    FontProperties supXlabelFont{.size = 12.0f};
    FontProperties supYlabelFont{.size = 12.0f};
    Color supXlabelColor = Color::black();
    Color supYlabelColor = Color::black();
    [[nodiscard]] const std::string& supxlabel() const { return supXlabel_; }
    [[nodiscard]] const std::string& supylabel() const { return supYlabel_; }

    /// Merge viewports of axes linked via shareX/shareY. Called by layout().
    void syncSharedAxes();

    // --- Interaction (§11) ---
    /// Flat list of every axes (including subfigures), layout order.
    [[nodiscard]] std::vector<Axes*> allAxes();
    [[nodiscard]] std::vector<const Axes*> allAxes() const;
    /// Event canvas — mpl's `fig.canvas.mpl_connect(...)`.
    [[nodiscard]] EventCanvas& canvas() noexcept { return canvas_; }
    /// Navigation toolbar controller (lazily created).
    [[nodiscard]] Navigation& nav();
    /// True once nav() has created the controller (renderers draw the
    /// zoom rubber-band only when interaction is in use).
    [[nodiscard]] bool navCreated() const noexcept { return nav_ != nullptr; }
    /// Add an interactive widget; the figure owns it.
    template <class T, class... Args>
    T* addWidget(Args&&... args) {
        auto w = std::make_unique<T>(std::forward<Args>(args)...);
        auto* p = w.get();
        widgets_.push_back(std::move(w));
        return p;
    }
    [[nodiscard]] std::vector<std::unique_ptr<Widget>>& widgets() noexcept {
        return widgets_;
    }
    /// Pixel rect the figure was last laid out into (transFigure space).
    [[nodiscard]] const Rect2D& figRect() const noexcept { return figRect_; }
    /// Figure DPI (style.dpi) — used by offset_copy / point conversions.
    [[nodiscard]] float dpi() const noexcept { return style_.dpi; }
    /// mpl `fig.transFigure`: figure fraction → display pixels.
    [[nodiscard]] TransformPtr transFigure() const;

    /// mpl `fig.align_xlabels/align_ylabels/align_labels` — persistent:
    /// on every draw the renderer equalizes label depth across each
    /// subplot row/column group (bottom xlabels share their rowspan.stop
    /// row, top labels rowspan.start; left ylabels colspan.start, right
    /// labels colspan.stop). Axes without a SubplotSpec are skipped.
    void alignXlabels() noexcept { alignXLabels_ = true; markStale(); }
    void alignYlabels() noexcept { alignYLabels_ = true; markStale(); }
    void alignLabels() noexcept { alignXlabels(); alignYlabels(); }
    [[nodiscard]] bool alignXLabels() const noexcept { return alignXLabels_; }
    [[nodiscard]] bool alignYLabels() const noexcept { return alignYLabels_; }

    /// matplotlib `fig.legend` — a figure-level legend collecting
    /// handles from all axes, anchored in figure coordinates. `loc`
    /// resolves against the canvas edge; configure via figureLegend().
    void legend(std::string_view loc = "upper right") {
        figLegend_.visible = true;
        figLegend_.location = std::string(loc);
        markStale();
    }
    /// Figure-level legend config (enables the legend on write access,
    /// mirroring Axes::style().legend).
    [[nodiscard]] LegendStyle& figureLegend() noexcept {
        figLegend_.visible = true;
        markStale();
        return figLegend_;
    }
    [[nodiscard]] const LegendStyle& figureLegend() const noexcept {
        return figLegend_;
    }

    /// mpl `ax.remove()`: detach the axes from the figure and return
    /// ownership (nullptr when not a child). The removed axes stays
    /// usable and can be re-added.
    std::unique_ptr<Axes> removeAxes(const Axes* ax);
    /// Attach a previously-detached axes (mpl Artist.set_figure moves an
    /// axes between figures). The axes keeps its stored SubplotSpec if
    /// it had one; otherwise it fills the figure.
    Axes* attachAxes(std::unique_ptr<Axes> ax);
    /// mpl `ax.set_position([l, b, w, h])`: re-place the axes as a
    /// figure-fraction rect (drops any grid placement).
    void setAxesFraction(Axes* ax, float l, float b, float w, float h);
    /// mpl `ax.set_subplotspec` — reposition a grid-placed axes onto a
    /// (possibly different) SubplotSpec.
    void setAxesSubplotSpec(Axes* ax, const SubplotSpec& spec);

    /// Hit-test: topmost axes containing canvas pixel (x, y), or nullptr.
    [[nodiscard]] Axes* axesAt(float x, float y);
    /// Dispatch a raw event: fills `inaxes`/`dataPos`, emits on the canvas,
    /// then feeds widgets and the navigation controller.
    void dispatch(Event e);

    // --- Stale tracking (matplotlib `figure.stale`) ---
    /// Mark the figure dirty — the next draw must re-render.
    void markStale() noexcept { stale_ = true; }
    /// True when the figure or any axes was mutated since the last draw.
    [[nodiscard]] bool stale() const;
    /// Clear the stale flag on the figure and every axes (after a draw).
    void setStale(bool v);

private:
    std::shared_ptr<GridSpec> grid_;
    /// Grids replaced by subplotMosaic/subplot2grid/subfigures — kept alive
    /// because existing SubplotSpecs hold raw GridSpec pointers.
    std::vector<std::shared_ptr<GridSpec>> retiredGrids_;
    FigureStyle style_;
    std::string supXlabel_, supYlabel_;
    /// mpl `fig.texts` — figure-level text artists (fig.text).
    std::vector<TextAnnotation> figTexts_;
    std::vector<AxesPlacement> placements_;
    std::vector<SubfigPlacement> subfigs_;
    bool stale_ = true;
    bool tightLayout_ = false;
    bool constrainedLayout_ = false;
    bool alignXLabels_ = false, alignYLabels_ = false;
    LegendStyle figLegend_;
    Rect2D figRect_{};

    EventCanvas canvas_;
    std::unique_ptr<Navigation> nav_;
    std::vector<std::unique_ptr<Widget>> widgets_;

    /// Legend drag state (mpl legend.draggable()): the axes whose legend
    /// is being dragged and the pointer position at the last event.
    Axes* legendDragAxes_ = nullptr;
    Point2D legendDragLast_{};
    /// Draggable TextAnnotation/Annotation: pointer to its dragOffset.
    Point2D* artistDrag_ = nullptr;
    Point2D artistDragLast_{};
    /// Legend drag handling; returns true when the event was consumed.
    bool legendDragEvent(const Event& e);
    /// Draggable text/annotation handling; true when event consumed.
    bool artistDragEvent(const Event& e);

    /// Compute effective grid margins for tight/constrained layout.
    void computeTightMargins(Extent2D extent);
    /// Apply aspect-ratio adjustment to axes rects after grid layout.
    void applyAspect();
};

} // namespace volcano::plot

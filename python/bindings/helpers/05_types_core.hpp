// Helper module: 05_types_core
#pragma once
#include "04_images_text.hpp"
namespace vpbind {
/// Owns the headless backend + renderer + figure.
class PyFigure {
public:
    /// Tag ctor for subviews — no backend/renderer/figure init.
    struct SubviewTag {};
    explicit PyFigure(SubviewTag) {}

    PyFigure(uint32_t w, uint32_t h, float dpi) {
        bundle_ = gpuBundleFor(w, h);
        figure_.style().dpi = dpi;
    }
    /// mpl SubFigure view: a child `plot::Figure` living inside the
    /// parent's placements; shares the root backend/renderer.
    template <typename T = PyFigure>
    static std::shared_ptr<T> subview(
        std::shared_ptr<PyFigure> root, plot::Figure* sub) {
        auto f = std::shared_ptr<T>(new T(SubviewTag{}),
            [](T* p) { p->root_.reset(); delete p; });
        f->root_ = std::move(root);
        f->sub_ = sub;
        return f;
    }

    plot::Axes* addAxes() { return fig().addAxes(0, 0); }
    plot::Axes* addAxesFraction(float l, float b, float w, float h) {
        return fig().addAxesFraction(l, b, w, h);
    }

    /// The figure this handle refers to (root figure, or the subfigure
    /// for SubFigure handles).
    plot::Figure& fig() { return sub_ ? *sub_ : figure_; }
    const plot::Figure& fig() const {
        return sub_ ? *sub_ : figure_;
    }
    /// Backend/renderer always live on the root figure.
    backend::IBackend* backend() {
        return root_ ? root_->backend() : bundle_->backend.get();
    }
    render::Renderer* renderer() {
        return root_ ? root_->renderer() : bundle_->renderer.get();
    }
    plot::Extent2D extent() { return backend()->extent(); }

    /// Resize the canvas. The figure migrates to the pooled bundle for
    /// the target size — all bundles share the device, so prepared
    /// plot resources and pipelines remain valid (compatible passes).
    void resizeBackend(uint32_t w, uint32_t h) {
        // Subfigures resize their root (mpl semantics: the canvas).
        if (root_) { root_->resizeBackend(w, h); return; }
        auto e = backend()->extent();
        if (e.width == w && e.height == h) return;
        bundle_ = gpuBundleFor(w, h);
    }

    bool savefig(const std::string& path,
                 const encode::SaveOptions& opts = {}) {
        // mpl renders the whole canvas — a subfigure saves its root.
        if (root_) return root_->savefig(path, opts);
        return renderer()->savefig(figure_, path, opts);
    }

    std::vector<encode::VariantResult> savefigVariants(
        std::span<const encode::SaveVariant> variants,
        const encode::SaveOptions& opts = {}) {
        if (root_) return root_->savefigVariants(variants, opts);
        return renderer()->savefigVariants(figure_, variants, opts);
    }

    std::vector<encode::VariantResult> savefigVariantsToMemory(
        std::span<const encode::SaveVariant> variants,
        const encode::SaveOptions& opts = {}) {
        if (root_) return root_->savefigVariantsToMemory(variants, opts);
        return renderer()->savefigVariantsToMemory(figure_, variants, opts);
    }

    // Declaration order = destruction order (reversed): the figure
    // (whose plots hold GPU buffers) dies before the pooled bundle.
    std::shared_ptr<PyGpuBundle> bundle_;
    plot::Figure figure_;
    /// Subfigure view state (nullptr for root figures).
    std::shared_ptr<PyFigure> root_;
    plot::Figure* sub_ = nullptr;
    /// mpl Figure._axstack current axes — set when an Axes is added to
    /// this figure, read by gca()/sca().
    plot::Axes* currentAx_ = nullptr;
    /// mpl ax.containers / ax.tables registries (add_container/add_table
    /// plus the container-returning plot helpers).
    std::unordered_map<const plot::Axes*, py::list> containers_;
    std::unordered_map<const plot::Axes*, py::list> tables_;
    /// mpl axes_locator callables (set_axes_locator) — kept with a
    /// weak owner so locators can be invoked from ensureLayout.
    struct AxesLocatorEntry {
        py::object locator;
        std::weak_ptr<PyFigure> owner;
    };
    std::unordered_map<const plot::Axes*, AxesLocatorEntry>
        axesLocators_;
    /// mpl Axes._current_image — last ScalarMappable added per axes
    /// (read by gci/colorbar when no mappable is passed).
    std::unordered_map<const plot::Axes*, py::object> currentMappable_;
    /// mpl Figure.number — the pyplot figure() `num` (0 = unmanaged).
    int num_ = 0;
    /// mpl figure label (figure(num=str) / fig.set_label()).
    std::string label_;
    /// mpl Figure._layout_engine — the installed layout engine object
    /// (LayoutEngine subclass), or None.
    py::object layoutEngine_ = py::none();
    /// Per-artist free-form property store backing the generic Artist
    /// API (agg_filter, urls, gid, … that have no C++ field).
    py::dict props_;
};
/// mpl matplotlib.figure.SubFigure — a child figure placed inside the
/// parent's layout (returned by fig.subfigures / add_subfigure).
struct PySubFigure : PyFigure {
    using PyFigure::PyFigure;
};
struct PyGridSpec;
/// Non-owning view of an Axes inside a PyFigure.
struct PyAxes {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax;
    /// mpl `ax.remove()`: keeps a detached axes alive and usable.
    std::shared_ptr<plot::Axes> owned;
    /// When created via fig.add_subplot(gs[i,j]): keeps the GridSpec
    /// (and its parent chain) alive — the spec holds raw grid ptrs.
    std::shared_ptr<PyGridSpec> gsKeepAlive;
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl Line2D handle — keeps the figure alive; `set_data`/`set_xdata`/
/// `set_ydata` update the GPU buffer in place (memcpy when the new data
/// fits the existing allocation) and mark the figure stale.
struct PyLine2D {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::LinePlot* line;
    /// mpl remove(): the detached artist's ownership lives here so the
    /// handle stays usable (re-addable) like a real mpl artist.
    std::shared_ptr<plot::IPlot> owned;
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl matplotlib.lines.AxLine handle — infinite line through xy1/xy2.
struct PyAxLine {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::AxLine* axl = nullptr;
    /// mpl remove(): detached ownership keeps the handle usable.
    std::shared_ptr<plot::IPlot> owned;
    /// mpl free-form Artist properties (gid, url, picker, …).
    py::dict props_;

};
/// mpl PathCollection handle for scatter (set_offsets).
struct PyCollection {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::ScatterPlot* scatter;
    std::shared_ptr<plot::IPlot> owned;  ///< after remove()
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl ax.xaxis / ax.yaxis proxy — locator/formatter accessors.
struct PyAxis {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax;
    bool isX;
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl matplotlib.axis.XAxis/YAxis — same proxy, typed per-axis.
struct PyXAxis : PyAxis {};
struct PyYAxis : PyAxis {};
/// mpl tick-label Text handle (from get_xticklabels/Axis.get_ticklabels).
/// Virtual artist: `loc`/`index` resolve against the tick list computed
/// for the current viewport; style mutators write through to the axis'
/// tickFont/labelColor (matplotlib stores one Text per tick — we apply
/// per-axis like plt.setp(ax.get_xticklabels(), ...) does in practice).
struct PyTickLabel {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax;
    bool isX;
    bool minor = false;
    int index = -1;      ///< -1 → the axis label (mpl Axis.label)
    float loc = 0.0f;
    plot::TickConfig& tc() const {
        return isX ? ax->style().xAxis.ticks : ax->style().yAxis.ticks;
    }
    plot::AxisStyle& as() const {
        return isX ? ax->style().xAxis : ax->style().yAxis;
    }
    void touch() const { if (ax) ax->touch(); }
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl tick-mark / grid-line Line2D handle (from get_xticklines /
/// get_xgridlines / Tick.tick1line etc.).
struct PyTickLine {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax;
    bool isX;
    bool minor = false;
    bool grid = false;
    float loc = 0.0f;
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl Tick object (from Axis.get_major_ticks/get_minor_ticks).
struct PyTick {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax;
    bool isX;
    bool minor = false;
    int index = 0;
    float loc = 0.0f;
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl matplotlib.axis.XTick/YTick — same proxy, typed per-axis.
struct PyXTick : PyTick {};
struct PyYTick : PyTick {};
/// mpl matplotlib.axis.Ticker — locator/formatter pair container.
struct PyTicker {
    py::object locator = py::none();
    py::object formatter = py::none();
};
/// mpl matplotlib.text.OffsetFrom — text offset from an artist/point.
struct PyTextOffsetFrom {
    py::object artist = py::none();
    py::object refCoord = py::none();
    py::object unit = py::str("points");
};
/// mpl Patch handle — `patches.Rectangle(...)` builds `spec` detached;
/// `ax.add_patch` copies it into a PatchCollection and returns a live
/// handle (`live` points into the collection — single-element vector,
/// stable address). `coll`/`ax` enable label + touch on mutation.
struct PyPatch {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::Collection* coll = nullptr;
    /// After remove(): the detached PatchCollection lives here so
    /// `live`/`coll` keep pointing at a valid object.
    std::shared_ptr<plot::IPlot> ownedColl;
    plot::Patch spec;
    plot::Patch* live = nullptr;
    plot::Patch& tgt() { return live ? *live : spec; }
    void touch() { if (ax) ax->touch(); }
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;
    /// mpl ConnectionPatch: endpoints + coordinate systems, resolved
    /// to data coords when added to an axes (axes/figure fraction map
    /// through that axes' rect).
    struct Conn {
        plot::Point2D a, b;
        std::string coordsA = "data", coordsB = "data";
        float shrinkA = 0.0f, shrinkB = 0.0f;
        float mutationScale = 10.0f;
        float headWidth = -1.0f, headLen = -1.0f;  // <0 → default
    };
    std::optional<Conn> conn;
    /// mpl Shadow: points-space (dpi/72-scaled) offset applied at add
    /// time using the axes' current transform.
    std::optional<std::pair<float, float>> ptOffset;

};
/// mpl Collection handle — factory-built unique_ptr until `add_collection`
/// moves it into the axes; afterwards `live` aliases the owned object.
struct PyColl {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    std::unique_ptr<plot::Collection> owned;
    /// After remove(): detached ownership (`live` stays valid).
    std::shared_ptr<plot::IPlot> ownedPlot;
    plot::Collection* live = nullptr;
    plot::Collection& tgt() { return live ? *live : *owned; }
    void touch() { if (ax) ax->touch(); }
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl Widget handle — the figure owns the C++ widget; this struct keeps
/// the owning figure alive and retains registered Python callbacks.
struct PyWidget {
    std::shared_ptr<PyFigure> owner;
    plot::Widget* w = nullptr;
    std::vector<py::function> callbacks;
    PyAxes ax;  ///< axes the widget covers (selectors need it live)
    std::vector<std::string> labels;  ///< CheckButtons/RadioButtons
};
/// mpl fig.canvas proxy — mpl_connect/mpl_disconnect plus a headless
/// `dispatch` for driving widgets/events without a window.
struct PyCanvas {
    std::shared_ptr<PyFigure> owner;
    /// mpl FigureCanvasBase.callbacks — public callback registry.
    py::dict callbacks;
    /// mpl FigureCanvasBase.events — the supported event names.
    py::list events;
    /// mpl FigureCanvasBase.button_pick_id / scroll_pick_id.
    int buttonPickId = -1, scrollPickId = -1;
};
/// mpl backend_bases.Event family — Python-side event objects.
/// LocationEvent adds x/y/inaxes/xdata/ydata; MouseEvent adds
/// button/step/dblclick; KeyEvent adds key; PickEvent adds
/// mouseevent/artist; ResizeEvent adds width/height.
struct PyBbEvent {
    std::string name;
    std::shared_ptr<PyFigure> fig;
    py::object guiEvent = py::none();
    float x = 0.0f, y = 0.0f;
    plot::Axes* inaxes = nullptr;
    float xdata = 0.0f, ydata = 0.0f;
    bool hasData = false;
    int button = 0;
    bool dblclick = false;
    float step = 0.0f;
    std::string key;
    int width = 0, height = 0;
    py::object artist = py::none();
    py::object mouseevent = py::none();
    py::object renderer = py::none();
};
struct PyLocationEvent : PyBbEvent {};
struct PyMouseEvent : PyLocationEvent {};
struct PyKeyEvent : PyLocationEvent {};
struct PyPickEvent : PyBbEvent {};
struct PyDrawEvent : PyBbEvent {};
struct PyResizeEvent : PyBbEvent {};
struct PyCloseEvent : PyBbEvent {};
/// mpl backend_bases.MouseButton values.
enum class PyMouseButton : int {
    Left = 1, Middle = 2, Right = 3, Back = 8, Forward = 9
};
} // namespace vpbind

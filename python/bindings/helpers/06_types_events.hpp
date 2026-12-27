// Helper module: 06_types_events
#pragma once
#include "05_types_core.hpp"
namespace vpbind {
/// mpl backend_bases.TimerBase — interval timer invoking callbacks.
struct PyTimer : std::enable_shared_from_this<PyTimer> {
    float interval = 1000.0f;  // mpl default: rcParams timer.interval
    bool singleShot = false;
    /// mpl TimerBase.callbacks — [(func, args, kwargs)].
    std::vector<std::tuple<py::object, py::tuple, py::dict>> callbacks;
    std::atomic<bool> running{false};
    std::thread thread;

    ~PyTimer() {
        running = false;
        if (thread.joinable()) thread.join();
    }
    PyTimer() = default;
    PyTimer(const PyTimer&) = delete;
    PyTimer& operator=(const PyTimer&) = delete;

    void start() {
        if (running.exchange(true)) return;
        thread = std::thread([this] {
            while (running.load()) {
                std::this_thread::sleep_for(
                    std::chrono::milliseconds(
                        std::max(1, int(interval))));
                if (!running.load()) break;
                decltype(callbacks) cbs;
                {
                    py::gil_scoped_acquire gil;
                    cbs = callbacks;
                }
                {
                    py::gil_scoped_acquire gil;
                    for (auto& [f, a, k] : cbs)
                        f(*a, **k);
                }
                if (singleShot) {
                    running = false;
                    break;
                }
            }
        });
    }
    void stop() {
        running = false;
        if (thread.joinable()) thread.join();
    }
};
/// mpl backend_bases.FigureManagerBase — canvas + num container.
struct PyFigureManager {
    std::shared_ptr<PyFigure> fig;
    int num = 0;
    std::string windowTitle;
};
/// mpl backend_bases.NavigationToolbar2 — toolbar facade over canvas.
struct PyNavToolbar {
    std::shared_ptr<PyFigure> fig;
    py::object canvas = py::none();
    std::string message;
};
/// mpl backend_bases.RendererBase — abstract renderer surface.
struct PyRendererBase {
    std::shared_ptr<PyFigure> fig;
};
/// mpl backend_bases.ToolContainerBase — tool container facade.
struct PyToolContainer {
    py::object toolmanager = py::none();
};
/// mpl backend_bases.StatusbarBase — status-message facade.
struct PyStatusbar {
    py::object toolmanager = py::none();
    std::string lastMessage;
};
/// mpl mathtext.MathTextParser — output type + parse surface.
struct PyMathTextParser {
    std::string output = "path";  // "path" | "agg" | "macosx"
};
/// mpl BarContainer — returned by ax.bar/barh, consumed by ax.bar_label.
/// Bars are positioned at integer indices (category-style).
struct PyBarContainer {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    std::vector<float> x, heights;
    float baseline = 0.0f;
    bool horizontal = false;
    /// Backing BarPlot (for remove()/property forwarding).
    plot::IPlot* plot = nullptr;
    std::shared_ptr<plot::IPlot> owned;  ///< after remove()
    /// mpl BarContainer.errorbar — ErrorbarContainer or None.
    py::object errorbar_ = py::none();
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl container.ErrorbarContainer — `lines` is the mpl
/// ``(data_line, caplines, barlinecols)`` triple of child artists.
struct PyErrorbarContainer {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::ErrorbarPlot* plot = nullptr;
    std::shared_ptr<plot::IPlot> owned;  ///< after remove()
    bool hasXerr = false, hasYerr = false;
    py::dict props_;
};
/// mpl container.StemContainer — markerline/stemlines/baseline.
struct PyStemContainer {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::StemPlot* plot = nullptr;
    std::shared_ptr<plot::IPlot> owned;  ///< after remove()
    py::dict props_;
};
/// mpl collections.EventCollection — per-position-row handle returned
/// by ax.eventplot (one collection per row).
struct PyEventCollection {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::EventPlot* plot = nullptr;
    size_t row = 0;
    std::shared_ptr<plot::IPlot> owned;  ///< after remove()
    py::dict props_;
};
/// mpl collections.QuadMesh — the pcolormesh/pcolor artist.
struct PyQuadMesh {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::PcolormeshPlot* plot = nullptr;
    std::shared_ptr<plot::IPlot> owned;  ///< after remove()
    py::dict props_;
};
/// mpl ax.spines['top'] proxy — single spine visibility.
struct PySpine {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax;
    std::string side;
    /// mpl spine_type — equals `side` for axis spines; arc spines may
    /// use 'arc'/'circle'. Empty → `side`.
    std::string spineType;
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

    [[nodiscard]] const std::string& stype() const {
        return spineType.empty() ? side : spineType;
    }
    /// Native spine spec when `side` is a real axes side.
    [[nodiscard]] plot::Axes::SpineSpec* spec() const {
        static const std::set<std::string> kSides =
            {"left", "right", "bottom", "top"};
        return (ax && kSides.count(side)) ? &ax->spine(side) : nullptr;
    }
    [[nodiscard]] const plot::Axes::SpineSpec* cspec() const {
        return spec();
    }
};
/// Per-axes extra spines state for the mpl Spines MutableMapping:
/// `custom` stores __setitem__-injected entries, `removed` sides
/// deleted via __delitem__ (mpl removes the spine from the dict, which
/// also drops it from drawing → we mark visible=False).
struct SpinesExtra {
    py::dict custom;
    std::set<std::string> removed;
};
/// Leaked deliberately — holds py::objects that must outlive
/// interpreter teardown ordering.
inline auto& spinesExtraMap() {
    static auto* m = new std::unordered_map<plot::Axes*, SpinesExtra>();
    return *m;
}
/// mpl spines.Spines — MutableMapping of side → Spine. `subset`
/// non-empty marks a SpinesProxy-like restricted view (mpl
/// SpinesProxy shares the parent's dict; ours shares the Axes).
struct PySpines {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;   ///< null → standalone from_dict map
    std::vector<std::string> subset;   ///< empty → all four sides
    py::dict standalone;              ///< ax==null backing store
    bool proxy = false;

    [[nodiscard]] std::vector<std::string> sides() const {
        static const std::vector<std::string> kAll =
            {"left", "right", "bottom", "top"};
        if (ax == nullptr) {
            std::vector<std::string> v;
            for (auto k : standalone)
                v.push_back(py::cast<std::string>(k.first));
            return v;
        }
        auto& ex = spinesExtraMap()[ax];
        std::vector<std::string> v;
        auto consider = [&](const std::string& s) {
            if (!ex.removed.count(s)) v.push_back(s);
        };
        if (subset.empty()) {
            for (auto& s : kAll) consider(s);
            for (auto k : ex.custom) {
                auto s = py::cast<std::string>(k.first);
                if (std::ranges::find(v, s) == v.end())
                    v.push_back(s);
            }
        } else {
            for (auto& s : subset) consider(s);
        }
        return v;
    }
};
/// mpl spines.SpinesProxy — shares the parent's mapping.
struct PySpinesProxy : PySpines {};
/// Membership test — sides() returns a temporary, so ranges::find
/// cannot be applied inline (dangling sentinel).
inline bool spHasSide(const PySpines& sp, const std::string& s) {
    auto v = sp.sides();
    return std::ranges::find(v, s) != v.end();
}
/// mpl Text artist — wraps an Axes::TextAnnotation (stable: the vector
/// is append-only within a render cycle; handles are refreshed per
/// access from ax.texts).
struct PyText {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;   ///< null → figure-level text (fig.text)
    plot::TextAnnotation* t = nullptr;
    void touch() {
        if (ax) ax->touch();
        else if (owner) owner->fig().markStale();
    }
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl `ax.title` / `fig.suptitle` — a Text artist over the axes or
/// figure TitleStyle (ax==nullptr → figure title).
struct PyTitle {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    /// Figure-level only: which artist this handle wraps (mpl exposes
    /// suptitle/supxlabel/supylabel as separate Text artists).
    enum class Which { Title, SupX, SupY } which = Which::Title;
    plot::TitleStyle& ts() const {
        return ax ? ax->style().title : owner->fig().style().title;
    }
    std::string text() const {
        if (which == Which::SupX) return owner->fig().supxlabel();
        if (which == Which::SupY) return owner->fig().supylabel();
        return ts().text;
    }
    void setText(const std::string& s) {
        if (which == Which::SupX) owner->fig().supxlabel(s);
        else if (which == Which::SupY) owner->fig().supylabel(s);
        else ts().text = s;
    }
    plot::FontProperties& font() const {
        if (which == Which::SupX) return owner->fig().supXlabelFont;
        if (which == Which::SupY) return owner->fig().supYlabelFont;
        return ts().font;
    }
    plot::Color& color() const {
        if (which == Which::SupX) return owner->fig().supXlabelColor;
        if (which == Which::SupY) return owner->fig().supYlabelColor;
        return ts().color;
    }
    void touch() {
        if (ax) ax->touch();
        else if (owner) owner->fig().markStale();
    }
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl Annotation artist (Text subclass) — wraps an Axes::Annotation.
struct PyAnnotation {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::Annotation* an = nullptr;
    void touch() { if (ax) ax->touch(); }
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl Quiver artist handle — reference for ax.quiverkey and property
/// access.
struct PyQuiver {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::QuiverPlot* quiver = nullptr;
    std::shared_ptr<plot::IPlot> owned;  ///< after remove()
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl matplotlib.quiver.QuiverKey handle (ax.quiverkey result).
struct PyQuiverKey {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::QuiverKeyPlot* key = nullptr;
    std::shared_ptr<plot::IPlot> owned;  ///< after remove()
    /// mpl free-form Artist properties (gid, url, picker, …).
    py::dict props_;

};
/// mpl matplotlib.quiver.Barbs handle (ax.barbs result).
struct PyBarbs {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::BarbsPlot* barbs = nullptr;
    std::shared_ptr<plot::IPlot> owned;  ///< after remove()
    /// mpl free-form Artist properties (gid, url, picker, …).
    py::dict props_;

};
/// mpl matplotlib.streamplot.StreamplotSet container — `lines` is the
/// streamline collection, `arrows` the arrowhead patches.
struct PyStreamplotSet {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::StreamPlot* sp = nullptr;
    std::shared_ptr<plot::IPlot> owned;  ///< after remove()
    /// mpl free-form Artist properties (gid, url, picker, …).
    py::dict props_;

};
/// Generic artist handle for introspection (ax.artists / get_children
/// entries that aren't Line2D/Collection/Patch/Text/Image).
///
/// `channel` marks a virtual child artist of a composite plot
/// (errorbar/stem/event): style methods route to the child's native
/// config field instead of the whole plot.
struct PyArtist {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::IPlot* artist = nullptr;
    std::shared_ptr<plot::IPlot> owned;  ///< after remove()
    /// "" → the whole artist. Otherwise a named sub-artist:
    /// errorbar: "data_line"|"caplines"|"barlinecols"
    /// stem:     "markerline"|"stemlines"|"baseline"
    /// event:    "row:<i>"
    std::string channel;
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
} // namespace vpbind

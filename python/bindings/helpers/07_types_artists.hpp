// Helper module: 07_types_artists
#pragma once
#include "06_types_events.hpp"
namespace vpbind {
/// mpl ContourSet handle (contour/contourf result). Wraps the plot
/// object; `clabel` toggles level labels on it.
struct PyContourSet {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::IPlot* cs = nullptr;
    std::shared_ptr<plot::IPlot> owned;  ///< after remove()
    /// config access for both ContourPlot and ContourfPlot.
    plot::ContourConfig* cfg() const {
        if (auto* p = dynamic_cast<plot::ContourPlot*>(cs))
            return &p->mutableConfig();
        if (auto* p = dynamic_cast<plot::ContourfPlot*>(cs))
            return &p->mutableConfig();
        return nullptr;
    }
    void touch() { if (ax) ax->touch(); }
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl matplotlib.contour.QuadContourSet — the concrete class
/// ax.contour/ax.contourf instantiate (same native plot handle).
struct PyQuadContourSet : PyContourSet {};
/// mpl AxesImage handle (imshow/pcolorfast result).
struct PyImage {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::IPlot* img = nullptr;
    std::shared_ptr<plot::IPlot> owned;  ///< after remove()
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl InsetIndicator handle (ax.indicate_inset/_zoom result).
struct PyInsetIndicator {
    std::shared_ptr<PyFigure> owner;
    plot::InsetIndicator* ind = nullptr;
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
// ═══ vp.legend_handler ═══════════════════════════════════════════════

/// mpl legend_handler.HandlerBase — xpad/ypad padding (fontsize units)
/// plus an optional update_func that replaces create_artists.
struct PyHandlerBase {
    float xpad = 0.0f, ypad = 0.0f;
    py::object updateFunc = py::none();
    virtual ~PyHandlerBase() = default;
};
/// mpl HandlerNpoints — numpoints markers on the handle.
struct PyHandlerNpoints : PyHandlerBase {
    float markerPad = 0.3f;
    int numpoints = -1;     ///< mpl None → -1 → legend.numpoints
};
struct PyHandlerLine2D : PyHandlerNpoints {};
struct PyHandlerLine2DCompound : PyHandlerNpoints {};
struct PyHandlerLineCollection : PyHandlerNpoints {};
/// mpl HandlerNpointsYoffsets — markers at per-point y offsets.
struct PyHandlerNpointsYoffsets : PyHandlerNpoints {
    py::object yoffsets = py::none();
};
/// mpl HandlerRegularPolyCollection — sized markers (yoffsets+sizes).
struct PyHandlerRegularPolyCollection : PyHandlerNpointsYoffsets {
    py::object sizes = py::none();
};
struct PyHandlerCircleCollection : PyHandlerRegularPolyCollection {};
struct PyHandlerPathCollection : PyHandlerRegularPolyCollection {};
/// mpl HandlerPatch — filled rect handle; patch_func customizes it.
struct PyHandlerPatch : PyHandlerBase { py::object patchFunc = py::none(); };
struct PyHandlerStepPatch : PyHandlerBase {};
/// mpl HandlerTuple — one handle split across a tuple's artists.
struct PyHandlerTuple : PyHandlerBase {
    int ndivide = 1;
    std::optional<float> pad;
};
struct PyHandlerPolyCollection : PyHandlerBase {};
/// mpl HandlerErrorbar — errorbar handle with xerr/yerr bars.
struct PyHandlerErrorbar : PyHandlerNpoints {
    float xerrSize = 0.5f, yerrSize = -1.0f;
};
/// mpl HandlerStem — stem handle (markerline + stemlines + baseline).
struct PyHandlerStem : PyHandlerNpoints {
    float bottom = -1.0f;
    py::object yoffsets = py::none();
};
/// mpl Legend artist handle (ax.legend/fig.legend result). The legend
/// is axes/figure chrome (LegendStyle), so the handle mutates that.
struct PyLegend {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;   ///< null → figure-level legend
    plot::LegendStyle& ls() {
        return ax ? ax->style().legend : owner->fig().figureLegend();
    }
    void touch() { if (ax) ax->touch(); else owner->fig().setStale(true); }
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;
    /// mpl _legend_handler_map — set via set_legend_handler_map; none →
    /// the class default map.
    py::object handlerMapObj = py::none();
    /// Original artist handles passed to legend(handles=...) or
    /// collected at call time (mpl legendHandles source artists).
    py::list origHandles;

};
/// mpl legend.get_texts() element — a Text artist over the legend
/// label. `writable` means the label lives in
/// `LegendStyle::explicitHandles[index]` so `set_text` writes through
/// (collected plot labels are snapshots like mpl's Text proxy).
struct PyLegendText {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    size_t index = 0;
    std::string label;
    bool writable = false;
    plot::LegendStyle& ls() {
        return ax ? ax->style().legend : owner->fig().figureLegend();
    }
    void touch() { if (ax) ax->touch(); else owner->fig().setStale(true); }
    py::dict props_;
};
/// mpl Legend.legendPatch/get_frame() — the FancyBboxPatch frame
/// behind the legend box.
struct PyLegendFrame {
    PyLegend leg;
    plot::LegendStyle& ls() { return leg.ls(); }
    void touch() { leg.touch(); }
    py::dict props_;
};
/// mpl legend.DraggableLegend — wraps a Legend with drag state.
struct PyDraggableLegend {
    py::object legend;
    bool useBlit = false;
    std::string update = "loc";   ///< mpl update: 'loc' | 'bbox'
    bool gotArtist = false;
    py::tuple mouseCid;
    py::dict props_;
};
/// mpl Colorbar handle (fig.colorbar result). The strip is axes chrome
/// (style.colorbar on the parent axes), so the handle mutates that.
struct PyColorbar {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    py::object mappable;  // the artist passed to fig.colorbar, if any
    plot::ColorbarStyle& cbs() { return ax->style().colorbar; }
    void touch() { if (ax) ax->touch(); }
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl Colormap handle — wraps a const plot::Colormap* pointing into
/// the builtin statics or the registered-colormap map (both stable for
/// the process lifetime). Mutating methods (set_bad/…) write a
/// modified copy back into the registry under the same name — mpl's
/// global-singleton mutation semantics.
struct PyColormap {
    const plot::Colormap* cm = &plot::colormaps::viridis();
    /// Re-register a modified copy under the current name and repoint
    /// this handle (overrideBuiltin: the copy may shadow a builtin).
    const plot::Colormap& mutate(plot::Colormap next) {
        next.name = cm->name;
        cm = &plot::Colormap::registerCmap(std::move(next), true);
        return *cm;
    }
};
/// mpl cm.ScalarMappable — standalone norm+cmap+array holder accepted
/// by fig.colorbar(mappable) without an axes artist.
struct PyScalarMappable {
    std::shared_ptr<plot::Normalize> norm =
        std::make_shared<plot::NormalizeLinear>();
    const plot::Colormap* cm = &plot::colormaps::viridis();
    std::vector<float> arr;
};
/// mpl transforms.Bbox — axis-aligned bounding box; corners are kept
/// as passed (mpl stores unordered corner pairs).
struct PyBbox {
    double x0 = 0, y0 = 0, x1 = 1, y1 = 1;
    [[nodiscard]] double xMin() const { return std::min(x0, x1); }
    [[nodiscard]] double yMin() const { return std::min(y0, y1); }
    [[nodiscard]] double xMax() const { return std::max(x0, x1); }
    [[nodiscard]] double yMax() const { return std::max(y0, y1); }
    static PyBbox null() {
        double inf = std::numeric_limits<double>::infinity();
        return {inf, inf, -inf, -inf};
    }
    [[nodiscard]] bool isNull() const {
        return !(xMin() <= xMax()) || !(yMin() <= yMax());
    }
};
/// mpl transforms.TransformedBbox — a Bbox lazily mapped through a
/// transform. Snapshot semantics: the child bbox is held by value.
struct PyTransformedBbox {
    PyBbox bbox;
    plot::TransformPtr transform;
    /// The transformed 4-corner bounding box.
    [[nodiscard]] PyBbox resolved() const {
        const double xs[] = {bbox.x0, bbox.x1},
                     ys[] = {bbox.y0, bbox.y1};
        PyBbox out = PyBbox::null();
        for (double x : xs)
            for (double y : ys) {
                auto q = transform->apply({float(x), float(y)});
                out.x0 = std::min(out.x0, double(q.x));
                out.x1 = std::max(out.x1, double(q.x));
                out.y0 = std::min(out.y0, double(q.y));
                out.y1 = std::max(out.y1, double(q.y));
            }
        return out;
    }
};
/// mpl transforms.TransformedPath — a Path lazily mapped through a
/// transform.
struct PyTransformedPath {
    plot::Path path;
    plot::TransformPtr transform;
};
/// mpl Transform.get_affine: extract the 2D affine part. Affine2D
/// subclasses are returned directly; other affine transforms are
/// probed at the basis points to recover the matrix.
inline plot::Affine2D affineOf(const plot::Transform& t) {
    if (const auto* a = dynamic_cast<const plot::Affine2D*>(&t))
        return *a;
    const plot::Point2D o = t.apply({0, 0}), ex = t.apply({1, 0}),
                        ey = t.apply({0, 1});
    // matrix [[a c e],[b d f],[0 0 1]]
    return {ex.x - o.x, ex.y - o.y, ey.x - o.x, ey.y - o.y, o.x, o.y};
}
/// mpl `dateutil.rrule.weekday` — weekday constants MO..SU with an
/// optional occurrence index `n` (`MO(2)` = 2nd Monday).
struct PyWeekday {
    int weekday = 0;   ///< mpl convention: 0=Monday .. 6=Sunday
    int n = 0;         ///< 0 = every occurrence
};
/// mpl dates.RRuleLocator — ticks generated by a dateutil rrule /
/// rrulewrapper instance. The rule is asked for datetimes between the
/// view limits (expanded by the range delta, as mpl does).
class PyRRuleLocator : public plot::Locator {
public:
    py::object rule;
    explicit PyRRuleLocator(py::object r) : rule(std::move(r)) {}
    [[nodiscard]] std::vector<float>
    tickValues(float vmin, float vmax) const override {
        const auto d = tickValuesD(vmin, vmax);
        return {d.begin(), d.end()};
    }
    [[nodiscard]] std::vector<double>
    tickValuesD(double vmin, double vmax) const override;
};
inline std::vector<double>
PyRRuleLocator::tickValuesD(double vmin, double vmax) const {
    py::gil_scoped_acquire gil;
    auto mod = py::module_::import("datetime");
    py::object utc = mod.attr("timezone").attr("utc");
    // Match the rule's own tz-awareness — dateutil refuses to
    // compare naive and aware datetimes inside `between`.
    bool aware = true;
    try {
        py::object ds = rule.attr("_dtstart");
        aware = !ds.is_none() && !ds.attr("tzinfo").is_none();
    } catch (const py::error_already_set&) { aware = true; }
    auto toDt = [&](double days) {
        py::object dt = mod.attr("datetime").attr("fromtimestamp")(
            days * 86400.0, py::arg("tz") = utc);
        return aware ? dt : dt.attr("replace")(py::arg("tzinfo") = py::none());
    };
    auto toNum = [&](const py::object& o) {
        py::object o2 = o;
        if (!o2.attr("tzinfo").is_none())
            o2 = o2.attr("astimezone")(utc)
                      .attr("replace")(py::arg("tzinfo") = py::none());
        py::object td =
            o2.attr("__sub__")(mod.attr("datetime")(1970, 1, 1));
        const double S = td.attr("days").cast<int64_t>() * 86400.0 +
                         td.attr("seconds").cast<double>();
        return (S + td.attr("microseconds").cast<double>() / 1e6) /
               86400.0;
    };
    py::object start = toDt(vmin), stop = toDt(vmax);
    // mpl uses a calendar relativedelta (6 months), not a raw
    // timedelta — the two differ across month-length boundaries.
    py::object delta = py::module_::import("dateutil.relativedelta")
                           .attr("relativedelta")(stop, start);
    if (py::hasattr(rule, "set")) {
        // mpl _create_rrule expands dtstart/until by the span delta.
        try {
            rule.attr("set")(
                py::arg("dtstart") = start.attr("__sub__")(delta),
                py::arg("until") = stop.attr("__add__")(delta));
        } catch (const py::error_already_set&) {
            // datetime range caps (year 1 / 9999).
            rule.attr("set")(py::arg("dtstart") = start,
                             py::arg("until") = stop);
        }
    }
    py::object dates =
        rule.attr("between")(start, stop, py::arg("inc") = true);
    std::vector<double> out;
    for (auto d : dates)
        out.push_back(toNum(d.cast<py::object>()));
    if (out.empty()) {
        out.push_back(vmin);
        out.push_back(vmax);
    }
    return out;
}
// ── mpl offsetbox ─────────────────────────────────────────────────────

/// mpl offsetbox.TextArea — a text child for packers/anchored boxes.
struct PyTextArea {
    std::string s;
    plot::FontProperties font{.size = 10.0f};
    plot::Color color = plot::Color::black();
    py::dict props_;
};
/// mpl offsetbox.DrawingArea — fixed-size child (the SizeBar bar body).
struct PyDrawingArea {
    float width = 0, height = 0, xdescent = 0, ydescent = 0;
    bool clip = false;
    py::dict props_;
};
/// mpl offsetbox.PackerBase/HPacker/VPacker — child list + spacing.
struct PyPacker {
    py::list children;
    float pad = 0.0f, sep = 0.0f;
    std::string mode = "fixed";
    std::string align;
    std::optional<float> width, height;
    bool vertical = false;
    py::dict props_;
};
/// mpl offsetbox.HPacker — horizontal packer.
struct PyHPacker : PyPacker {
    PyHPacker() { vertical = false; }
};
/// mpl offsetbox.VPacker — vertical packer.
struct PyVPacker : PyPacker {
    PyVPacker() { vertical = true; }
};
} // namespace vpbind

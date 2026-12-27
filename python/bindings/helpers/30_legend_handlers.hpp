// Helper module: 30_legend_handlers — arbitrary legend handler factory
//
// mpl handler_map values are HandlerBase instances whose
// legend_artist()/update_func() produce the handle artists. VolcanoPlot
// renders handles natively from LegendHandle structs, so Python
// handlers return handle *specs* instead of artists:
//
//   * a dict  → one LegendHandle (keys below)
//   * a list/tuple of dicts → several LegendHandle entries
//   * None    → fall back to the plot's own legendEntries()
//
// LegendHandle dict keys (all optional; missing keys keep the plot's
// default entry values):
//   label, color, marker ("square"|"line"|"circle"|int),
//   points/numpoints, linewidth/line_width_pt,
//   edgecolor, markershape/marker_shape (marker spec),
//   line (bool), markersize/marker_size_pt,
//   ops: list of op dicts {kind: "line"|"rect"|"disc"|"marker",
//        x0,y0,x1,y1,size,width/width_pt,color,shape}
//
// Handler callables are invoked lazily at legend-collection time
// (mpl resolves handlers at draw time too). The callable is kept in a
// leaked registry so LegendStyle never holds a py::object whose
// destructor could run without the GIL.
#pragma once
#include "29_hoisted_lambdas.hpp"
#include <unordered_map>
namespace vpbind {

/// Leaked handler registry: id → Python callable/handler object.
/// Never destroyed → no py::object teardown without the GIL.
inline std::unordered_map<uint64_t, py::object>& legendPyHandlers() {
    static auto* m = new std::unordered_map<uint64_t, py::object>();
    return *m;
}
inline uint64_t legendPyHandlerId(const py::object& fn) {
    static uint64_t next = 1;
    auto& m = legendPyHandlers();
    for (auto& [k, v] : m)
        if (v.ptr() == fn.ptr()) return k;
    uint64_t id = next++;
    m.emplace(id, fn);
    return id;
}

/// "square"|"line"|"circle" (or int 0-2) → LegendMarker.
inline plot::LegendMarker legendMarkerFromPy(const py::object& o) {
    if (py::isinstance<py::int_>(o)) {
        int v = o.cast<int>();
        if (v < 0 || v > 2)
            throw std::invalid_argument("marker must be 0-2");
        return static_cast<plot::LegendMarker>(v);
    }
    auto s = o.cast<std::string>();
    if (s == "square") return plot::LegendMarker::Square;
    if (s == "line")   return plot::LegendMarker::Line;
    if (s == "circle") return plot::LegendMarker::Circle;
    throw std::invalid_argument(
        "legend marker must be 'square', 'line' or 'circle'");
}

/// Marker spec → MarkerStyle (chars, ints, PyMarkerStyle, None).
inline plot::MarkerStyle legendMarkerShapeFromPy(const py::object& o) {
    if (o.is_none()) return plot::MarkerStyle::None;
    if (py::isinstance<PyMarkerStyle>(o))
        return o.cast<PyMarkerStyle>().style;
    if (py::isinstance<py::int_>(o)) {
        int v = o.cast<int>();
        if (v < 0 || v > 11)
            throw std::invalid_argument("marker shape int must be 0-11");
        return static_cast<plot::MarkerStyle>(
            int(plot::MarkerStyle::TickLeft) + v);
    }
    if (py::isinstance<py::str>(o)) {
        auto s = o.cast<std::string>();
        if (s == "none" || s == "None" || s == "nothing" || s.empty())
            return plot::MarkerStyle::None;
        if (s.size() == 1)
            if (auto m = plot::markerFromChar(s[0])) return *m;
    }
    throw std::invalid_argument("unrecognized legend marker shape");
}

inline plot::LegendOpKind legendOpKindFromPy(const py::object& o) {
    auto s = o.cast<std::string>();
    if (s == "line" || s == "seg" || s == "lineseg")
        return plot::LegendOpKind::LineSeg;
    if (s == "rect" || s == "filledrect" || s == "box")
        return plot::LegendOpKind::FilledRect;
    if (s == "disc" || s == "circle") return plot::LegendOpKind::Disc;
    if (s == "marker") return plot::LegendOpKind::Marker;
    throw std::invalid_argument("legend op kind must be 'line', 'rect', "
                                "'disc' or 'marker'");
}

inline float legendDictF(const py::dict& d, std::initializer_list<const char*> keys,
                         float fallback = 0.0f) {
    for (auto* k : keys)
        if (d.contains(k)) return d[k].cast<float>();
    return fallback;
}

/// Apply one handle-spec dict onto `h` (fields not present keep `h`).
inline void applyLegendHandleDict(plot::LegendHandle& h,
                                  const py::object& item) {
    if (!py::isinstance<py::dict>(item))
        throw std::invalid_argument(
            "legend handle spec must be a dict");
    auto d = item.cast<py::dict>();
    if (d.contains("label"))
        h.label = d["label"].cast<std::string>();
    if (d.contains("color")) h.color = parseColor(d["color"]);
    if (d.contains("marker"))
        h.marker = legendMarkerFromPy(d["marker"]);
    if (d.contains("points") || d.contains("numpoints"))
        h.points = legendDictF(d, {"points", "numpoints"},
                               float(h.points)) ;
    if (d.contains("linewidth") || d.contains("line_width_pt") ||
        d.contains("lineWidthPt"))
        h.lineWidthPt = legendDictF(
            d, {"linewidth", "line_width_pt", "lineWidthPt"},
            h.lineWidthPt);
    if (d.contains("edgecolor") || d.contains("edge_color")) {
        auto k = d.contains("edgecolor") ? "edgecolor" : "edge_color";
        h.edgeColor = parseColor(d[k]);
    }
    if (d.contains("markershape") || d.contains("marker_shape") ||
        d.contains("markerShape")) {
        auto k = d.contains("markershape") ? "markershape"
                   : d.contains("marker_shape") ? "marker_shape"
                                                : "markerShape";
        h.markerShape = legendMarkerShapeFromPy(d[k]);
    }
    if (d.contains("line")) h.line = d["line"].cast<bool>();
    if (d.contains("markersize") || d.contains("marker_size_pt") ||
        d.contains("markerSizePt"))
        h.markerSizePt = legendDictF(
            d, {"markersize", "marker_size_pt", "markerSizePt"},
            h.markerSizePt);
    if (d.contains("ops")) {
        h.ops.clear();
        for (auto opObj : d["ops"].cast<py::sequence>()) {
            if (!py::isinstance<py::dict>(opObj))
                throw std::invalid_argument("legend op must be a dict");
            auto od = opObj.cast<py::dict>();
            plot::LegendHandleOp op;
            op.kind = legendOpKindFromPy(od["kind"]);
            op.x0 = legendDictF(od, {"x0"}, 0.0f);
            op.y0 = legendDictF(od, {"y0"}, 0.0f);
            op.x1 = legendDictF(od, {"x1"}, 1.0f);
            op.y1 = legendDictF(od, {"y1"}, 0.0f);
            op.size = legendDictF(od, {"size"}, 0.0f);
            op.widthPt = legendDictF(od, {"width", "width_pt", "widthPt"},
                                     0.0f);
            if (od.contains("color")) op.color = parseColor(od["color"]);
            if (od.contains("shape"))
                op.shape = legendMarkerShapeFromPy(od["shape"]);
            h.ops.push_back(op);
        }
    }
}

/// dict → LegendHandle (for handles= entries; absent fields default).
inline std::optional<plot::LegendHandle>
legendHandleFromSpec(const py::object& item) {
    if (!py::isinstance<py::dict>(item)) return std::nullopt;
    plot::LegendHandle h;
    applyLegendHandleDict(h, item);
    return h;
}

/// Convert a Python handler result (None | dict | sequence of dicts)
/// into LegendHandles, basing each on the plot's own entries.
inline std::vector<plot::LegendHandle>
legendSpecsToHandles(const py::object& res, const plot::IPlot& p) {
    auto base = const_cast<plot::IPlot&>(p).legendEntries();
    if (res.is_none()) return base;
    std::vector<plot::LegendHandle> out;
    auto push = [&](const py::object& item, size_t idx) {
        plot::LegendHandle h =
            base.empty() ? plot::LegendHandle{}
                         : base[idx % base.size()];
        applyLegendHandleDict(h, item);
        out.push_back(std::move(h));
    };
    if (py::isinstance<py::dict>(res)) {
        push(res, 0);
    } else if (py::isinstance<py::sequence>(res) &&
               !py::isinstance<py::str>(res)) {
        size_t i = 0;
        for (auto item : res.cast<py::sequence>()) push(item, i++);
    } else {
        throw std::invalid_argument(
            "legend handler must return a dict, a list of dicts, "
            "or None");
    }
    return out;
}

/// mpl handler_map factory: built-in Handler* params translate to
/// LegendHandle field overrides; handlers with update_func or arbitrary
/// callables run at legend-collection time and return handle specs.
inline std::function<std::vector<plot::LegendHandle>(
    const plot::IPlot&, const plot::Axes&)>
legendHandlerFn(const py::object& h, std::weak_ptr<PyFigure> owner) {
    // Python callback path: update_func set, or any non-built-in
    // callable / legend_artist provider.
    bool usePython = false;
    if (py::isinstance<PyHandlerBase>(h)) {
        usePython = !h.cast<const PyHandlerBase&>().updateFunc.is_none();
    } else {
        usePython = py::hasattr(h, "legend_artist") ||
                    py::hasattr(h, "__call__");
    }
    if (usePython) {
        uint64_t id = legendPyHandlerId(h);
        return [id, owner](const plot::IPlot& p, const plot::Axes& ax) {
            py::gil_scoped_acquire gil;
            auto& reg = legendPyHandlers();
            auto it = reg.find(id);
            if (it == reg.end())
                return const_cast<plot::IPlot&>(p).legendEntries();
            py::object fn = it->second;
            plot::Axes* axp = const_cast<plot::Axes*>(&ax);
            plot::IPlot* pp = const_cast<plot::IPlot*>(&p);
            PyArtist art{owner.lock(), axp, pp, nullptr, "", {}};
            py::object orig = py::cast(art);
            py::object res;
            if (py::hasattr(fn, "legend_artist")) {
                // mpl legend_artist(legend, orig_handle, fontsize,
                // handlebox) — legend/handlebox are None (vp draws
                // handles in normalized cell space).
                res = fn.attr("legend_artist")(
                    py::none(), orig,
                    py::float_(ax.style().legend.font.size), py::none());
            } else {
                res = fn(orig);
            }
            return legendSpecsToHandles(res, p);
        };
    }
    // Built-in param translation (no Python at draw time).
    int pts = -1;      // -1 → keep the plot's own points
    int marker = -1;   // -1 → keep the plot's own marker
    if (py::isinstance<PyHandlerNpoints>(h)) {
        int n = h.cast<const PyHandlerNpoints&>().numpoints;
        if (n >= 0) pts = n;
    }
    if (py::isinstance<PyHandlerPatch>(h) ||
        py::isinstance<PyHandlerStepPatch>(h) ||
        py::isinstance<PyHandlerPolyCollection>(h))
        marker = int(plot::LegendMarker::Square);
    return [pts, marker](const plot::IPlot& p, const plot::Axes&) {
        auto es = p.legendEntries();
        for (auto& e : es) {
            if (pts != -1) e.points = pts;
            if (marker >= 0) e.marker = plot::LegendMarker(marker);
        }
        return es;
    };
}

} // namespace vpbind

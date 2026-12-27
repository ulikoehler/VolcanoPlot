// Helper module: 18_axes_ticks
#pragma once
#include "17_markers_tables.hpp"
namespace vpbind {
inline void applyTickParams(plot::Axes& ax, bool isX,
                            const std::string& which, bool reset,
                            const py::kwargs& kw) {
    if (which != "major" && which != "minor" && which != "both")
        throw std::invalid_argument(std::format(
            "which must be 'major', 'minor', or 'both'; got '{}'",
            which));
    auto& as = isX ? ax.style().xAxis : ax.style().yAxis;
    auto& tc = as.ticks;
    auto& furn = isX ? ax.xFurniture() : ax.yFurniture();
    if (reset) {
        tc = plot::TickConfig{};
        furn = plot::Axes::AxisFurniture{};
    }
    bool maj = which == "major" || which == "both";
    bool min = which == "minor" || which == "both";
    for (auto item : kw) {
        auto k = item.first.cast<std::string>();
        py::object v =
            py::reinterpret_borrow<py::object>(item.second);
        if (k == "length" || k == "size") {
            float p = v.cast<float>();
            if (maj) tc.majorSize = p;
            if (min) tc.minorSize = p;
        } else if (k == "width") {
            float p = v.cast<float>();
            if (maj) tc.majorWidth = p;
            if (min) tc.minorWidth = p;
        } else if (k == "direction" || k == "tickdir") {
            auto d = v.cast<std::string>();
            if (d != "in" && d != "out" && d != "inout")
                throw std::invalid_argument(std::format(
                    "direction must be 'in', 'out', or 'inout'; got "
                    "'{}'", d));
            tc.direction = d;
        } else if (k == "pad") {
            float p = v.cast<float>();
            if (maj) tc.majorPad = p;
            if (min) tc.minorPad = p;
        } else if (k == "labelsize") {
            as.tickFont.size = fontSizePt(v);
        } else if (k == "labelcolor") {
            tc.labelColor = parseColor(v);
        } else if (k == "labelfontfamily") {
            as.tickFont.family = v.cast<std::string>();
        } else if (k == "rotation" || k == "labelrotation") {
            as.tickFont.rotation =
                rotationDeg(v) * float(M_PI) / 180.0f;
        } else if (k == "rotation_mode") {
            tc.labelRotationMode = v.cast<std::string>();
        } else if (k == "color") {
            as.color = parseColor(v);
        } else if (k == "colors") {
            auto c = parseColor(v);
            as.color = c;
            tc.labelColor = c;
        } else if (k == "gridOn") {
            as.grid = v.cast<bool>();
        } else if (k == "grid_color") {
            as.gridColor = parseColor(v);
        } else if (k == "grid_alpha") {
            as.gridColor.a = v.cast<float>();
        } else if (k == "grid_linewidth") {
            as.gridLineWidth = v.cast<float>();
        } else if (k == "grid_linestyle") {
            as.gridLineStyle = v.cast<std::string>();
        } else if (k == "zorder") {
            // Accepted for API parity; tick z-order is not layered in
            // this renderer.
        } else if (k == "left" || k == "bottom" || k == "right" ||
                   k == "top") {
            bool on = v.cast<bool>();
            bool near = (isX && k == "bottom") ||
                        (!isX && k == "left");
            // mpl maps left/bottom→tick1On, right/top→tick2On; the
            // mismatched-side keys are silently ignored there too.
            if ((isX && (k == "bottom" || k == "top")) ||
                (!isX && (k == "left" || k == "right"))) {
                if (near) furn.marksNear = on;
                else furn.marksFar = on;
            }
        } else if (k == "labelleft" || k == "labelbottom" ||
                   k == "labelright" || k == "labeltop") {
            bool on = v.cast<bool>();
            bool near = (isX && k == "labelbottom") ||
                        (!isX && k == "labelleft");
            if ((isX && (k == "labelbottom" || k == "labeltop")) ||
                (!isX && (k == "labelleft" || k == "labelright"))) {
                if (near) furn.labelsNear = on;
                else furn.labelsFar = on;
            }
        } else {
            throw std::invalid_argument(std::format(
                "keyword '{}' is not recognized; valid keywords are "
                "size, length, width, color, colors, tickdir, "
                "direction, pad, labelsize, labelcolor, "
                "labelfontfamily, rotation, labelrotation, "
                "rotation_mode, zorder, gridOn, grid_color, "
                "grid_alpha, grid_linewidth, grid_linestyle, left, "
                "bottom, right, top, labelleft, labelbottom, "
                "labelright, labeltop", k));
        }
    }
    ax.touch();
}
/// mpl handler_map key resolution: Python artist-class key → native
/// plot typeids. MRO-matched so subclassed artist classes resolve too.
inline std::vector<std::type_index>
legendKeyTypes(const py::object& key) {
    namespace p = volcano::plot;
    auto vp = py::module_::import("volcanoplot");
    auto builtins = py::module_::import("builtins");
    auto isSub = [&](const py::object& cls) {
        if (key.is(cls)) return true;
        if (!py::isinstance<py::type>(key)) return false;
        try {
            for (auto b : py::list(key.attr("__mro__")))
                if (py::reinterpret_borrow<py::object>(b).is(cls))
                    return true;
        } catch (...) {}
        return false;
    };
    std::vector<std::type_index> out;
    auto add = [&](std::type_index t) {
        if (std::ranges::find(out, t) == out.end()) out.push_back(t);
    };
    auto colls = vp.attr("collections");
    auto patches = vp.attr("patches");
    if (key.is(builtins.attr("tuple"))) {
        // mpl tuple keys match container-style artists.
        add(typeid(p::ErrorbarPlot)); add(typeid(p::StemPlot));
    }
    if (isSub(vp.attr("Line2D"))) add(typeid(p::LinePlot));
    if (isSub(vp.attr("PathCollection"))) add(typeid(p::ScatterPlot));
    else if (isSub(vp.attr("Collection"))) add(typeid(p::ScatterPlot));
    if (isSub(colls.attr("PolyCollection"))) add(typeid(p::FillBetweenPlot));
    if (isSub(colls.attr("LineCollection"))) {
        add(typeid(p::StemPlot)); add(typeid(p::EventPlot));
    }
    if (isSub(colls.attr("CircleCollection")) ||
        (py::hasattr(colls, "RegularPolyCollection") &&
         isSub(colls.attr("RegularPolyCollection"))))
        add(typeid(p::ScatterPlot));
    if (isSub(vp.attr("EventCollection"))) add(typeid(p::EventPlot));
    if (isSub(vp.attr("Patch"))) {
        add(typeid(p::BarPlot)); add(typeid(p::HistPlot));
        add(typeid(p::PiePlot));
    }
    if (isSub(vp.attr("QuadMesh"))) add(typeid(p::PcolormeshPlot));
    if (isSub(vp.attr("ErrorbarContainer"))) add(typeid(p::ErrorbarPlot));
    if (isSub(vp.attr("StemContainer"))) add(typeid(p::StemPlot));
    if (isSub(vp.attr("BarContainer"))) add(typeid(p::BarPlot));
    if (isSub(vp.attr("Quiver"))) add(typeid(p::QuiverPlot));
    if (isSub(vp.attr("ContourSet"))) add(typeid(p::ContourPlot));
    if (isSub(vp.attr("AxesImage"))) add(typeid(p::HeatmapPlot));
    return out;
}
/// Map a legend_handler instance to the native handler function:
/// built-in handler params translate to LegendHandle field overrides
/// (numpoints → points; patch-style handlers → Square marker).
inline std::function<std::vector<plot::LegendHandle>(const plot::IPlot&)>
legendHandlerFn(const py::object& h) {
    int pts = -1;      // -1 → keep the plot's own points
    int marker = -1;   // -1 → keep the plot's own marker
    if (py::isinstance<PyHandlerNpoints>(h)) {
        int n = h.cast<const PyHandlerNpoints&>().numpoints;
        // mpl None → legend.numpoints, which the native collector
        // already applies — leave points untouched in that case.
        if (n >= 0) pts = n;
    }
    if (py::isinstance<PyHandlerPatch>(h) ||
        py::isinstance<PyHandlerStepPatch>(h) ||
        py::isinstance<PyHandlerPolyCollection>(h))
        marker = int(plot::LegendMarker::Square);
    return [pts, marker](const plot::IPlot& p) {
        auto es = p.legendEntries();
        for (auto& e : es) {
            if (pts != -1) e.points = pts;
            if (marker >= 0) e.marker = plot::LegendMarker(marker);
        }
        return es;
    };
}
/// mpl Legend._default_handler_map — lazily seeded so the handler
/// classes (bound in the legend_handler submodule) exist by first use.
inline py::dict& legendDefaultHandlerMap() {
    static auto* m = new py::dict();
    if (py::len(*m) == 0) {
        auto vp = py::module_::import("volcanoplot");
        auto lh = vp.attr("legend_handler");
        auto bi = py::module_::import("builtins");
        auto colls = vp.attr("collections");
        auto container = vp.attr("container");
        (*m)[bi.attr("tuple")] = lh.attr("HandlerTuple")();
        (*m)[vp.attr("Line2D")] = lh.attr("HandlerLine2D")();
        (*m)[vp.attr("Patch")] = lh.attr("HandlerPatch")();
        (*m)[colls.attr("LineCollection")] =
            lh.attr("HandlerLineCollection")();
        (*m)[colls.attr("CircleCollection")] =
            lh.attr("HandlerCircleCollection")();
        if (py::hasattr(colls, "RegularPolyCollection"))
            (*m)[colls.attr("RegularPolyCollection")] =
                lh.attr("HandlerRegularPolyCollection")();
        (*m)[vp.attr("PathCollection")] =
            lh.attr("HandlerPathCollection")();
        (*m)[colls.attr("PolyCollection")] =
            lh.attr("HandlerPolyCollection")();
        (*m)[vp.attr("ErrorbarContainer")] =
            lh.attr("HandlerErrorbar")();
        (*m)[vp.attr("StemContainer")] = lh.attr("HandlerStem")();
    }
    return *m;
}
/// Shared mpl legend(**kwargs) → LegendStyle. Handles the full kwarg
/// set for both ax.legend and fig.legend. `inheritFc`/`inheritEc` are
/// the colors mpl's facecolor='inherit' resolves to (axes/figure patch).
inline void applyLegendKwargs(plot::LegendStyle& ls, const py::dict& kw,
                              plot::Color inheritFc, plot::Color inheritEc) {
    auto get = [&](const char* k) -> py::object {
        return kw.contains(k) ? py::reinterpret_borrow<py::object>(kw[k])
                              : py::none();
    };
    auto setColor = [&](plot::Color& dst, const char* k,
                        plot::Color inherit) {
        auto v = get(k);
        if (v.is_none()) return;
        if (py::isinstance<py::str>(v) &&
            v.cast<std::string>() == "inherit") {
            dst = inherit;
            return;
        }
        dst = parseColor(v);
    };
    auto setF = [&](float& dst, const char* k) {
        auto v = get(k);
        if (!v.is_none()) dst = v.cast<float>();
    };
    auto setB = [&](bool& dst, const char* k) {
        auto v = get(k);
        if (!v.is_none()) dst = v.cast<bool>();
    };
    auto setI = [&](int& dst, const char* k) {
        auto v = get(k);
        if (!v.is_none()) dst = v.cast<int>();
    };

    // loc: name string or mpl int code 0-10.
    if (auto v = get("loc"); !v.is_none()) {
        if (py::isinstance<py::int_>(v))
            ls.location = std::to_string(v.cast<int>());
        else
            ls.location = v.cast<std::string>();
    }
    // bbox_to_anchor: (x, y) or (x, y, w, h).
    if (auto v = get("bbox_to_anchor"); !v.is_none()) {
        auto t = v.cast<std::vector<float>>();
        if (t.size() < 2)
            throw std::invalid_argument(
                "bbox_to_anchor must be (x, y) or (x, y, w, h)");
        ls.anchorX = t[0];
        ls.anchorY = t[1];
        if (t.size() >= 4) { ls.anchorW = t[2]; ls.anchorH = t[3]; }
    }
    // bbox_transform: "axes"/"figure" (a Transform object keeps the
    // axes-space default — matching the common mpl usage).
    if (auto v = get("bbox_transform"); !v.is_none() &&
        py::isinstance<py::str>(v)) {
        auto s = v.cast<std::string>();
        ls.anchorSpace = s == "figure" ? plot::CoordSystem::Figure
                                       : plot::CoordSystem::Axes;
    }
    // handles=: snapshot each artist's legend entries.
    if (auto v = get("handles"); !v.is_none()) {
        std::vector<plot::LegendHandle> hs;
        for (auto h : v.cast<py::sequence>())
            if (auto* p = mappableFrom(h.cast<py::object>()))
                for (auto& e : p->legendEntries())
                    hs.push_back(std::move(e));
        ls.explicitHandles = std::move(hs);
    }
    // labels=: applied positionally over the collected handles.
    if (auto v = get("labels"); !v.is_none()) {
        ls.explicitLabels.clear();
        for (auto l : v.cast<py::sequence>())
            ls.explicitLabels.push_back(l.cast<std::string>());
    }
    // mpl handler_map={ArtistClass: handler}: route each key through
    // the native per-typeid handler table.
    if (auto v = get("handler_map"); !v.is_none()) {
        auto d = v.cast<py::dict>();
        for (auto [k, h] : d) {
            auto key = py::reinterpret_borrow<py::object>(k);
            auto hv = py::reinterpret_borrow<py::object>(h);
            auto fn = legendHandlerFn(hv);
            for (auto t : legendKeyTypes(key))
                ls.handlerMap[t] = fn;
        }
    }
    setI(ls.ncols, "ncols");
    setI(ls.ncols, "ncol");   // mpl legacy alias
    setI(ls.nrows, "nrows");
    if (auto v = get("title"); !v.is_none())
        ls.title = v.cast<std::string>();
    if (float fs = fontSizePt(get("fontsize")); fs > 0.0f)
        ls.font.size = fs;
    // mpl prop= accepts a FontProperties, dict, or fname string.
    if (auto v = get("prop"); !v.is_none())
        applyFontPropertiesArg(ls.font, v);
    if (auto v = get("title_fontproperties"); !v.is_none())
        applyFontPropertiesArg(ls.titleFont, v);
    if (float fs = fontSizePt(get("title_fontsize")); fs > 0.0f)
        ls.titleFont.size = fs;
    setB(ls.frameOn, "frameon");
    setB(ls.fancyBox, "fancybox");
    setB(ls.shadow, "shadow");
    setF(ls.frameAlpha, "framealpha");
    setColor(ls.faceColor, "facecolor", inheritFc);
    setColor(ls.edgeColor, "edgecolor", inheritEc);
    if (auto v = get("labelcolor"); !v.is_none()) {
        if (py::isinstance<py::str>(v) &&
            v.cast<std::string>() == "inherit")
            ls.labelColor.reset();
        else
            ls.labelColor = parseColor(v);
    }
    setF(ls.borderPad, "borderpad");
    setF(ls.labelSpacing, "labelspacing");
    setF(ls.handleTextPad, "handletextpad");
    setF(ls.handleLength, "handlelength");
    setF(ls.handleHeight, "handleheight");
    setF(ls.columnSpacing, "columnspacing");
    setF(ls.borderAxesPad, "borderaxespad");
    setF(ls.markerScale, "markerscale");
    setI(ls.numpoints, "numpoints");
    setI(ls.scatterpoints, "scatterpoints");
    setB(ls.markerFirst, "markerfirst");
    setB(ls.reverse, "reverse");
    setB(ls.draggable, "draggable");
    if (auto v = get("mode"); !v.is_none())
        ls.expand = v.cast<std::string>() == "expand";
    if (auto v = get("alignment"); !v.is_none()) {
        auto s = v.cast<std::string>();
        if (s != "left" && s != "center" && s != "right")
            throw std::invalid_argument(
                "alignment must be 'left', 'center' or 'right'");
        ls.alignment = s;
    }
}
} // namespace vpbind

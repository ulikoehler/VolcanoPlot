// Helper module: 27_line_kwargs
#pragma once
#include "26_artist_channels.hpp"
namespace vpbind {
/// mpl Line2D artist property dispatch — shared by Line2D.set(**kw),
/// update(...), setp(), and plot(...) kwargs.
inline void lineSetProp(PyLine2D& l, const std::string& k,
                        const py::object& v) {
    auto& s = l.line->series();
    if (k == "color" || k == "c") {
        s.color = parseColor(v);
    } else if (k == "linewidth" || k == "lw") {
        s.lineWidth = v.cast<float>();
    } else if (k == "linestyle" || k == "ls") {
        if (py::isinstance<py::str>(v)) {
            auto ls = plot::lineStyleFromString(v.cast<std::string>());
            if (!ls)
                throw std::invalid_argument(
                    "unrecognized linestyle: " + v.cast<std::string>());
            s.lineStyle = *ls;
            s.dashes.clear();
        } else {
            // (offset, (on, off, ...)) dash tuple
            auto t = v.cast<py::tuple>();
            if (t.size() != 2)
                throw std::invalid_argument("bad linestyle dash tuple");
            s.dashOffset = t[0].cast<float>();
            s.dashes.clear();
            for (auto d : t[1].cast<py::sequence>())
                s.dashes.push_back(d.cast<float>());
        }
    } else if (k == "dashes") {
        s.dashes.clear();
        for (auto d : v.cast<py::sequence>())
            s.dashes.push_back(d.cast<float>());
    } else if (k == "marker") {
        if (v.is_none())
            s.marker = plot::MarkerStyle::None;
        else if (!s.setMarker(v.cast<std::string>()))
            throw std::invalid_argument(
                "unrecognized marker: " + v.cast<std::string>());
    } else if (k == "markersize" || k == "ms") {
        s.size = v.cast<float>();
    } else if (k == "alpha") {
        s.alpha = v.is_none() ? 1.0f : v.cast<float>();
    } else if (k == "label") {
        s.label = v.is_none() ? "" : v.cast<std::string>();
    } else if (k == "visible") {
        l.line->visible = v.cast<bool>();
    } else if (k == "zorder") {
        l.line->zorder = v.cast<float>();
    } else if (k == "drawstyle" || k == "ds") {
        auto ds = plot::drawStyleFromString(v.cast<std::string>());
        if (!ds)
            throw std::invalid_argument(
                "unrecognized drawstyle: " + v.cast<std::string>());
        s.drawStyle = *ds;
    } else if (k == "markerfacecolor" || k == "mfc") {
        if (v.is_none()) s.markerFaceColor.reset();
        else if (py::isinstance<py::str>(v) &&
                 (v.cast<std::string>() == "none" ||
                  v.cast<std::string>() == "None"))
            s.markerFaceColor = plot::Color::transparent();
        else if (py::isinstance<py::str>(v) &&
                 v.cast<std::string>() == "auto")
            s.markerFaceColor.reset();
        else s.markerFaceColor = parseColor(v);
    } else if (k == "markeredgecolor" || k == "mec") {
        if (v.is_none()) s.markerEdgeColor.reset();
        else if (py::isinstance<py::str>(v) &&
                 (v.cast<std::string>() == "none" ||
                  v.cast<std::string>() == "None"))
            s.markerEdgeColor = plot::Color::transparent();
        else if (py::isinstance<py::str>(v) &&
                 v.cast<std::string>() == "auto")
            s.markerEdgeColor.reset();
        else s.markerEdgeColor = parseColor(v);
    } else if (k == "markeredgewidth" || k == "mew") {
        s.markerEdgeWidth = v.cast<float>();
    } else if (k == "fillstyle" || k == "fs") {
        auto f = plot::markerFillFromString(v.cast<std::string>());
        if (!f)
            throw std::invalid_argument(
                "unrecognized fillstyle: " + v.cast<std::string>());
        s.markerFill = *f;
    } else if (k == "clip_on") {
        l.line->clipOn = v.cast<bool>();
    } else if (k == "markevery") {
        applyMarkevery(s, v);
    } else if (k == "dash_capstyle" || k == "capstyle" ||
               k == "solid_capstyle") {
        auto cs = plot::capStyleFromString(v.cast<std::string>());
        if (!cs)
            throw std::invalid_argument("unrecognized capstyle");
        s.capStyle = *cs;
    } else if (k == "dash_joinstyle" || k == "joinstyle" ||
               k == "solid_joinstyle") {
        auto js = plot::joinStyleFromString(v.cast<std::string>());
        if (!js)
            throw std::invalid_argument("unrecognized joinstyle");
        s.joinStyle = *js;
    } else if (k == "path_effects") {
        l.line->pathEffects = toPathEffects(v);
    } else {
        throw py::attribute_error(
            "Line2D has no property '" + k + "'");
    }
    l.line->touch();
}
/// Apply plot(...) **kwargs to the Line2D just created. mpl forwards
/// every extra keyword to Line2D.__init__; scalex/scaley/data are
/// accepted by plot() itself and are not Line2D properties.
inline void applyLineKwargs(PyLine2D& l, const py::kwargs& kw) {
    if (!kw) return;
    for (auto item : kw) {
        auto k = item.first.cast<std::string>();
        if (k == "scalex" || k == "scaley" || k == "data") continue;
        if (k == "aa" || k == "antialiased" || k == "rasterized" ||
            k == "snap" || k == "sketch_params") continue;
        lineSetProp(l, k, py::reinterpret_borrow<py::object>(item.second));
    }
}
/// mpl axhspan/axvspan facecolor + alpha kwargs.
inline plot::Color spanColor(const py::object& color, const py::kwargs& kw) {
    plot::Color c = lineColor(
        color, plot::Color::fromRgba8(200, 200, 200, 128));
    if (!kw) return c;
    for (const char* key : {"facecolor", "fc"})
        if (kw.contains(key))
            c = lineColor(kw[key].cast<py::object>(), c);
    if (kw.contains("alpha") && !kw["alpha"].is_none())
        c.a *= kw["alpha"].cast<float>();
    return c;
}
} // namespace vpbind

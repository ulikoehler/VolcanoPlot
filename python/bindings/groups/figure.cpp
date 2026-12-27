// figure bindings — module registration (generated)
#include "../common.hpp"
#include "figure_01.hpp"
#include "figure_02.hpp"
#include "figure_03.hpp"
#include "figure_04.hpp"
#include "figure_05.hpp"
#include "figure_06.hpp"

namespace vpbind {

void register_figure(py::module_& m) {
    auto cls_figure_1 = py::class_<PyFigure, std::shared_ptr<PyFigure>>(m, "Figure");
    // Pointer-identity equality — mpl figure() returns the same
    // managed Figure object for a repeated num/label.
    figure_001(cls_figure_1);
    figure_002(cls_figure_1);
    figure_003(cls_figure_1);
    figure_004(cls_figure_1);
    // mpl Line2D artist property dispatch — shared by Line2D.set(**kw),
    // update(...), and the module-level setp().
    auto lineSetProp = [](PyLine2D& l, const std::string& k,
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
    };
    auto cls_figure_2 = py::class_<PyLine2D>(m, "Line2D");
    figure_005(cls_figure_2, lineSetProp);
    py::class_<PyCollection> pathCollCls(m, "PathCollection");
    mappableDefs(pathCollCls,
                 [](const PyCollection& c) -> plot::IPlot* {
                     return c.scatter;
                 });
    figure_006(pathCollCls);
}

} // namespace vpbind

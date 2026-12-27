// Helper module: 24_artist_api_01
#pragma once
#include "23_rc_artist_helpers.hpp"
namespace vpbind {
inline py::object wrapArtist(const std::shared_ptr<PyFigure>& owner,
                             plot::Axes* ax, plot::IPlot* p) {
    if (auto* lp = dynamic_cast<plot::LinePlot*>(p))
        return py::cast(PyLine2D{owner, ax, lp});
    if (auto* al = dynamic_cast<plot::AxLine*>(p))
        return py::cast(PyAxLine{owner, ax, al});
    if (auto* sp = dynamic_cast<plot::ScatterPlot*>(p))
        return py::cast(PyCollection{owner, ax, sp});
    if (auto* qp = dynamic_cast<plot::QuiverPlot*>(p))
        return py::cast(PyQuiver{owner, ax, qp});
    if (auto* k = dynamic_cast<plot::QuiverKeyPlot*>(p))
        return py::cast(PyQuiverKey{owner, ax, k});
    if (auto* b = dynamic_cast<plot::BarbsPlot*>(p))
        return py::cast(PyBarbs{owner, ax, b});
    if (auto* s = dynamic_cast<plot::StreamPlot*>(p))
        return py::cast(PyStreamplotSet{owner, ax, s});
    if (dynamic_cast<plot::HeatmapPlot*>(p) ||
        dynamic_cast<plot::MatshowPlot*>(p))
        return py::cast(PyImage{owner, ax, p});
    // mpl: pcolormesh/pcolor return QuadMesh, errorbar/stem return
    // named containers, eventplot rows return EventCollections.
    if (auto* q = dynamic_cast<plot::PcolormeshPlot*>(p))
        return py::cast(PyQuadMesh{owner, ax, q});
    if (auto* e = dynamic_cast<plot::ErrorbarPlot*>(p))
        return py::cast(PyErrorbarContainer{owner, ax, e, nullptr,
                                            !e->config().xerr.empty() ||
                                                !e->config()
                                                     .xerrLower.empty(),
                                            !e->config().yerr.empty() ||
                                                !e->config()
                                                     .yerrLower.empty()});
    if (auto* s = dynamic_cast<plot::StemPlot*>(p))
        return py::cast(PyStemContainer{owner, ax, s});
    if (auto* ev = dynamic_cast<plot::EventPlot*>(p))
        // Introspection sees the row-0 collection; ax.eventplot
        // returns the full per-row list itself.
        return py::cast(PyEventCollection{owner, ax, ev, 0});
    if (auto* c = dynamic_cast<plot::Collection*>(p))
        return py::cast(PyColl{owner, ax, nullptr, nullptr, c});
    return py::cast(PyArtist{owner, ax, p});
}
/// ── mpl ScalarMappable extras ──────────────────────────────────────
/// `changed`/`colorbar`/`colorizer` shared by every mappable handle.
template<typename T>
void defMappableAPI(const py::object& cls) {
    auto def = [&](const char* name, auto&& f, auto&&... extra) {
        if (!py::hasattr(cls, name)) {
            py::object cf = py::cpp_function(
                std::forward<decltype(f)>(f), py::arg("self"),
                std::forward<decltype(extra)>(extra)...);
            cls.attr(name) = py::reinterpret_steal<py::object>(
                PyInstanceMethod_New(cf.ptr()));
        }
    };
    def("_set_colorbar", [](T& t, const py::object& cb) {
        t.props_["colorbar"] = cb;
    }, py::arg("cb"));
    def("changed", [](T& t) {
        // mpl ScalarMappable.changed: the attached colorbar re-syncs
        // itself from the mappable on draw — our renderer reads the
        // mappable live, so just mark stale.
        artistTouch(t);
    });
    def("colorizer", [](T&) -> py::object { return py::none(); });
    def("update_scalarmappable", [](T& t) { artistTouch(t); });
    if (!py::hasattr(cls, "colorbar")) {
        const auto propType = py::reinterpret_borrow<py::object>(
            reinterpret_cast<PyObject*>(&PyProperty_Type));
        cls.attr("colorbar") = propType(
            py::cpp_function([](T& t) {
                return aProp(t.props_, "colorbar", py::none());
            }, py::arg("self")),
            py::none());
    }
}
/// Color spec or sequence of color specs → vector<Color> (mpl
/// set_facecolors accepts either).
inline std::vector<plot::Color> toColorVec(const py::object& c) {
    std::vector<plot::Color> out;
    if (c.is_none()) return out;
    if (py::isinstance<py::str>(c)) return {parseColor(c)};
    auto seq = py::cast<py::sequence>(c);
    if (seq.size() == 3 || seq.size() == 4) {
        bool flat = seq.size() > 0;
        for (const auto h : seq)
            if (!py::isinstance<py::int_>(h) &&
                !py::isinstance<py::float_>(h)) {
                flat = false;
                break;
            }
        if (flat) return {parseColor(c)};
    }
    for (const auto h : seq)
        out.push_back(
            parseColor(py::reinterpret_borrow<py::object>(h)));
    return out;
}
inline py::list colorsToPy(const std::vector<plot::Color>& cs) {
    py::list out;
    for (const auto& c : cs) out.append(colorToPy(c));
    return out;
}
} // namespace vpbind

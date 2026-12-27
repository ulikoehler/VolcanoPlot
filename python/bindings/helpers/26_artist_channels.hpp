// Helper module: 26_artist_channels
#pragma once
#include "25_artist_api_02.hpp"
namespace vpbind {
/// ── mpl AxesImage extras ───────────────────────────────────────────
/// Interpolation/filternorm/resample bookkeeping + set_data/set_extent.
inline void defAxesImageAPI(const py::object& cls) {
    auto def = [&](const char* name, auto&& f, auto&&... extra) {
        if (!py::hasattr(cls, name)) {
            py::object cf = py::cpp_function(
                std::forward<decltype(f)>(f), py::arg("self"),
                std::forward<decltype(extra)>(extra)...);
            cls.attr(name) = py::reinterpret_steal<py::object>(
                PyInstanceMethod_New(cf.ptr()));
        }
    };
    auto img = [](PyImage& t) -> plot::HeatmapPlot* {
        return dynamic_cast<plot::HeatmapPlot*>(t.img);
    };
    def("get_shape", [img](PyImage& t) -> py::object {
        if (auto* h = img(t)) {
            const auto [w, hh] = h->dims();
            return py::make_tuple(hh, w);
        }
        return py::make_tuple(0, 0);
    });
    def("set_data", [img](PyImage& t, const py::object& a) {
        auto rows = toRows(a);
        const uint32_t h = uint32_t(rows.size());
        const uint32_t w = h ? uint32_t(rows[0].size()) : 0;
        std::vector<float> flat;
        flat.reserve(w * h);
        for (const auto& r : rows)
            flat.insert(flat.end(), r.begin(), r.end());
        if (auto* hp = img(t))
            hp->setArrayReshaped(std::move(flat), w, h);
        artistTouch(t);
    }, py::arg("A"));
    def("set_extent", [img](PyImage& t, const py::object& e) {
        const auto v = toFloats(e);
        if (v.size() == 4) {
            if (auto* hp = img(t)) {
                hp->setExtent(v[0], v[1], v[2], v[3]);
                if (t.ax) {
                    // mpl AxesImage.set_extent: update dataLim and set
                    // the view limits verbatim (inverted y for
                    // origin='upper' — sticky edges keep autoscale
                    // from restoring the margin).
                    const std::array<plot::Point2D, 2> corners{
                        plot::Point2D{v[0], v[2]},
                        plot::Point2D{v[1], v[3]}};
                    t.ax->updateDataLim(corners);
                    t.ax->setXbound(v[0], v[1]);
                    t.ax->setYbound(v[2], v[3]);
                }
            }
            t.props_["extent"] = e;
            artistTouch(t);
        }
    }, py::arg("extent"));
    def("get_interpolation", [img](PyImage& t) -> py::object {
        if (auto* hp = img(t))
            return py::cast<py::object>(
                py::str(hp->grid().interpolation));
        return aProp(t.props_, "interpolation", py::str("auto"));
    });
    def("set_interpolation", [img](PyImage& t, const py::object& s) {
        if (auto* hp = img(t)) {
            hp->mutableGrid().interpolation =
                s.is_none() ? "nearest" : s.cast<std::string>();
        }
        t.props_["interpolation"] = s;
        artistTouch(t);
    }, py::arg("s"));
    def("get_interpolation_stage", [](PyImage& t) {
        return aProp(t.props_, "interpolation_stage", py::str("auto"));
    });
    def("set_interpolation_stage", [](PyImage& t, const py::object& s) {
        t.props_["interpolation_stage"] = s;
        artistTouch(t);
    }, py::arg("s"));
    def("get_filternorm", [](PyImage& t) {
        return aProp(t.props_, "filternorm", py::bool_(true));
    });
    def("set_filternorm", [](PyImage& t, bool b) {
        t.props_["filternorm"] = py::bool_(b);
        artistTouch(t);
    }, py::arg("filternorm"));
    def("get_filterrad", [](PyImage& t) {
        return aProp(t.props_, "filterrad", py::float_(4.0));
    });
    def("set_filterrad", [](PyImage& t, const py::object& r) {
        t.props_["filterrad"] = r;
        artistTouch(t);
    }, py::arg("filterrad"));
    def("get_resample", [](PyImage& t) {
        return aProp(t.props_, "resample", py::bool_(false));
    });
    def("set_resample", [](PyImage& t, const py::object& v) {
        t.props_["resample"] = v;
        artistTouch(t);
    }, py::arg("v"));
    def("can_composite", [](PyImage&) { return true; });
    def("make_image", [](PyImage& t, const py::args&, const py::kwargs&) {
        // mpl returns (image, x, y) — a renderer-resolved raster. The
        // headless pipeline rasterizes per-frame, so report identity.
        return py::make_tuple(py::none(), 0, 0);
    });
    def("write_png", [](PyImage& t, const std::string& fname) {
        // mpl AxesImage.write_png: save the colormapped array.
        auto* hp = dynamic_cast<plot::HeatmapPlot*>(t.img);
        if (!hp)
            throw std::invalid_argument("write_png: no image data");
        const auto [w, h] = hp->dims();
        const auto& g = hp->grid();
        const auto vr = hp->valueRange();
        py::list rows;
        for (uint32_t y = 0; y < h; ++y) {
            py::list row;
            for (uint32_t x = 0; x < w; ++x) {
                if (!g.rgba.empty()) {
                    const uint32_t px = g.rgba[y * w + x];
                    row.append(py::make_tuple(
                        (px & 0xff) / 255.0, ((px >> 8) & 0xff) / 255.0,
                        ((px >> 16) & 0xff) / 255.0,
                        ((px >> 24) & 0xff) / 255.0));
                } else {
                    const float v = g.values[y * w + x];
                    const float t01 =
                        vr && vr->span() > 0
                            ? std::clamp((v - vr->min) / vr->span(),
                                         0.0f, 1.0f)
                            : 0.0f;
                    row.append(colorToPy(hp->cmap()->sample(t01)));
                }
            }
            rows.append(row);
        }
        py::module_::import("volcanoplot")
            .attr("image")
            .attr("imsave")(fname, rows);
    }, py::arg("fname"));
}
/// mpl contour([X, Y,] Z, [levels]) argument unpacking — returns the
/// Grid2D for Z and fills cfg.levels/numLevels. X/Y may be 1D axis
/// vectors or 2D coordinate grids; they set the grid x/y ranges.
inline void contourLevels(const py::object& lev,
                          plot::ContourConfig& cfg) {
    if (lev.is_none()) return;
    if (py::isinstance<py::int_>(lev))
        cfg.numLevels = lev.cast<int>();
    else
        cfg.levels = toFloats(lev);
}
inline plot::Grid2D contourArgs(const py::args& args,
                                const py::kwargs& kw,
                                plot::ContourConfig& cfg) {
    if (args.empty())
        throw std::invalid_argument("contour requires at least Z");
    size_t n = args.size();
    py::object kwLevels = py::none();
    if (kw && kw.contains("levels"))
        kwLevels = kw["levels"].cast<py::object>();
    // Trailing arg is levels when a scalar int or a 1-D sequence.
    auto isLevels = [](const py::object& o) {
        if (o.is_none()) return true;
        if (py::isinstance<py::int_>(o) ||
            py::isinstance<py::float_>(o))
            return true;
        if (py::isinstance<py::sequence>(o) &&
            !py::isinstance<py::str>(o)) {
            auto s = o.cast<py::sequence>();
            return s.size() == 0 ||
                   (!py::isinstance<py::sequence>(s[0]) &&
                    !py::isinstance<py::array>(s[0]));
        }
        return false;
    };
    py::object z;
    if (n >= 2 && isLevels(py::reinterpret_borrow<py::object>(
                        args[n - 1]))) {
        contourLevels(py::reinterpret_borrow<py::object>(args[n - 1]),
                      cfg);
        z = py::reinterpret_borrow<py::object>(args[n - 2]);
        n -= 2;
    } else {
        z = py::reinterpret_borrow<py::object>(args[n - 1]);
        n -= 1;
    }
    if (kw && kw.contains("levels"))
        contourLevels(kwLevels, cfg);
    auto g = toGrid2D(z);
    if (n == 2) {
        auto [xf, xd] = flat2d(py::reinterpret_borrow<py::object>(
            args[0]));
        auto [yf, yd] = flat2d(py::reinterpret_borrow<py::object>(
            args[1]));
        if (!xf.empty())
            g.xRange = {xf.front(), xf.back()};
        if (!yf.empty())
            g.yRange = {yf.front(), yf.back()};
    } else if (n != 0) {
        throw std::invalid_argument(
            "contour expects Z, (Z, levels), (X, Y, Z), or "
            "(X, Y, Z, levels)");
    }
    return g;
}
/// mpl: one FigureCanvas per Figure — cache the wrapper on the
/// figure so `ev.canvas is fig.canvas` holds.
inline py::object canvasFor(const std::shared_ptr<PyFigure>& f) {
    if (f->props_.contains("_canvas"))
        return f->props_["_canvas"];
    py::object cv = py::cast(PyCanvas{f});
    f->props_["_canvas"] = cv;
    return cv;
}
} // namespace vpbind

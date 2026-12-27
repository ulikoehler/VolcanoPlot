// Hoisted module-body lambdas shared across binding groups
#pragma once
#include "26_artist_channels.hpp"
namespace vpbind {
    inline auto mappableDefs = []<typename T, typename Get>(
                            py::class_<T>& cls, Get&& get) {
        cls
            .def("set_cmap",
                 [get](T& h, const py::object& c) {
                     get(h)->setCmap(cmapArg(c));
                 },
                 py::arg("cmap"))
            .def("get_cmap",
                 [get](const T& h) -> py::object {
                     if (auto* p = get(h); p->cmap())
                         return py::cast(PyColormap{p->cmap()});
                     return py::none();
                 })
            .def("set_norm",
                 [get](T& h, const py::object& n) {
                     get(h)->setNorm(normArg(n));
                 },
                 py::arg("norm"))
            .def("get_norm",
                 [get](const T& h) -> py::object {
                     auto n = get(h)->norm();
                     return n ? py::cast(n) : py::none();
                 })
            .def("set_clim",
                 [get](T& h, const py::object& vmin,
                      const py::object& vmax) {
                     get(h)->setClim(
                         vmin.is_none()
                             ? std::nullopt
                             : std::optional{vmin.cast<float>()},
                         vmax.is_none()
                             ? std::nullopt
                             : std::optional{vmax.cast<float>()});
                 },
                 py::arg("vmin") = py::none(), py::arg("vmax") = py::none())
            .def("get_clim",
                 [get](const T& h) -> py::object {
                     if (auto vr = get(h)->valueRange();
                         vr && vr->valid())
                         return py::object(
                             py::make_tuple(vr->min, vr->max));
                     return py::none();
                 })
            .def("set_array",
                 [get](T& h, const py::object& a) {
                     auto* p = get(h);
                     // mpl AxesImage.set_array accepts 2D or (H,W,3|4).
                     if (py::isinstance<py::array>(a) &&
                         a.cast<py::array>().ndim() == 3) {
                         auto im = toRgbaImage(a, "viridis",
                                               py::none(), py::none());
                         if (auto* hp =
                                 dynamic_cast<plot::HeatmapPlot*>(p))
                             hp->setRgba(std::move(im.px), im.w, im.h);
                         return;
                     }
                     // Flatten nested 2D input.
                     auto [v, dims] = flat2d(a);
                     if (auto* hp =
                             dynamic_cast<plot::HeatmapPlot*>(p)) {
                         hp->setArrayReshaped(std::move(v), dims.second,
                                              dims.first);
                     } else {
                         p->setArray(std::move(v));
                     }
                 },
                 py::arg("A"))
            .def("get_array",
                 [get](const T& h) -> py::object {
                     auto* p = get(h);
                     // mpl RGB(A) AxesImage.get_array → (H,W,4) floats.
                     if (auto* hp =
                             dynamic_cast<plot::HeatmapPlot*>(p);
                         hp && !hp->rgba().empty()) {
                         auto [w, hh] = hp->dims();
                         py::list rows;
                         for (uint32_t y = 0; y < hh; ++y) {
                             py::list row;
                             for (uint32_t x = 0; x < w; ++x) {
                                 uint32_t px =
                                     hp->rgba()[size_t(y) * w + x];
                                 row.append(py::make_tuple(
                                     (px & 0xFF) / 255.0f,
                                     ((px >> 8) & 0xFF) / 255.0f,
                                     ((px >> 16) & 0xFF) / 255.0f,
                                     ((px >> 24) & 0xFF) / 255.0f));
                             }
                             rows.append(row);
                         }
                         return py::object(rows);
                     }
                     auto a = p->array();
                     if (a.empty()) return py::none();
                     // mpl AxesImage.get_array returns the 2D array.
                     if (auto* hp =
                             dynamic_cast<plot::HeatmapPlot*>(p)) {
                         auto [w, hh] = hp->dims();
                         if (w > 0 && hh > 0 &&
                             a.size() == size_t(w) * hh) {
                             py::list rows;
                             for (uint32_t y = 0; y < hh; ++y)
                                 rows.append(py::cast(std::vector<float>(
                                     a.begin() + size_t(y) * w,
                                     a.begin() + size_t(y + 1) * w)));
                             return py::object(rows);
                         }
                     }
                     return py::cast(a);
                 })
            // mpl ScalarMappable.to_rgba(x, alpha=None, bytes=False,
            // norm=True) — map data values through norm+cmap.
            .def("to_rgba",
                 [get](T& h, const py::object& x,
                       const py::object& alpha, bool bytes,
                       bool norm) -> py::object {
                     auto* p = get(h);
                     auto nrm = p->norm();
                     auto* cm = p->cmap();
                     if (!cm)
                         throw std::invalid_argument(
                             "artist has no colormap");
                     // Autoscale from the artist's array.
                     auto arr = p->array();
                     if (nrm) nrm->autoscale(arr);
                     auto map1 = [&](float v) -> py::object {
                         auto c = cm->sample(
                             norm && nrm ? (*nrm)(v) : v);
                         if (!alpha.is_none()) c.a = alpha.cast<float>();
                         if (bytes) {
                             auto to8 = [](float f) {
                                 return int(std::clamp(f, 0.0f, 1.0f) *
                                            255.0f + 0.5f);
                             };
                             return py::make_tuple(to8(c.r), to8(c.g),
                                                   to8(c.b), to8(c.a));
                         }
                         return py::make_tuple(c.r, c.g, c.b, c.a);
                     };
                     if (py::isinstance<py::sequence>(x) &&
                         !py::isinstance<py::str>(x)) {
                         py::list out;
                         for (auto item :
                              py::reinterpret_borrow<py::sequence>(x))
                             out.append(map1(
                                 py::reinterpret_borrow<py::object>(item)
                                     .cast<float>()));
                         return std::move(out);
                     }
                     return map1(x.cast<float>());
                 },
                 py::arg("x"), py::arg("alpha") = py::none(),
                 py::arg("bytes") = false, py::arg("norm") = true)
            .def("autoscale",
                 [get](T& h) {
                     auto* p = get(h);
                     if (auto n = p->norm()) n->autoscaleForce(p->array());
                 })
            .def("autoscale_None",
                 [get](T& h) {
                     auto* p = get(h);
                     if (auto n = p->norm()) n->autoscale(p->array());
                 })
            .def_property("norm",
                 [get](const T& h) -> py::object {
                     auto n = get(h)->norm();
                     return n ? py::cast(n) : py::none();
                 },
                 [get](T& h, const py::object& n) {
                     get(h)->setNorm(normArg(n));
                 })
            .def_property("cmap",
                 [get](const T& h) -> py::object {
                     if (auto* p = get(h); p->cmap())
                         return py::cast(PyColormap{p->cmap()});
                     return py::none();
                 },
                 [get](T& h, const py::object& c) {
                     get(h)->setCmap(cmapArg(c));
                 });
    };
    inline auto axesSetProp = [](PyAxes& a, const std::string& k,
                          const py::object& v) {
        auto pair = [&](float& lo, float& hi) {
            auto t = v.cast<py::sequence>();
            if (t.size() != 2)
                throw std::invalid_argument(k + " expects (lo, hi)");
            lo = t[0].cast<float>(); hi = t[1].cast<float>();
        };
        if (k == "xlim" || k == "xbound") {
            float lo, hi; pair(lo, hi); a.ax->setXlim(lo, hi);
        } else if (k == "ylim" || k == "ybound") {
            float lo, hi; pair(lo, hi); a.ax->setYlim(lo, hi);
        } else if (k == "xlabel") {
            a.ax->style().xAxis.label = v.cast<std::string>();
            a.ax->touch();
        } else if (k == "ylabel") {
            a.ax->style().yAxis.label = v.cast<std::string>();
            a.ax->touch();
        } else if (k == "title") {
            a.ax->setTitle(v.cast<std::string>());
        } else if (k == "xscale") {
            setAxisScale(a, true, v, {});
        } else if (k == "yscale") {
            setAxisScale(a, false, v, {});
        } else if (k == "aspect") {
            if (py::isinstance<py::str>(v)) {
                auto s = v.cast<std::string>();
                a.ax->setAspect(s == "equal" ? plot::AspectMode::Equal
                                             : plot::AspectMode::Auto);
            } else {
                a.ax->setAspect(v.cast<float>() == 1.0f
                                    ? plot::AspectMode::Equal
                                    : plot::AspectMode::Auto);
            }
        } else if (k == "autoscalex_on") {
            a.ax->setAutoscalexOn(v.cast<bool>());
        } else if (k == "autoscaley_on") {
            a.ax->setAutoscaleyOn(v.cast<bool>());
        } else if (k == "xmargin") {
            a.ax->margins(v.cast<float>(), -1.0f);
        } else if (k == "ymargin") {
            a.ax->margins(-1.0f, v.cast<float>());
        } else if (k == "xticks") {
            a.ax->setXLocator(std::make_shared<plot::FixedLocator>(
                toFloats(v)));
        } else if (k == "yticks") {
            a.ax->setYLocator(std::make_shared<plot::FixedLocator>(
                toFloats(v)));
        } else if (k == "xticklabels") {
            std::vector<std::string> ls;
            for (auto s : v.cast<py::sequence>())
                ls.push_back(s.cast<std::string>());
            a.ax->setXFormatter(
                std::make_shared<plot::FixedFormatter>(std::move(ls)));
        } else if (k == "yticklabels") {
            std::vector<std::string> ls;
            for (auto s : v.cast<py::sequence>())
                ls.push_back(s.cast<std::string>());
            a.ax->setYFormatter(
                std::make_shared<plot::FixedFormatter>(std::move(ls)));
        } else if (k == "frame_on") {
            a.ax->setFrameOn(v.cast<bool>());
        } else if (k == "axison") {
            a.ax->setAxisOn(v.cast<bool>());
        } else if (k == "axisbelow") {
            a.ax->style().axisBelow = v.cast<bool>();
            a.ax->touch();
        } else {
            throw py::attribute_error(
                "Axes has no property '" + k + "'");
        }
    };
} // namespace vpbind

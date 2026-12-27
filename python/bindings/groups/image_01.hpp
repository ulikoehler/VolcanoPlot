// image bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void image_001(py::class_<PyImage>& imgCls) {
    imgCls.def("set_visible",
             [](PyImage& i, bool v) {
                 i.img->visible = v; i.img->touch();
             });
    imgCls.def("get_visible",
             [](const PyImage& i) { return i.img->visible; });
    imgCls.def("set_zorder",
             [](PyImage& i, float z) {
                 i.img->zorder = z; i.img->touch();
             });
    imgCls.def("get_zorder",
             [](const PyImage& i) { return i.img->zorder; });
    imgCls.def("set_alpha",
             [](PyImage& i, float a) {
                 if (auto* h =
                         dynamic_cast<plot::HeatmapPlot*>(i.img))
                     h->setAlpha(a);
             },
             py::arg("alpha"));
    imgCls.def("remove", [](PyImage& i) {
                 if (auto o = detachArtist(*i.owner, i.img))
                     i.owned = std::move(o);
             });
        // mpl AxesImage.axes/.figure + extent introspection.
    imgCls.def_property_readonly("axes",
             [](const PyImage& i) {
                 return i.img->owner()
                            ? PyAxes{i.owner, i.img->owner(), nullptr}
                            : py::cast<PyAxes>(py::none());
             });
    imgCls.def("get_figure",
             [](const PyImage& i) { return i.owner; });
    imgCls.def_property_readonly("figure",
             [](const PyImage& i) { return i.owner; });
    imgCls.def("get_size",
             [](const PyImage& i) -> py::object {
                 // mpl AxesImage.get_size() → (rows, cols).
                 if (auto* h =
                         dynamic_cast<plot::HeatmapPlot*>(i.img)) {
                     auto [w, hh] = h->dims();
                     return py::make_tuple(hh, w);
                 }
                 return py::make_tuple(0, 0);
             });
    imgCls.def("get_extent",
             [](const PyImage& i) -> py::object {
                 // mpl: (left, right, bottom, top) — stored verbatim,
                 // so origin='upper' reports the y range reversed.
                 if (auto* h =
                         dynamic_cast<plot::HeatmapPlot*>(i.img)) {
                     auto& g = h->grid();
                     return py::make_tuple(g.xRange.min, g.xRange.max,
                                           g.yRange.min, g.yRange.max);
                 }
                 return py::make_tuple(0.0f, 1.0f, 0.0f, 1.0f);
             });
}

inline void image_002(py::class_<PyInsetIndicator>& cls_image_1) {
    cls_image_1.def("set_edgecolor",
             [](PyInsetIndicator& i, const py::object& c) {
                 i.ind->edgeColor = parseColor(c);
             });
    cls_image_1.def("set_alpha",
             [](PyInsetIndicator& i, float a) { i.ind->alpha = a; });
}

} // namespace vpbind

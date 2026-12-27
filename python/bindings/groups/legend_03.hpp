// legend bindings — generated part 03
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void legend_015(py::module_& m) {
    auto lm = m.def_submodule("legend");
    lm.attr("Legend") = m.attr("Legend");
    auto cls_legend_4 = py::class_<PyDraggableLegend>(lm, "DraggableLegend");
    legend_005(cls_legend_4);
    auto lh = m.def_submodule("legend_handler");
    py::class_<PyHandlerBase, std::shared_ptr<PyHandlerBase>>
        hb(lh, "HandlerBase");
    legend_006(hb);
    // mpl numpoints-family handlers (share ctor params).
    auto bindNpoints =
        [&]<typename T, typename B>(
            py::class_<T, B, std::shared_ptr<T>>& cls) {
        // mpl HandlerNpoints(marker_pad=0.3, numpoints=None, **kw)
        cls.def(py::init([](float marker_pad,
                            const py::object& numpoints,
                            float xpad, float ypad,
                            const py::object& update_func) {
                    auto h = std::make_shared<T>();
                    h->markerPad = marker_pad;
                    h->numpoints = numpoints.is_none()
                        ? -1 : numpoints.cast<int>();
                    h->xpad = xpad; h->ypad = ypad;
                    h->updateFunc = update_func;
                    return h;
                }),
                py::arg("marker_pad") = 0.3f,
                py::arg("numpoints") = py::none(),
                py::kw_only(), py::arg("xpad") = 0.0f,
                py::arg("ypad") = 0.0f,
                py::arg("update_func") = py::none())
           .def("create_artists",
                [](py::object self, const py::object& legend,
                   const py::object& orig_handle, float xdescent,
                   float ydescent, float width, float height,
                   float fontsize, const py::object& trans) {
                    py::list out;
                    out.append(orig_handle);
                    return out;
                },
                py::arg("legend"), py::arg("orig_handle"),
                py::arg("xdescent"), py::arg("ydescent"),
                py::arg("width"), py::arg("height"),
                py::arg("fontsize"), py::arg("trans"))
           .def("get_numpoints",
                [](py::object self, const py::object& legend) {
                    auto& h = self.cast<PyHandlerNpoints&>();
                    if (h.numpoints >= 0) return h.numpoints;
                    // mpl None -> legend.numpoints rcParam.
                    if (py::hasattr(legend, "numpoints"))
                        return legend.attr("numpoints").cast<int>();
                    return 1;
                }, py::arg("legend"));
    };
    py::class_<PyHandlerNpoints, PyHandlerBase,
               std::shared_ptr<PyHandlerNpoints>> hnp(
        lh, "HandlerNpoints");
    bindNpoints(hnp);
    py::class_<PyHandlerLine2D, PyHandlerNpoints,
               std::shared_ptr<PyHandlerLine2D>> hl2(lh, "HandlerLine2D");
    bindNpoints(hl2);
    py::class_<PyHandlerLine2DCompound, PyHandlerNpoints,
               std::shared_ptr<PyHandlerLine2DCompound>> hl2c(
        lh, "HandlerLine2DCompound");
    bindNpoints(hl2c);
    py::class_<PyHandlerLineCollection, PyHandlerNpoints,
               std::shared_ptr<PyHandlerLineCollection>> hlc(
        lh, "HandlerLineCollection");
    bindNpoints(hlc);
    // mpl HandlerNpointsYoffsets(numpoints=None, yoffsets=None, **kw)
    py::class_<PyHandlerNpointsYoffsets, PyHandlerNpoints,
               std::shared_ptr<PyHandlerNpointsYoffsets>> hnpy(
        lh, "HandlerNpointsYoffsets");
    legend_007(hnpy);
    // mpl (yoffsets=None, sizes=None, **kw) collection handlers.
    auto bindSized =
        [&]<typename T, typename B>(
            py::class_<T, B, std::shared_ptr<T>>& cls) {
        cls.def(py::init([](const py::object& yoffsets,
                            const py::object& sizes,
                            float marker_pad,
                            const py::object& numpoints,
                            float xpad, float ypad,
                            const py::object& update_func) {
                    auto h = std::make_shared<T>();
                    h->yoffsets = yoffsets;
                    h->sizes = sizes;
                    h->markerPad = marker_pad;
                    h->numpoints = numpoints.is_none()
                        ? -1 : numpoints.cast<int>();
                    h->xpad = xpad; h->ypad = ypad;
                    h->updateFunc = update_func;
                    return h;
                }),
                py::arg("yoffsets") = py::none(),
                py::arg("sizes") = py::none(),
                py::kw_only(), py::arg("marker_pad") = 0.3f,
                py::arg("numpoints") = py::none(),
                py::arg("xpad") = 0.0f, py::arg("ypad") = 0.0f,
                py::arg("update_func") = py::none());
    };
    py::class_<PyHandlerRegularPolyCollection,
               PyHandlerNpointsYoffsets,
               std::shared_ptr<PyHandlerRegularPolyCollection>> hrc(
        lh, "HandlerRegularPolyCollection");
    bindSized(hrc);
    py::class_<PyHandlerCircleCollection,
               PyHandlerRegularPolyCollection,
               std::shared_ptr<PyHandlerCircleCollection>> hcc(
        lh, "HandlerCircleCollection");
    bindSized(hcc);
    py::class_<PyHandlerPathCollection,
               PyHandlerRegularPolyCollection,
               std::shared_ptr<PyHandlerPathCollection>> hpc(
        lh, "HandlerPathCollection");
    bindSized(hpc);
    // mpl HandlerErrorbar(xerr_size=0.5, yerr_size=None,
    //                     marker_pad=0.3, numpoints=None, **kw)
    py::class_<PyHandlerErrorbar, PyHandlerNpoints,
               std::shared_ptr<PyHandlerErrorbar>> heb(
        lh, "HandlerErrorbar");
    legend_008(heb);
    // mpl HandlerStem(marker_pad=0.3, numpoints=None, bottom=None,
    //                 yoffsets=None, **kw)
    py::class_<PyHandlerStem, PyHandlerNpoints,
               std::shared_ptr<PyHandlerStem>> hs(
        lh, "HandlerStem");
    legend_009(hs);
    // mpl HandlerPatch(patch_func=None, **kw)
    py::class_<PyHandlerPatch, PyHandlerBase,
               std::shared_ptr<PyHandlerPatch>> hp(lh, "HandlerPatch");
    legend_010(hp);
    // mpl HandlerStepPatch(xpad=0., ypad=0., update_func=None)
    py::class_<PyHandlerStepPatch, PyHandlerBase,
               std::shared_ptr<PyHandlerStepPatch>> hsp(
        lh, "HandlerStepPatch");
    legend_011(hsp);
    py::class_<PyHandlerPolyCollection, PyHandlerBase,
               std::shared_ptr<PyHandlerPolyCollection>> hpolyc(
        lh, "HandlerPolyCollection");
    legend_012(hpolyc);
    // mpl HandlerTuple(ndivide=1, pad=None, **kw)
    py::class_<PyHandlerTuple, PyHandlerBase,
               std::shared_ptr<PyHandlerTuple>> ht(lh, "HandlerTuple");
    legend_013(ht);
    legend_014(lh);
    // `vp.legend(*args, **kw)` also serves as the plt.legend
    // pyplot forward: make the submodule itself callable.
    py::exec(R"PY(
import types as _vp_lg_types
class _CallableLegendModule(_vp_lg_types.ModuleType):
    def __call__(self, *args, **kw):
        import volcanoplot as _vp
        return _vp.gca().legend(*args, **kw)
del _vp_lg_types
)PY", m.attr("__dict__"));
    lm.attr("__class__") = m.attr("_CallableLegendModule");
}

} // namespace vpbind

// legend bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void legend_006(py::class_<PyHandlerBase, std::shared_ptr<PyHandlerBase>>& hb) {
    hb.def(py::init([](float xpad, float ypad,
                       const py::object& update_func) {
               auto h = std::make_shared<PyHandlerBase>();
               h->xpad = xpad; h->ypad = ypad;
               h->updateFunc = update_func;
               return h;
           }),
           py::arg("xpad") = 0.0f, py::arg("ypad") = 0.0f,
           py::arg("update_func") = py::none());
    hb.def("legend_artist",
           [](py::object self, const py::object& legend,
              const py::object& orig_handle, float fontsize,
              const py::object& handlebox) -> py::object {
               // mpl: update_func replaces create_artists.
               auto& h = self.cast<PyHandlerBase&>();
               if (!h.updateFunc.is_none())
                   return h.updateFunc(legend, orig_handle,
                                       fontsize, handlebox);
               return self.attr("create_artists")(
                   legend, orig_handle,
                   handlebox.attr("xdescent"),
                   handlebox.attr("ydescent"),
                   handlebox.attr("width"),
                   handlebox.attr("height"),
                   fontsize,
                   handlebox.attr("_transform"));
           },
           py::arg("legend"), py::arg("orig_handle"),
           py::arg("fontsize"), py::arg("handlebox"));
    hb.def("create_artists",
           [](py::object, const py::object&, const py::object&,
              float, float, float, float, float,
              const py::object&) -> py::list {
               throw std::runtime_error(
                   "HandlerBase.create_artists() is abstract — "
                   "use a Handler* subclass");
           },
           py::arg("legend"), py::arg("orig_handle"),
           py::arg("xdescent"), py::arg("ydescent"),
           py::arg("width"), py::arg("height"),
           py::arg("fontsize"), py::arg("trans"));
    hb.def("update_prop",
           [](py::object self, const py::object& legend_handle,
              const py::object& orig_handle,
              const py::object& legend) {
               self.attr("_update_prop")(legend_handle, orig_handle);
               if (py::hasattr(legend, "_set_artist_props"))
                   legend.attr("_set_artist_props")(legend_handle);
               if (py::hasattr(legend_handle, "set_clip_box"))
                   legend_handle.attr("set_clip_box")(py::none());
               if (py::hasattr(legend_handle, "set_clip_path"))
                   legend_handle.attr("set_clip_path")(py::none());
           },
           py::arg("legend_handle"), py::arg("orig_handle"),
           py::arg("legend"));
    hb.def("_update_prop",
           [](py::object, const py::object& legend_handle,
              const py::object& orig_handle) {
               // mpl _update_prop copies visible styling props.
               static const char* props[] = {
                   "color", "linewidth", "linestyle", "marker",
                   "alpha", "markersize"};
               for (const char* p : props) {
                   std::string g = std::string("get_") + p,
                               s = std::string("set_") + p;
                   if (py::hasattr(orig_handle, g.c_str()) &&
                       py::hasattr(legend_handle, s.c_str())) {
                       try {
                           legend_handle.attr(s.c_str())(
                               orig_handle.attr(g.c_str())());
                       } catch (const py::error_already_set&) {
                           PyErr_Clear();
                       }
                   }
               }
           },
           py::arg("legend_handle"), py::arg("orig_handle"));
    hb.def("adjust_drawing_area",
           [](const PyHandlerBase& h, const py::object&,
              const py::object&, float xdescent, float ydescent,
              float width, float height, float fontsize) {
               return std::make_tuple(
                   xdescent - h.xpad * fontsize,
                   ydescent - h.ypad * fontsize,
                   width - h.xpad * fontsize,
                   height - h.ypad * fontsize);
           },
           py::arg("legend"), py::arg("orig_handle"),
           py::arg("xdescent"), py::arg("ydescent"),
           py::arg("width"), py::arg("height"), py::arg("fontsize"));
    hb.def_readwrite("_xpad", &PyHandlerBase::xpad);
    hb.def_readwrite("_ypad", &PyHandlerBase::ypad);
}

inline void legend_007(py::class_<PyHandlerNpointsYoffsets, PyHandlerNpoints,
                   std::shared_ptr<PyHandlerNpointsYoffsets>>& hnpy) {
    hnpy.def(py::init([](const py::object& numpoints,
                         const py::object& yoffsets,
                         float marker_pad, float xpad, float ypad,
                         const py::object& update_func) {
                 auto h = std::make_shared<PyHandlerNpointsYoffsets>();
                 h->numpoints = numpoints.is_none()
                     ? -1 : numpoints.cast<int>();
                 h->yoffsets = yoffsets;
                 h->markerPad = marker_pad;
                 h->xpad = xpad; h->ypad = ypad;
                 h->updateFunc = update_func;
                 return h;
             }),
             py::arg("numpoints") = py::none(),
             py::arg("yoffsets") = py::none(),
             py::kw_only(), py::arg("marker_pad") = 0.3f,
             py::arg("xpad") = 0.0f, py::arg("ypad") = 0.0f,
             py::arg("update_func") = py::none());
}

inline void legend_008(py::class_<PyHandlerErrorbar, PyHandlerNpoints,
                   std::shared_ptr<PyHandlerErrorbar>>& heb) {
    heb.def(py::init([](float xerr_size,
                        const py::object& yerr_size,
                        float marker_pad,
                        const py::object& numpoints,
                        float xpad, float ypad,
                        const py::object& update_func) {
                auto h = std::make_shared<PyHandlerErrorbar>();
                h->xerrSize = xerr_size;
                h->yerrSize = yerr_size.is_none()
                    ? xerr_size : yerr_size.cast<float>();
                h->markerPad = marker_pad;
                h->numpoints = numpoints.is_none()
                    ? -1 : numpoints.cast<int>();
                h->xpad = xpad; h->ypad = ypad;
                h->updateFunc = update_func;
                return h;
            }),
            py::arg("xerr_size") = 0.5f,
            py::arg("yerr_size") = py::none(),
            py::arg("marker_pad") = 0.3f,
            py::arg("numpoints") = py::none(),
            py::kw_only(), py::arg("xpad") = 0.0f,
            py::arg("ypad") = 0.0f,
            py::arg("update_func") = py::none());
}

inline void legend_009(py::class_<PyHandlerStem, PyHandlerNpoints,
                   std::shared_ptr<PyHandlerStem>>& hs) {
    hs.def(py::init([](float marker_pad,
                       const py::object& numpoints,
                       const py::object& bottom,
                       const py::object& yoffsets,
                       float xpad, float ypad,
                       const py::object& update_func) {
               auto h = std::make_shared<PyHandlerStem>();
               h->markerPad = marker_pad;
               h->numpoints = numpoints.is_none()
                   ? -1 : numpoints.cast<int>();
               h->bottom = bottom.is_none() ? -1.0f
                                          : bottom.cast<float>();
               h->yoffsets = yoffsets;
               h->xpad = xpad; h->ypad = ypad;
               h->updateFunc = update_func;
               return h;
           }),
           py::arg("marker_pad") = 0.3f,
           py::arg("numpoints") = py::none(),
           py::arg("bottom") = py::none(),
           py::arg("yoffsets") = py::none(),
           py::kw_only(), py::arg("xpad") = 0.0f,
           py::arg("ypad") = 0.0f,
           py::arg("update_func") = py::none());
}

inline void legend_010(py::class_<PyHandlerPatch, PyHandlerBase,
                   std::shared_ptr<PyHandlerPatch>>& hp) {
    hp.def(py::init([](const py::object& patch_func,
                       float xpad, float ypad,
                       const py::object& update_func) {
               auto h = std::make_shared<PyHandlerPatch>();
               h->patchFunc = patch_func;
               h->xpad = xpad; h->ypad = ypad;
               h->updateFunc = update_func;
               return h;
           }),
           py::arg("patch_func") = py::none(),
           py::kw_only(), py::arg("xpad") = 0.0f,
           py::arg("ypad") = 0.0f,
           py::arg("update_func") = py::none());
}

inline void legend_011(py::class_<PyHandlerStepPatch, PyHandlerBase,
                   std::shared_ptr<PyHandlerStepPatch>>& hsp) {
    hsp.def(py::init([](float xpad, float ypad,
                        const py::object& update_func) {
                auto h = std::make_shared<PyHandlerStepPatch>();
                h->xpad = xpad; h->ypad = ypad;
                h->updateFunc = update_func;
                return h;
            }),
            py::arg("xpad") = 0.0f, py::arg("ypad") = 0.0f,
            py::arg("update_func") = py::none());
}

inline void legend_012(py::class_<PyHandlerPolyCollection, PyHandlerBase,
                   std::shared_ptr<PyHandlerPolyCollection>>& hpolyc) {
    hpolyc.def(py::init([](float xpad, float ypad,
                           const py::object& update_func) {
                   auto h = std::make_shared<PyHandlerPolyCollection>();
                   h->xpad = xpad; h->ypad = ypad;
                   h->updateFunc = update_func;
                   return h;
               }),
               py::arg("xpad") = 0.0f, py::arg("ypad") = 0.0f,
               py::arg("update_func") = py::none());
}

inline void legend_013(py::class_<PyHandlerTuple, PyHandlerBase,
                   std::shared_ptr<PyHandlerTuple>>& ht) {
    ht.def(py::init([](int ndivide, const py::object& pad,
                       float xpad, float ypad,
                       const py::object& update_func) {
               auto h = std::make_shared<PyHandlerTuple>();
               h->ndivide = ndivide;
               h->pad = pad.is_none()
                   ? std::optional<float>{}
                   : std::optional<float>(pad.cast<float>());
               h->xpad = xpad; h->ypad = ypad;
               h->updateFunc = update_func;
               return h;
           }),
           py::arg("ndivide") = 1, py::arg("pad") = py::none(),
           py::kw_only(), py::arg("xpad") = 0.0f,
           py::arg("ypad") = 0.0f,
           py::arg("update_func") = py::none());
    ht.def("create_artists",
            [](const PyHandlerTuple& h, const py::object& legend,
               const py::object& orig_handle, float xdescent,
               float ydescent, float width, float height,
               float fontsize, const py::object& trans) {
                py::list out;
                // mpl: subdivide the handle box into ndivide slices
                // and let the tuple's artists each handle one.
                if (h.ndivide > 1)
                    for (auto a : orig_handle)
                        out.append(a);
                else
                    out.append(orig_handle);
                return out;
            },
            py::arg("legend"), py::arg("orig_handle"),
            py::arg("xdescent"), py::arg("ydescent"),
            py::arg("width"), py::arg("height"),
            py::arg("fontsize"), py::arg("trans"));
}

inline void legend_014(auto&& lh) {
    lh.def("update_from_first_child",
           [](const py::object& tgt, const py::object& src) {
               // mpl: copy artist props from src's first child.
               py::object first = py::none();
               if (py::hasattr(src, "get_children")) {
                   auto kids = src.attr("get_children")();
                   if (py::len(kids) > 0)
                       first = py::reinterpret_borrow<py::object>(
                           kids[py::int_(0)]);
               }
               if (!first.is_none() &&
                   py::hasattr(tgt, "update_from"))
                   tgt.attr("update_from")(first);
           },
           py::arg("tgt"), py::arg("src"));
}

} // namespace vpbind

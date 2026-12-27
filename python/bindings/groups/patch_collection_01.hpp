// patch_collection bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void patch_collection_001(py::class_<PyPatch>& cls_patch_collection_1) {
    cls_patch_collection_1.def("set_facecolor",
             [](PyPatch& p, const py::object& c) {
                 p.tgt().style.face = parseColor(c); p.touch();
             }, py::arg("color"));
    cls_patch_collection_1.def("set_fc",
             [](PyPatch& p, const py::object& c) {
                 p.tgt().style.face = parseColor(c); p.touch();
             }, py::arg("color"));
    cls_patch_collection_1.def("set_edgecolor",
             [](PyPatch& p, const py::object& c) {
                 p.tgt().style.edge = parseColor(c); p.touch();
             }, py::arg("color"));
    cls_patch_collection_1.def("set_ec",
             [](PyPatch& p, const py::object& c) {
                 p.tgt().style.edge = parseColor(c); p.touch();
             }, py::arg("color"));
    cls_patch_collection_1.def("set_linewidth",
             [](PyPatch& p, float w) {
                 p.tgt().style.lineWidth = w; p.touch();
             }, py::arg("w"));
    cls_patch_collection_1.def("set_linestyle",
             [](PyPatch& p, const std::string& s) {
                 auto ls = plot::lineStyleFromString(s);
                 if (!ls) throw std::invalid_argument(
                     "unrecognized linestyle spec");
                 p.tgt().style.lineStyle = *ls; p.touch();
             }, py::arg("ls"));
    cls_patch_collection_1.def("set_alpha",
             [](PyPatch& p, float a) {
                 p.tgt().style.face.a = a;
                 p.tgt().style.edge.a = a;
                 p.touch();
             }, py::arg("a"));
    cls_patch_collection_1.def("set_hatch",
             [](PyPatch& p, const std::string& h) {
                 p.tgt().style.hatch = h; p.touch();
             }, py::arg("hatch"));
    cls_patch_collection_1.def("set_fill",
             [](PyPatch& p, bool f) {
                 if (!f) p.tgt().style.face.a = 0;
                 p.touch();
             }, py::arg("b"));
    cls_patch_collection_1.def("set_label",
             [](PyPatch& p, const std::string& s) {
                 if (p.coll) p.coll->label_ = s; p.touch();
             }, py::arg("label"));
    cls_patch_collection_1.def("remove", [](PyPatch& p) {
                 // mpl: the patch is its own artist — our add_patch
                 // wraps it in a one-element PatchCollection.
                 if (auto o = detachArtist(*p.owner, p.coll))
                     p.ownedColl = std::move(o);
                 // `live`/`coll` stay valid — the detached collection is
                 // owned by the handle (mpl artists outlive remove()).
             });
}

inline void patch_collection_002(py::class_<PyColl>& cls_patch_collection_2) {
    cls_patch_collection_2.def("set_label",
             [](PyColl& c, const std::string& s) {
                 c.tgt().label_ = s; c.touch();
             }, py::arg("label"));
    cls_patch_collection_2.def("remove", [](PyColl& c) {
                 if (!c.live) return;
                 if (auto o = detachArtist(*c.owner, c.live)) {
                     c.ownedPlot = std::move(o);
                     // `live` keeps pointing at the detached object
                     // (mpl artists stay usable after remove()).
                     c.ax = nullptr;
                 }
             });
}

} // namespace vpbind

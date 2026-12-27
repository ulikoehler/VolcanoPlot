// transforms bindings — generated part 03
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void transforms_017(py::class_<PyTransformedBbox>& cls_transforms_11) {
    cls_transforms_11.def(py::init([](const PyBbox& bbox, plot::TransformPtr t) {
                 return PyTransformedBbox{bbox, std::move(t)};
             }),
             py::arg("bbox"), py::arg("transform"));
    cls_transforms_11.def("get_points",
             [](const PyTransformedBbox& tb) {
                 auto r = tb.resolved();
                 return py::make_tuple(
                     py::make_tuple(r.x0, r.y0),
                     py::make_tuple(r.x1, r.y1));
             });
    cls_transforms_11.def("get_transform",
             [](const PyTransformedBbox& tb) { return tb.transform; });
    cls_transforms_11.def("frozen",
             [](const PyTransformedBbox& tb) {
                 return tb.resolved();
             });
    cls_transforms_11.def("transformed",
             [](const PyTransformedBbox& tb, plot::TransformPtr t) {
                 return PyTransformedBbox{tb.resolved(),
                                          std::move(t)};
             },
             py::arg("transform"));
        // Forward any other BboxBase attribute to the resolved box
        // (bounds, extents, xmin…, width, contains, padded, union,
        // anchored, splitx…).
    cls_transforms_11.def("__getattr__",
             [](const py::object& self, const std::string& name) {
                 PyBbox r = self.cast<const PyTransformedBbox&>()
                                .resolved();
                 return py::cast(r).attr(name.c_str());
             });
    cls_transforms_11.def_property_readonly("bounds",
             [](const PyTransformedBbox& tb) {
                 auto r = tb.resolved();
                 return std::array<double, 4>{
                     r.xMin(), r.yMin(), r.xMax() - r.xMin(),
                     r.yMax() - r.yMin()};
             });
    cls_transforms_11.def("__repr__", [](const PyTransformedBbox&) {
            return std::string("TransformedBbox(...)");
        });
}

inline void transforms_018(py::class_<PyTransformedPath>& cls_transforms_12) {
    cls_transforms_12.def(py::init([](const plot::Path& path,
                         plot::TransformPtr t) {
                 return PyTransformedPath{path, std::move(t)};
             }),
             py::arg("path"), py::arg("transform"));
    cls_transforms_12.def("get_fully_transformed_path",
             [](const PyTransformedPath& tp) {
                 return tp.path.transformed(*tp.transform);
             });
    cls_transforms_12.def("get_transformed_path_and_affine",
             [](const PyTransformedPath& tp) {
                 // mpl: non-affine part applied, affine part
                 // returned. Our transforms are atomic — for an
                 // affine input the non-affine part is identity.
                 if (tp.transform->isAffine())
                     return py::make_tuple(
                         py::cast(tp.path),
                         py::cast(affineOf(*tp.transform)));
                 return py::make_tuple(
                     py::cast(tp.path.transformed(*tp.transform)),
                     py::cast(plot::Affine2D::identity()));
             });
    cls_transforms_12.def("get_transformed_points_and_affine",
             [](const PyTransformedPath& tp) {
                 if (tp.transform->isAffine())
                     return py::make_tuple(
                         py::cast(tp.path),
                         py::cast(affineOf(*tp.transform)));
                 return py::make_tuple(
                     py::cast(tp.path.transformed(*tp.transform)),
                     py::cast(plot::Affine2D::identity()));
             });
    cls_transforms_12.def("get_affine",
             [](const PyTransformedPath& tp) {
                 // mpl returns the affine part of the transform;
                 // identity when fully non-affine.
                 if (tp.transform->isAffine())
                     return py::cast(affineOf(*tp.transform));
                 return py::cast(plot::Affine2D::identity());
             });
}

inline void transforms_019(py::module_& m) {
    auto tm = m.def_submodule("transforms");
    py::class_<plot::Transform, std::shared_ptr<plot::Transform>>
        tcls(tm, "Transform");
    transforms_001(tcls);
    auto cls_transforms_1 = py::class_<plot::Affine2D, plot::Transform,
               std::shared_ptr<plot::Affine2D>>(tm, "Affine2D");
    transforms_002(cls_transforms_1);
    auto cls_transforms_2 = py::class_<plot::IdentityTransform, plot::Transform,
               std::shared_ptr<plot::IdentityTransform>>(
        tm, "IdentityTransform");
    transforms_003(cls_transforms_2);
    auto cls_transforms_3 = py::class_<plot::BlendedGenericTransform, plot::Transform,
               std::shared_ptr<plot::BlendedGenericTransform>>(
        tm, "BlendedGenericTransform");
    transforms_004(cls_transforms_3);
    auto cls_transforms_4 = py::class_<plot::CompositeGenericTransform, plot::Transform,
               std::shared_ptr<plot::CompositeGenericTransform>>(
        tm, "CompositeGenericTransform");
    transforms_005(cls_transforms_4);
    transforms_006(tm);
    transforms_007(tm);
    auto cls_transforms_5 = py::class_<plot::ScaledTranslation, plot::Affine2D,
               std::shared_ptr<plot::ScaledTranslation>>(
        tm, "ScaledTranslation");
    // mpl ScaledTranslation — pure translation by
    // scale_trans((xt, yt)).
    transforms_008(cls_transforms_5);
    auto cls_transforms_6 = py::class_<plot::AffineDeltaTransform, plot::Transform,
               std::shared_ptr<plot::AffineDeltaTransform>>(
        tm, "AffineDeltaTransform");
    // mpl AffineDeltaTransform — displacement transform:
    // base(p) - base(0).
    transforms_009(cls_transforms_6, m);
    // mpl BboxTransform / BboxTransformTo / BboxTransformFrom —
    // snapshot bounds (our Bbox is a value type).
    auto bboxBounds = [](const PyBbox& b) {
        return std::array<float, 4>{
            float(b.xMin()), float(b.yMin()),
            float(b.xMax() - b.xMin()),
            float(b.yMax() - b.yMin())};
    };
    auto cls_transforms_7 = py::class_<plot::BboxTransform, plot::Affine2D,
               std::shared_ptr<plot::BboxTransform>>(tm,
                                                   "BboxTransform");
    transforms_010(bboxBounds, cls_transforms_7);
    auto cls_transforms_8 = py::class_<plot::BboxTransformTo, plot::BboxTransform,
               std::shared_ptr<plot::BboxTransformTo>>(
        tm, "BboxTransformTo");
    transforms_011(bboxBounds, cls_transforms_8);
    auto cls_transforms_9 = py::class_<plot::BboxTransformFrom, plot::BboxTransform,
               std::shared_ptr<plot::BboxTransformFrom>>(
        tm, "BboxTransformFrom");
    transforms_012(bboxBounds, cls_transforms_9);
    transforms_013(tm);
    transforms_014(tm);
    auto cls_transforms_10 = py::class_<PyBbox>(tm, "Bbox");
    // mpl transforms.Bbox — points ctor Bbox([[x0,y0],[x1,y1]]).
    transforms_015(cls_transforms_10);
    transforms_016(cls_transforms_10, m);
    // mpl transforms.BboxBase aliases.
    tm.attr("BboxBase") = tm.attr("Bbox");
    auto cls_transforms_11 = py::class_<PyTransformedBbox>(tm, "TransformedBbox");
    // mpl transforms.TransformedBbox — lazily transformed bbox.
    // Snapshot semantics; all Bbox methods delegate to the resolved
    // box via __getattr__.
    transforms_017(cls_transforms_11);
    auto cls_transforms_12 = py::class_<PyTransformedPath>(tm, "TransformedPath");
    // mpl transforms.TransformedPath — lazily transformed path.
    transforms_018(cls_transforms_12);
}

} // namespace vpbind

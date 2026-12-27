// transforms bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void transforms_001(py::class_<plot::Transform, std::shared_ptr<plot::Transform>>& tcls) {
    tcls.def("transform_point",
             [](const plot::Transform& t,
                std::pair<float, float> p) {
                 auto q = t.apply({p.first, p.second});
                 return std::pair<float, float>{q.x, q.y};
             },
             py::arg("point"));
    tcls.def("transform",
             [](const plot::Transform& t, const py::object& pts) {
                 py::list out;
                 for (auto item :
                      pts.cast<py::sequence>()) {
                     auto p = item.cast<std::pair<float, float>>();
                     auto q = t.apply({p.first, p.second});
                     out.append(py::make_tuple(q.x, q.y));
                 }
                 return out;
             },
             py::arg("points"));
    tcls.def("inverted",
             [](const plot::Transform& t) {
                 auto inv = t.inverted();
                 if (!inv)
                     throw std::runtime_error(
                         "transform is not invertible");
                 return inv;
             });
    tcls.def("is_affine", &plot::Transform::isAffine);
        // mpl `a + b` composes: apply a, then b.
    tcls.def("__add__",
             [](const std::shared_ptr<plot::Transform>& a,
                const std::shared_ptr<plot::Transform>& b) {
                 return a->then(b);
             },
             py::arg("other"));
        // mpl Transform metadata.
    tcls.def_property_readonly("input_dims", [](const plot::Transform&) { return 2; });
    tcls.def_property_readonly("output_dims", [](const plot::Transform&) { return 2; });
    tcls.def_property_readonly("is_bbox", [](const plot::Transform&) { return false; });
    tcls.def_property_readonly("is_separable", [](const plot::Transform&) { return false; });
    tcls.def_property_readonly("has_inverse",
             [](const plot::Transform& t) {
                 return t.inverted() != nullptr;
             });
    tcls.def_property_readonly("depth",
             [](const plot::Transform& t) {
                 // mpl: 1 + max child depth; 1 for leaf transforms.
                 if (dynamic_cast<const plot::CompositeGenericTransform*>(&t) ||
                     dynamic_cast<const plot::BlendedGenericTransform*>(&t) ||
                     dynamic_cast<const plot::CompositeAffine2D*>(&t) ||
                     dynamic_cast<const plot::BlendedAffine2D*>(&t))
                     return 2;
                 return 1;
             });
    tcls.def("get_affine",
             [](const plot::Transform& t) {
                 // mpl returns an Affine2D for affine transforms;
                 // the identity when fully non-affine.
                 if (t.isAffine())
                     return plot::Affine2D(affineOf(t));
                 return plot::Affine2D::identity();
             });
    tcls.def("transform_affine",
             [](const plot::Transform& t, const py::object& pts) {
                 py::list out;
                 for (auto item : pts.cast<py::sequence>()) {
                     auto p = item.cast<std::pair<float, float>>();
                     auto q = t.apply({p.first, p.second});
                     out.append(py::make_tuple(q.x, q.y));
                 }
                 return out;
             },
             py::arg("points"));
    tcls.def("transform_non_affine",
             [](const plot::Transform& t, const py::object& pts) {
                 // mpl: non-affine part of a pure-affine transform
                 // is the identity.
                 if (t.isAffine()) return py::list(pts);
                 py::list out;
                 for (auto item : pts.cast<py::sequence>()) {
                     auto p = item.cast<std::pair<float, float>>();
                     auto q = t.apply({p.first, p.second});
                     out.append(py::make_tuple(q.x, q.y));
                 }
                 return out;
             },
             py::arg("points"));
    tcls.def("transform_path",
             [](const plot::Transform& t, const plot::Path& p) {
                 return p.transformed(t);
             },
             py::arg("path"));
    tcls.def("transform_path_affine",
             [](const plot::Transform& t, const plot::Path& p) {
                 return p.transformed(t);
             },
             py::arg("path"));
    tcls.def("transform_path_non_affine",
             [](const plot::Transform& t, const plot::Path& p) {
                 if (t.isAffine()) return p;
                 return p.transformed(t);
             },
             py::arg("path"));
    tcls.def("transform_bbox",
             [](const plot::Transform& t, const PyBbox& b) {
                 return PyTransformedBbox{b, t.clone()};
             },
             py::arg("bbox"));
    tcls.def("frozen",
             [](const plot::Transform& t) { return t.clone(); });
}

inline void transforms_002(py::class_<plot::Affine2D, plot::Transform,
                   std::shared_ptr<plot::Affine2D>>& cls_transforms_1) {
    cls_transforms_1.def(py::init<>());
    cls_transforms_1.def(py::init([](const std::vector<std::vector<float>>& mtx) {
                 // mpl Affine2D(matrix) — 3x3 row-major.
                 if (mtx.size() != 3)
                     throw std::invalid_argument(
                         "Affine2D matrix must be 3x3");
                 for (auto& row : mtx)
                     if (row.size() != 3)
                         throw std::invalid_argument(
                             "Affine2D matrix must be 3x3");
                 return plot::Affine2D{mtx[0][0], mtx[1][0],
                                       mtx[0][1], mtx[1][1],
                                       mtx[0][2], mtx[1][2]};
             }),
             py::arg("matrix"));
        // mpl parity: scale/translate/rotate_* are instance
        // mutators only (Affine2D().scale(2)), not static factories.
    cls_transforms_1.def("get_matrix",
             [](const plot::Affine2D& t) {
                 return std::vector<std::vector<float>>{
                     {t.a, t.c, t.e}, {t.b, t.d, t.f}, {0, 0, 1}};
             });
        // mpl Affine2D.from_values(a, b, c, d, e, f) — static.
    cls_transforms_1.def_static("from_values",
             [](float a, float b, float c, float d, float e,
                float f) {
                 return plot::Affine2D{a, b, c, d, e, f};
             },
             py::arg("a"), py::arg("b"), py::arg("c"), py::arg("d"),
             py::arg("e"), py::arg("f"));
        // mpl Affine2D.to_values() → (a, b, c, d, e, f).
    cls_transforms_1.def("to_values",
             [](const plot::Affine2D& t) {
                 return std::tuple{t.a, t.b, t.c, t.d, t.e, t.f};
             });
    cls_transforms_1.def("set_matrix",
             [](plot::Affine2D& t,
                const std::vector<std::vector<float>>& mtx) {
                 if (mtx.size() != 3)
                     throw std::invalid_argument(
                         "Affine2D matrix must be 3x3");
                 for (auto& row : mtx)
                     if (row.size() != 3)
                         throw std::invalid_argument(
                             "Affine2D matrix must be 3x3");
                 t = plot::Affine2D{mtx[0][0], mtx[1][0],
                                    mtx[0][1], mtx[1][1],
                                    mtx[0][2], mtx[1][2]};
             },
             py::arg("mtx"));
    cls_transforms_1.def("clear",
             [](plot::Affine2D& t) {
                 t = plot::Affine2D{};
                 return t;
             },
             py::return_value_policy::copy);
        // mpl mutators premultiply (mtx = Op @ mtx) except
        // translate, which adds to the translation column. All
        // return self for chaining.
    cls_transforms_1.def("translate",
             [](plot::Affine2D& t, float tx, float ty) {
                 t.e += tx; t.f += ty;
                 return t;
             },
             py::arg("tx"), py::arg("ty"),
             py::return_value_policy::copy);
    cls_transforms_1.def("scale",
             [](plot::Affine2D& t, float sx, const py::object& sy) {
                 float syv = sy.is_none() ? sx : sy.cast<float>();
                 t.a *= sx; t.c *= sx; t.e *= sx;
                 t.b *= syv; t.d *= syv; t.f *= syv;
                 return t;
             },
             py::arg("sx"), py::arg("sy") = py::none(),
             py::return_value_policy::copy);
    cls_transforms_1.def("rotate",
             [](plot::Affine2D& t, float theta) {
                 t = plot::Affine2D::rotate(theta).concat(t);
                 return t;
             },
             py::arg("theta"),
             py::return_value_policy::copy);
    cls_transforms_1.def("rotate_deg",
             [](plot::Affine2D& t, float deg) {
                 t = plot::Affine2D::rotateDeg(deg).concat(t);
                 return t;
             },
             py::arg("degrees"),
             py::return_value_policy::copy);
    cls_transforms_1.def("rotate_deg_around",
             [](plot::Affine2D& t, float x, float y, float deg) {
                 t = plot::Affine2D::rotateAround(x, y, deg)
                         .concat(t);
                 return t;
             },
             py::arg("x"), py::arg("y"), py::arg("degrees"),
             py::return_value_policy::copy);
    cls_transforms_1.def("skew_deg",
             [](plot::Affine2D& t, float xDeg, float yDeg) {
                 t = plot::Affine2D::skewDeg(xDeg, yDeg).concat(t);
                 return t;
             },
             py::arg("xSkewDeg"), py::arg("ySkewDeg"),
             py::return_value_policy::copy);
    cls_transforms_1.def("rotate_around",
             [](plot::Affine2D& t, float x, float y, float theta) {
                 t = plot::Affine2D::rotateAround(
                     x, y, theta * 180.0f / 3.14159265358979f)
                         .concat(t);
                 return t;
             },
             py::arg("x"), py::arg("y"), py::arg("theta"),
             py::return_value_policy::copy);
    cls_transforms_1.def("skew",
             [](plot::Affine2D& t, float xShear, float yShear) {
                 t = plot::Affine2D::skew(xShear, yShear).concat(t);
                 return t;
             },
             py::arg("xShear"), py::arg("yShear"),
             py::return_value_policy::copy);
}

inline void transforms_003(py::class_<plot::IdentityTransform, plot::Transform,
                   std::shared_ptr<plot::IdentityTransform>>& cls_transforms_2) {
    cls_transforms_2.def(py::init<>());
}

inline void transforms_004(py::class_<plot::BlendedGenericTransform, plot::Transform,
                   std::shared_ptr<plot::BlendedGenericTransform>>& cls_transforms_3) {
    cls_transforms_3.def(py::init<plot::TransformPtr, plot::TransformPtr>(),
             py::arg("x_transform"), py::arg("y_transform"));
}

inline void transforms_005(py::class_<plot::CompositeGenericTransform, plot::Transform,
                   std::shared_ptr<plot::CompositeGenericTransform>>& cls_transforms_4) {
    cls_transforms_4.def(py::init<plot::TransformPtr, plot::TransformPtr>(),
             py::arg("a"), py::arg("b"));
}

inline void transforms_006(auto&& tm) {
    tm.def("blended_transform_factory",
           &plot::blendedTransformFactory,
           py::arg("x_transform"), py::arg("y_transform"));
}

inline void transforms_007(auto&& tm) {
    tm.def("offset_copy",
           [](const plot::Transform& base, const py::object& fig,
              float x, float y, const std::string& units) {
               float dpi = 100.0f;
               if (!fig.is_none()) {
                   auto f = fig.cast<std::shared_ptr<PyFigure>>();
                   dpi = f->fig().style().dpi;
               } else if (units != "dots") {
                   throw std::invalid_argument(
                       "For units of inches or points a fig "
                       "kwarg is needed");
               }
               return plot::offsetCopy(base, dpi, x, y, units);
           },
           py::arg("trans"), py::arg("fig") = py::none(),
           py::arg("x") = 0.0f, py::arg("y") = 0.0f,
           py::arg("units") = "inches");
}

inline void transforms_008(py::class_<plot::ScaledTranslation, plot::Affine2D,
                   std::shared_ptr<plot::ScaledTranslation>>& cls_transforms_5) {
    cls_transforms_5.def(py::init([](float xt, float yt,
                         const plot::Transform& scaleT) {
                 return plot::ScaledTranslation{xt, yt, scaleT};
             }),
             py::arg("xt"), py::arg("yt"), py::arg("scale_trans"));
}

inline void transforms_009(py::class_<plot::AffineDeltaTransform, plot::Transform,
                   std::shared_ptr<plot::AffineDeltaTransform>>& cls_transforms_6, py::module_& m) {
    cls_transforms_6.def(py::init<plot::TransformPtr>(), py::arg("transform"));
    cls_transforms_6.def("get_matrix",
             [](const plot::AffineDeltaTransform& t) {
                 if (!t.isAffine())
                     throw std::runtime_error(
                         "non-affine base transform has no matrix");
                 auto m = t.deltaMatrix();
                 return std::vector<std::vector<float>>{
                     {m.a, m.c, m.e}, {m.b, m.d, m.f}, {0, 0, 1}};
             });
}

inline void transforms_010(auto&& bboxBounds, py::class_<plot::BboxTransform, plot::Affine2D,
                   std::shared_ptr<plot::BboxTransform>>& cls_transforms_7) {
    cls_transforms_7.def(py::init([bboxBounds](const PyBbox& boxin,
                                   const PyBbox& boxout) {
                 auto in = bboxBounds(boxin), out = bboxBounds(boxout);
                 return plot::BboxTransform{in[0], in[1], in[2],
                                            in[3], out[0], out[1],
                                            out[2], out[3]};
             }),
             py::arg("boxin"), py::arg("boxout"));
}

inline void transforms_011(auto&& bboxBounds, py::class_<plot::BboxTransformTo, plot::BboxTransform,
                   std::shared_ptr<plot::BboxTransformTo>>& cls_transforms_8) {
    cls_transforms_8.def(py::init([bboxBounds](const PyBbox& boxout) {
                 auto o = bboxBounds(boxout);
                 return plot::BboxTransformTo{o[0], o[1], o[2],
                                              o[3]};
             }),
             py::arg("boxout"));
}

inline void transforms_012(auto&& bboxBounds, py::class_<plot::BboxTransformFrom, plot::BboxTransform,
                   std::shared_ptr<plot::BboxTransformFrom>>& cls_transforms_9) {
    cls_transforms_9.def(py::init([bboxBounds](const PyBbox& boxin) {
                 auto i = bboxBounds(boxin);
                 return plot::BboxTransformFrom{i[0], i[1], i[2],
                                                i[3]};
             }),
             py::arg("boxin"));
}

inline void transforms_013(auto&& tm) {
    tm.def("composite_transform_factory",
           &plot::compositeTransformFactory,
           py::arg("a"), py::arg("b"));
}

inline void transforms_014(auto&& tm) {
    tm.def("nonsingular",
           [](double vmin, double vmax, double expander,
              double tiny, bool increasing) {
               if (!std::isfinite(vmin) || !std::isfinite(vmax))
                   return std::pair{-expander, expander};
               bool swapped = false;
               if (vmax < vmin) {
                   std::swap(vmin, vmax);
                   swapped = true;
               }
               const double maxabs =
                   std::max(std::abs(vmin), std::abs(vmax));
               if (maxabs <
                   (1e6 / tiny) * std::numeric_limits<double>::min()) {
                   vmin = -expander;
                   vmax = expander;
               } else if (vmax - vmin <= maxabs * tiny) {
                   if (vmax == 0 && vmin == 0) {
                       vmin = -expander;
                       vmax = expander;
                   } else {
                       vmin -= expander * std::abs(vmin);
                       vmax += expander * std::abs(vmax);
                   }
               }
               if (swapped && !increasing)
                   std::swap(vmin, vmax);
               return std::pair{vmin, vmax};
           },
           py::arg("vmin"), py::arg("vmax"),
           py::arg("expander") = 0.001, py::arg("tiny") = 1e-15,
           py::arg("increasing") = true);
}

} // namespace vpbind

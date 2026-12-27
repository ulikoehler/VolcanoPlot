// colors bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void colors_001(auto&& cm, auto&& toRgba) {
    cm.def("is_color_like",
           [toRgba](const py::object& c) {
               try { (void)toRgba(c); return true; }
               catch (...) { return false; }
           },
           py::arg("c"));
}

inline void colors_002(auto&& cm, auto&& rgbaTupleF64) {
    cm.def("to_rgba",
           [rgbaTupleF64](const py::object& c,
                          const py::object& alpha) {
               py::tuple t = py::cast<py::tuple>(rgbaTupleF64(c));
               if (alpha.is_none()) return py::object(t);
               return py::object(py::make_tuple(
                   t[0], t[1], t[2], alpha.cast<double>()));
           },
           py::arg("c"), py::arg("alpha") = py::none());
}

inline void colors_003(auto&& cm, auto&& rgbaTupleF64) {
    cm.def("to_rgb",
           [rgbaTupleF64](const py::object& c) {
               py::tuple t = py::cast<py::tuple>(rgbaTupleF64(c));
               return py::make_tuple(t[0], t[1], t[2]);
           },
           py::arg("c"));
}

inline void colors_004(auto&& cm, auto&& toRgba) {
    cm.def("to_hex",
           [toRgba](const py::object& c, bool keep_alpha) {
               auto col = toRgba(c);
               auto to8 = [](float v) {
                   return int(std::clamp(v, 0.0f, 1.0f) * 255.0f +
                              0.5f);
               };
               if (keep_alpha)
                   return std::format("#{:02x}{:02x}{:02x}{:02x}",
                                      to8(col.r), to8(col.g),
                                      to8(col.b), to8(col.a));
               return std::format("#{:02x}{:02x}{:02x}",
                                  to8(col.r), to8(col.g),
                                  to8(col.b));
           },
           py::arg("c"), py::arg("keep_alpha") = false);
}

inline void colors_005(auto&& cm) {
    cm.def("rgb2hex",
           [cm](const py::object& c) {
               return cm.attr("to_hex")(c, py::arg("keep_alpha") = false);
           },
           py::arg("c"));
}

inline void colors_006(auto&& cm) {
    cm.def("hex2color",
           [](const std::string& s) {
               auto c = plot::Color::parse(s);
               if (!c) throw std::invalid_argument("bad hex color");
               return py::make_tuple(c->r, c->g, c->b);
           },
           py::arg("s"));
}

inline void colors_007(auto&& cm, auto&& toRgba) {
    cm.def("same_color",
           [toRgba](const py::object& a, const py::object& b) {
               auto ca = toRgba(a), cb = toRgba(b);
               return ca.r == cb.r && ca.g == cb.g && ca.b == cb.b &&
                      ca.a == cb.a;
           },
           py::arg("c1"), py::arg("c2"));
}

inline void colors_008(auto&& cm, auto&& rgbaTupleF64) {
    cm.def("to_rgba_array",
           [rgbaTupleF64](const py::object& c,
                          const py::object& alpha) {
               auto applyAlpha = [&alpha](py::object t) {
                   if (alpha.is_none()) return t;
                   py::tuple tp = py::cast<py::tuple>(t);
                   return py::object(py::make_tuple(
                       tp[0], tp[1], tp[2], alpha.cast<double>()));
               };
               py::list out;
               // mpl accepts a single color spec too — returns
               // shape (1,4).
               if (!py::isinstance<py::sequence>(c) ||
                   py::isinstance<py::str>(c)) {
                   out.append(applyAlpha(rgbaTupleF64(c)));
                   return out;
               }
               auto seq = py::reinterpret_borrow<py::sequence>(c);
               if (py::len(seq) > 0 &&
                   !py::isinstance<py::sequence>(
                       py::reinterpret_borrow<py::object>(
                           seq[py::int_(0)])) &&
                   !py::isinstance<py::str>(
                       py::reinterpret_borrow<py::object>(
                           seq[py::int_(0)])) &&
                   (py::len(seq) == 3 || py::len(seq) == 4)) {
                   out.append(applyAlpha(rgbaTupleF64(c)));
                   return out;
               }
               for (auto item : seq) {
                   out.append(applyAlpha(rgbaTupleF64(
                       py::reinterpret_borrow<py::object>(item))));
               }
               return out;
           },
           py::arg("c"), py::arg("alpha") = py::none());
}

inline void colors_009(auto&& cm) {
    cm.def("hsv_to_rgb",
           [](const py::object& hsv) {
               auto v = hsv.cast<std::vector<float>>();
               if (v.size() != 3)
                   throw std::invalid_argument("hsv must be (h,s,v)");
               float h = v[0] - std::floor(v[0]), s = v[1], val = v[2];
               float f = h * 6.0f;
               int i = int(f);
               float p = val * (1 - s), q = val * (1 - s * (f - i)),
                     t = val * (1 - s * (1 - (f - i)));
               float r, g, b;
               switch (i % 6) {
               case 0: r = val; g = t; b = p; break;
               case 1: r = q; g = val; b = p; break;
               case 2: r = p; g = val; b = t; break;
               case 3: r = p; g = q; b = val; break;
               case 4: r = t; g = p; b = val; break;
               default: r = val; g = p; b = q; break;
               }
               return py::make_tuple(r, g, b);
           },
           py::arg("hsv"));
}

inline void colors_010(auto&& cm) {
    cm.def("rgb_to_hsv",
           [](const py::object& rgb) {
               auto v = rgb.cast<std::vector<float>>();
               if (v.size() != 3)
                   throw std::invalid_argument("rgb must be (r,g,b)");
               float r = v[0], g = v[1], b = v[2];
               float mx = std::max({r, g, b}), mn = std::min({r, g, b});
               float d = mx - mn;
               float h = 0.0f;
               if (d > 0) {
                   if (mx == r) h = std::fmod((g - b) / d, 6.0f);
                   else if (mx == g) h = (b - r) / d + 2.0f;
                   else h = (r - g) / d + 4.0f;
                   h /= 6.0f;
                   if (h < 0) h += 1.0f;
               }
               float s = mx > 0 ? d / mx : 0.0f;
               return py::make_tuple(h, s, mx);
           },
           py::arg("rgb"));
}

inline void colors_011(py::class_<plot::Normalize, std::shared_ptr<plot::Normalize>>& normCls, auto&& vminKw) {
    normCls.def(py::init([vminKw](const py::object& vmin,
                               const py::object& vmax,
                               bool clip)
                 -> std::shared_ptr<plot::Normalize> {
                 return vminKw(vmin, vmax, clip,
                               std::make_shared<plot::NormalizeLinear>());
             }),
             py::arg("vmin") = py::none(), py::arg("vmax") = py::none(),
             py::arg("clip") = false);
        // __call__ on a scalar or a sequence (mpl returns a masked
        // array — a plain float/list here).
    normCls.def("__call__",
             [](const plot::Normalize& n, const py::object& v,
                const py::object& clip) -> py::object {
                 auto map1 = [&](float x) {
                     if (!clip.is_none()) {
                         // mpl clip kwarg overrides per call.
                         bool sv = n.clip();
                         const_cast<plot::Normalize&>(n)
                             .setClip(clip.cast<bool>());
                         float t = n(x);
                         const_cast<plot::Normalize&>(n).setClip(sv);
                         return t;
                     }
                     return n(x);
                 };
                 if (py::isinstance<py::sequence>(v) &&
                     !py::isinstance<py::str>(v)) {
                     py::list out;
                     for (auto item :
                          py::reinterpret_borrow<py::sequence>(v))
                         out.append(map1(
                             py::reinterpret_borrow<py::object>(item)
                                 .cast<float>()));
                     return std::move(out);
                 }
                 return py::float_(map1(v.cast<float>()));
             },
             py::arg("value"), py::arg("clip") = py::none());
    normCls.def("inverse",
             [](const plot::Normalize& n, const py::object& v)
                 -> py::object {
                 if (py::isinstance<py::sequence>(v) &&
                     !py::isinstance<py::str>(v)) {
                     py::list out;
                     for (auto item :
                          py::reinterpret_borrow<py::sequence>(v))
                         out.append(n.inverse(
                             py::reinterpret_borrow<py::object>(item)
                                 .cast<float>()));
                     return std::move(out);
                 }
                 return py::float_(n.inverse(v.cast<float>()));
             },
             py::arg("value"));
    normCls.def("autoscale",
             [](plot::Normalize& n, const py::object& a) {
                 n.autoscaleForce(toFloats(a));
             },
             py::arg("A"));
    normCls.def("autoscale_None",
             [](plot::Normalize& n, const py::object& a) {
                 n.autoscale(toFloats(a));
             },
             py::arg("A"));
        // mpl .scaled() → vmin/vmax both set.
    normCls.def("scaled", &plot::Normalize::hasRange);
    normCls.def_property("vmin",
             [](const plot::Normalize& n) -> py::object {
                 return std::isnan(n.vmin())
                     ? py::object(py::none())
                     : py::object(py::float_(n.vmin()));
             },
             [](plot::Normalize& n, const py::object& v) {
                 n.setVmin(v.is_none() ? std::nanf("")
                                       : v.cast<float>());
             });
    normCls.def_property("vmax",
             [](const plot::Normalize& n) -> py::object {
                 return std::isnan(n.vmax())
                     ? py::object(py::none())
                     : py::object(py::float_(n.vmax()));
             },
             [](plot::Normalize& n, const py::object& v) {
                 n.setVmax(v.is_none() ? std::nanf("")
                                       : v.cast<float>());
             });
    normCls.def_property("clip", &plot::Normalize::clip,
                      &plot::Normalize::setClip);
}

inline void colors_012(py::class_<plot::NoNorm, plot::Normalize,
                   std::shared_ptr<plot::NoNorm>>& cls_colors_1, auto&& vminKw) {
    cls_colors_1.def(py::init([vminKw](const py::object& vmin,
                               const py::object& vmax, bool clip) {
                 return vminKw(vmin, vmax, clip,
                               std::make_shared<plot::NoNorm>());
             }),
             py::arg("vmin") = py::none(), py::arg("vmax") = py::none(),
             py::arg("clip") = false);
}

inline void colors_013(py::class_<plot::LogNorm, plot::Normalize,
                   std::shared_ptr<plot::LogNorm>>& cls_colors_2, auto&& vminKw) {
    cls_colors_2.def(py::init([vminKw](const py::object& vmin,
                               const py::object& vmax, bool clip) {
                 return vminKw(vmin, vmax, clip,
                               std::make_shared<plot::LogNorm>());
             }),
             py::arg("vmin") = py::none(), py::arg("vmax") = py::none(),
             py::arg("clip") = false);
}

inline void colors_014(py::class_<plot::PowerNorm, plot::Normalize,
                   std::shared_ptr<plot::PowerNorm>>& cls_colors_3, auto&& vminKw) {
    cls_colors_3.def(py::init([vminKw](float gamma, const py::object& vmin,
                               const py::object& vmax, bool clip) {
                 return vminKw(vmin, vmax, clip,
                               std::make_shared<plot::PowerNorm>(gamma));
             }),
             py::arg("gamma"), py::arg("vmin") = py::none(),
             py::arg("vmax") = py::none(), py::arg("clip") = false);
    cls_colors_3.def_property_readonly("gamma", &plot::PowerNorm::gamma);
}

inline void colors_015(py::class_<plot::SymLogNorm, plot::Normalize,
                   std::shared_ptr<plot::SymLogNorm>>& cls_colors_4, auto&& vminKw) {
    cls_colors_4.def(py::init([vminKw](float linthresh, float linscale,
                               const py::object& vmin,
                               const py::object& vmax, bool clip) {
                 return vminKw(vmin, vmax, clip,
                               std::make_shared<plot::SymLogNorm>(
                                   linthresh, linscale));
             }),
             py::arg("linthresh"), py::arg("linscale") = 1.0f,
             py::arg("vmin") = py::none(), py::arg("vmax") = py::none(),
             py::arg("clip") = false);
    cls_colors_4.def_property_readonly("linthresh", &plot::SymLogNorm::linthresh);
    cls_colors_4.def_property_readonly("linscale", &plot::SymLogNorm::linscale);
}

inline void colors_016(py::class_<plot::AsinhNorm, plot::Normalize,
                   std::shared_ptr<plot::AsinhNorm>>& cls_colors_5, auto&& vminKw) {
    cls_colors_5.def(py::init([vminKw](float linear_width,
                               const py::object& vmin,
                               const py::object& vmax, bool clip) {
                 return vminKw(vmin, vmax, clip,
                               std::make_shared<plot::AsinhNorm>(
                                   linear_width));
             }),
             py::arg("linear_width") = 1.0f, py::arg("vmin") = py::none(),
             py::arg("vmax") = py::none(), py::arg("clip") = false);
    cls_colors_5.def_property_readonly("linear_width",
                               &plot::AsinhNorm::linearWidth);
}

inline void colors_017(py::class_<plot::BoundaryNorm, plot::Normalize,
                   std::shared_ptr<plot::BoundaryNorm>>& cls_colors_6) {
    cls_colors_6.def(py::init([](const std::vector<float>& bounds,
                         int ncolors, bool clip,
                         const std::string& extend) {
                 if (bounds.size() < 2)
                     throw std::invalid_argument(
                         "BoundaryNorm needs >= 2 boundaries");
                 plot::BoundaryExtend ext = plot::BoundaryExtend::Neither;
                 if (extend == "min") ext = plot::BoundaryExtend::Min;
                 else if (extend == "max") ext = plot::BoundaryExtend::Max;
                 else if (extend == "both") ext = plot::BoundaryExtend::Both;
                 else if (extend != "neither")
                     throw std::invalid_argument(
                         "extend must be 'neither', 'min', 'max' or "
                         "'both'");
                 auto n = std::make_shared<plot::BoundaryNorm>(
                     bounds, static_cast<size_t>(ncolors), ext);
                 n->setClip(clip);
                 return n;
             }),
             py::arg("boundaries"), py::arg("ncolors"),
             py::arg("clip") = false, py::arg("extend") = "neither");
    cls_colors_6.def_property_readonly("boundaries",
                               &plot::BoundaryNorm::boundaries);
    cls_colors_6.def_property_readonly("N",
                               [](const plot::BoundaryNorm& n) {
                                   return n.boundaries().size();
                               });
}

inline void colors_018(py::class_<plot::CenteredNorm, plot::Normalize,
                   std::shared_ptr<plot::CenteredNorm>>& cls_colors_7) {
    cls_colors_7.def(py::init([](float vcenter, const py::object& halfrange,
                         bool clip) {
                 auto n = std::make_shared<plot::CenteredNorm>(
                     vcenter, halfrange.is_none()
                                  ? std::nanf("")
                                  : halfrange.cast<float>());
                 n->setClip(clip);
                 return n;
             }),
             py::arg("vcenter") = 0.0f,
             py::arg("halfrange") = py::none(),
             py::arg("clip") = false);
    cls_colors_7.def_property_readonly("vcenter", &plot::CenteredNorm::center);
}

} // namespace vpbind

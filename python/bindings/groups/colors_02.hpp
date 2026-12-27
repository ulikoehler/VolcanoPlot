// colors bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void colors_019(py::class_<plot::TwoSlopeNorm, plot::Normalize,
                   std::shared_ptr<plot::TwoSlopeNorm>>& cls_colors_8) {
    cls_colors_8.def(py::init([](float vcenter, const py::object& vmin,
                         const py::object& vmax) {
                 auto n = std::make_shared<plot::TwoSlopeNorm>(vcenter);
                 if (!vmin.is_none()) n->setVmin(vmin.cast<float>());
                 if (!vmax.is_none()) n->setVmax(vmax.cast<float>());
                 return n;
             }),
             py::arg("vcenter") = 0.0f, py::arg("vmin") = py::none(),
             py::arg("vmax") = py::none());
    cls_colors_8.def_property_readonly("vcenter", &plot::TwoSlopeNorm::vcenter);
}

inline void colors_020(py::class_<plot::FuncNorm, plot::Normalize,
                   std::shared_ptr<plot::FuncNorm>>& cls_colors_9) {
    cls_colors_9.def(py::init([](const py::object& functions,
                         const py::object& vmin,
                         const py::object& vmax, bool clip) {
                 auto pair = functions.cast<py::sequence>();
                 if (pair.size() != 2)
                     throw std::invalid_argument(
                         "FuncNorm expects (forward, inverse)");
                 py::function fwd = pair[0].cast<py::function>();
                 py::function inv = pair[1].cast<py::function>();
                 auto n = std::make_shared<plot::FuncNorm>(
                     [fwd](float v, float, float) {
                         py::gil_scoped_acquire g;
                         return fwd(v).cast<float>();
                     },
                     [inv](float t, float, float) {
                         py::gil_scoped_acquire g;
                         return inv(t).cast<float>();
                     });
                 if (!vmin.is_none()) n->setVmin(vmin.cast<float>());
                 if (!vmax.is_none()) n->setVmax(vmax.cast<float>());
                 n->setClip(clip);
                 return n;
             }),
             py::arg("functions"), py::arg("vmin") = py::none(),
             py::arg("vmax") = py::none(), py::arg("clip") = false);
}

inline void colors_021(py::class_<PyColormap>& cls_colors_10, auto&& rgbaTuple) {
    cls_colors_10.def_property_readonly("name",
            [](const PyColormap& c) { return c.cm->name; });
    cls_colors_10.def_property_readonly("N",
            [](const PyColormap& c) { return c.cm->stops.size(); });
        // mpl cmap(X): scalar → (r,g,b,a); sequence → list.
    cls_colors_10.def("__call__",
             [rgbaTuple](const PyColormap& c, const py::object& x,
                         const py::object& alpha,
                         bool bytes) -> py::object {
                 auto map1 = [&](float t) -> py::object {
                     auto col = c.cm->sample(t);
                     if (!alpha.is_none()) col.a = alpha.cast<float>();
                     if (bytes) {
                         auto to8 = [](float v) {
                             return int(std::clamp(v, 0.0f, 1.0f) *
                                        255.0f + 0.5f);
                         };
                         return py::make_tuple(to8(col.r), to8(col.g),
                                               to8(col.b), to8(col.a));
                     }
                     return rgbaTuple(col);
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
             py::arg("X"), py::arg("alpha") = py::none(),
             py::arg("bytes") = false);
    cls_colors_10.def("reversed",
             [](const PyColormap& c, const py::object& name) {
                 auto rev = c.cm->reversed();
                 if (!name.is_none()) rev.name = name.cast<std::string>();
                 return PyColormap{
                     &plot::Colormap::registerCmap(std::move(rev), true)};
             },
             py::arg("name") = py::none());
    cls_colors_10.def("resampled",
             [](const PyColormap& c, int lutsize, const py::object& name) {
                 plot::Colormap r;
                 r.name = name.is_none()
                     ? c.cm->name : name.cast<std::string>();
                 r.discrete = true;  // LUT sampling == listed
                 r.bad = c.cm->bad; r.under = c.cm->under;
                 r.over = c.cm->over;
                 for (int i = 0; i < lutsize; ++i)
                     r.stops.push_back(
                         c.cm->sample(float(i) / float(lutsize - 1)));
                 return PyColormap{
                     &plot::Colormap::registerCmap(std::move(r), true)};
             },
             py::arg("lutsize"), py::arg("name") = py::none());
    cls_colors_10.def("copy",
             [](const PyColormap& c) {
                 auto dup = *c.cm;
                 dup.name = c.cm->name;
                 return PyColormap{
                     &plot::Colormap::registerCmap(dup, true)};
             });
        // mpl set_bad/set_under/set_over(color=None, alpha=None):
        // mutate in place — here: re-register the modified copy.
    cls_colors_10.def("set_bad",
             [](PyColormap& c, const py::object& color,
                const py::object& alpha) {
                 auto next = *c.cm;
                 if (color.is_none()) next.bad.reset();
                 else {
                     auto col = parseColor(color);
                     if (!alpha.is_none()) col.a = alpha.cast<float>();
                     next.bad = col;
                 }
                 c.mutate(std::move(next));
             },
             py::arg("color") = py::none(), py::arg("alpha") = py::none());
    cls_colors_10.def("set_under",
             [](PyColormap& c, const py::object& color,
                const py::object& alpha) {
                 auto next = *c.cm;
                 if (color.is_none()) next.under.reset();
                 else {
                     auto col = parseColor(color);
                     if (!alpha.is_none()) col.a = alpha.cast<float>();
                     next.under = col;
                 }
                 c.mutate(std::move(next));
             },
             py::arg("color") = py::none(), py::arg("alpha") = py::none());
    cls_colors_10.def("set_over",
             [](PyColormap& c, const py::object& color,
                const py::object& alpha) {
                 auto next = *c.cm;
                 if (color.is_none()) next.over.reset();
                 else {
                     auto col = parseColor(color);
                     if (!alpha.is_none()) col.a = alpha.cast<float>();
                     next.over = col;
                 }
                 c.mutate(std::move(next));
             },
             py::arg("color") = py::none(), py::arg("alpha") = py::none());
    cls_colors_10.def("get_bad", [rgbaTuple](const PyColormap& c) {
                 return rgbaTuple(c.cm->bad.value_or(
                     plot::Color::transparent()));
             });
    cls_colors_10.def("get_under", [rgbaTuple](const PyColormap& c) {
                 return rgbaTuple(c.cm->under.value_or(
                     c.cm->stops.empty() ? plot::Color::black()
                                         : c.cm->stops.front()));
             });
    cls_colors_10.def("get_over", [rgbaTuple](const PyColormap& c) {
                 return rgbaTuple(c.cm->over.value_or(
                     c.cm->stops.empty() ? plot::Color::black()
                                         : c.cm->stops.back()));
             });
    cls_colors_10.def("is_gray", [](const PyColormap& c) {
                 for (auto& s : c.cm->stops)
                     if (s.r != s.g || s.g != s.b) return false;
                 return true;
             });
}

inline void colors_022(auto&& cm) {
    cm.def("_lc_ctor",
           [](const py::object& colors, const std::string& name,
              const py::object& N) {
                 std::vector<plot::Color> cs;
                 for (auto item :
                      py::reinterpret_borrow<py::sequence>(colors))
                     cs.push_back(
                         parseColor(py::reinterpret_borrow<py::object>(
                             item)));
                 if (!N.is_none() &&
                     int(N.cast<int>()) != int(cs.size())) {
                     // mpl N truncates/resamples the list.
                     int n = N.cast<int>();
                     std::vector<plot::Color> rs;
                     for (int i = 0; i < n; ++i)
                         rs.push_back(cs[size_t(
                             i * cs.size() / size_t(n))]);
                     cs = std::move(rs);
                 }
                 auto lc = plot::Colormap::listed(name, std::move(cs));
                 return PyColormap{
                     &plot::Colormap::registerCmap(std::move(lc), true)};
           },
           py::arg("colors"), py::arg("name") = "from_list",
           py::arg("N") = py::none());
}

inline void colors_023(auto&& cm) {
    cm.def("_lsc_ctor",
           [](const std::string& name, const py::dict& segdata,
              int N, float gamma) {
                 auto chan = [&](const char* k) {
                     std::vector<plot::Colormap::SegPoint> sp;
                     if (!segdata.contains(k)) return sp;
                     for (auto item : py::reinterpret_borrow<py::sequence>(
                              py::reinterpret_borrow<py::object>(
                                  segdata[k]))) {
                         auto row = py::reinterpret_borrow<py::sequence>(
                             py::reinterpret_borrow<py::object>(item));
                         sp.push_back({row[0].cast<float>(),
                                       row[1].cast<float>(),
                                       row[2].cast<float>()});
                     }
                     return sp;
                 };
                 auto sc = plot::Colormap::segmented(
                     name, chan("red"), chan("green"), chan("blue"),
                     size_t(N));
                 if (gamma != 1.0f)
                     for (auto& s : sc.stops) {
                         s.r = std::pow(s.r, gamma);
                         s.g = std::pow(s.g, gamma);
                         s.b = std::pow(s.b, gamma);
                     }
                 return PyColormap{
                     &plot::Colormap::registerCmap(std::move(sc), true)};
           },
           py::arg("name"), py::arg("segmentdata"),
           py::arg("N") = 256, py::arg("gamma") = 1.0f);
}

inline void colors_024(auto&& cm) {
    cm.def("_lsc_from_list",
           [](const std::string& name, const py::object& colors,
              const py::object& N, float gamma) {
                 std::vector<plot::Color> cs;
                 if (py::isinstance<PyColormap>(colors) ||
                     py::isinstance<py::str>(colors)) {
                     const plot::Colormap& src =
                         py::isinstance<PyColormap>(colors)
                             ? *colors.cast<PyColormap>().cm
                             : plot::Colormap::byName(
                                   colors.cast<std::string>());
                     int n = N.is_none() ? 256 : N.cast<int>();
                     cs.reserve(size_t(n));
                     for (int i = 0; i < n; ++i)
                         cs.push_back(src.sample(
                             n > 1 ? float(i) / float(n - 1) : 0.0f));
                 } else {
                     std::vector<plot::Color> base;
                     for (auto item :
                          py::reinterpret_borrow<py::sequence>(colors))
                         base.push_back(parseColor(
                             py::reinterpret_borrow<py::object>(item)));
                     if (base.empty())
                         throw std::invalid_argument(
                             "colors list is empty");
                     int n = N.is_none() ? int(base.size())
                                         : N.cast<int>();
                     cs.reserve(size_t(n));
                     for (int i = 0; i < n; ++i) {
                         float t =
                             n > 1 ? float(i) / float(n - 1) : 0.0f;
                         float pos = t * float(base.size() - 1);
                         size_t lo = size_t(pos);
                         size_t hi =
                             std::min(lo + 1, base.size() - 1);
                         float f = pos - float(lo);
                         auto& A = base[lo];
                         auto& B = base[hi];
                         cs.push_back(plot::Color::fromRgba8(
                             uint8_t((1 - f) * A.r * 255 +
                                     f * B.r * 255 + 0.5f),
                             uint8_t((1 - f) * A.g * 255 +
                                     f * B.g * 255 + 0.5f),
                             uint8_t((1 - f) * A.b * 255 +
                                     f * B.b * 255 + 0.5f),
                             uint8_t((1 - f) * A.a * 255 +
                                     f * B.a * 255 + 0.5f)));
                     }
                 }
                 plot::Colormap sc;
                 sc.name = name;
                 sc.stops = std::move(cs);
                 if (gamma != 1.0f)
                     for (auto& s : sc.stops) {
                         s.r = std::pow(s.r, gamma);
                         s.g = std::pow(s.g, gamma);
                         s.b = std::pow(s.b, gamma);
                     }
                 return PyColormap{
                     &plot::Colormap::registerCmap(std::move(sc), true)};
           },
           py::arg("name"), py::arg("colors"),
           py::arg("N") = py::none(), py::arg("gamma") = 1.0f);
}

} // namespace vpbind

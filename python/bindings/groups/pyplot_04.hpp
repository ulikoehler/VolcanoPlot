// pyplot bindings — generated part 04
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void pyplot_004(py::module_& m) {
    m.def("switch_backend",
             [](const std::string& bk) {
                 // Only 'headless' is implemented; mpl raises for an
                 // unknown backend, we do the same.
                 if (bk != "headless" && bk != "agg" && bk != "Agg")
                     throw std::invalid_argument(
                         std::format("switch_backend: unknown backend '{}'",
                                     bk));
                 gBackend = bk;
             },
             py::arg("newbackend"));
        // mpl plt.clim — operate on the current scalar-mappable
        // (gci()), falling back to the last image on gca().
    m.def("clim",
             [](const py::object& vmin, const py::object& vmax) {
                 return py::cast(gca()).attr("clim")(vmin, vmax);
             },
             py::arg("vmin") = py::none(), py::arg("vmax") = py::none(),
             "mpl plt.clim(vmin, vmax).");
    m.def("subplot2grid",
             [](std::pair<uint32_t, uint32_t> shape,
                std::pair<uint32_t, uint32_t> loc, uint32_t rowspan,
                uint32_t colspan) {
                 return py::cast(gcf()).attr("subplot2grid")(
                     shape, loc, py::arg("rowspan") = rowspan,
                     py::arg("colspan") = colspan);
             },
             py::arg("shape"), py::arg("loc"), py::arg("rowspan") = 1,
             py::arg("colspan") = 1,
             "mpl plt.subplot2grid(shape, loc, rowspan, colspan).");
        // mpl plt.polar — ensure a polar axes then plot.
    m.def("polar",
             [](py::args args, py::kwargs kw) {
                 auto f = gcf();
                 PyAxes a;
                 if (f->fig().allAxes().empty() || !f->currentAx_) {
                     a = subplotAt(f, 1, 1, 0, 0, "polar");
                 } else {
                     a = {f, f->currentAx_};
                     if (a.ax->projection().kind !=
                         plot::ProjectionKind::Polar)
                         a.ax->setProjection("polar");
                 }
                 return py::cast(a).attr("plot")(*args, **kw);
             });
        // mpl plt.box(on=None) — toggle the axes frame.
    m.def("box",
             [](const py::object& on) {
                 auto a = gca();
                 a.ax->setFrameOn(on.is_none() ? !a.ax->frameOn()
                                               : on.cast<bool>());
             },
             py::arg("on") = py::none());
        // mpl plt.set_cmap / named colormap shortcuts (plt.viridis() …).
    m.def("set_cmap",
             [](const std::string& name) {
                 gRcParams->set("image.cmap", py::str(name));
             },
             py::arg("cmap"));
        // mpl plt.figaspect — compute figsize honoring an aspect ratio
        // (scalar = height/width; array → rows/cols).
    m.def("figaspect",
             [](const py::object& arg) {
                 float ratio;
                 if (py::isinstance<py::float_>(arg) ||
                     py::isinstance<py::int_>(arg))
                     ratio = arg.cast<float>();
                 else {
                     auto arr = py::cast<py::array>(arg);
                     ratio = float(arr.shape(0)) / float(arr.shape(1));
                 }
                 // mpl: height from rc figure.figsize[1], width follows
                 // the ratio; scale so neither drops below (4,2) nor
                 // exceeds (16,16), then hard-clip.
                 float h = 4.8f;   // mpl default figure.figsize[1]
                 float w = h / ratio;
                 if (float s = std::min(w / 4.0f, h / 2.0f); s < 1.0f) {
                     w /= s;
                     h /= s;
                 }
                 if (float s = std::max(w / 16.0f, h / 16.0f); s > 1.0f) {
                     w /= s;
                     h /= s;
                 }
                 w = std::clamp(w, 4.0f, 16.0f);
                 h = std::clamp(h, 2.0f, 16.0f);
                 return py::make_tuple(w, h);
             },
             py::arg("arg"));
    m.def("get_scale_names",
             [] {
                 return py::cast(std::vector<std::string>{
                     "linear", "log", "symlog", "logit", "function",
                     "functionlog"});
             });
    m.def("draw_if_interactive", [] {});
    m.def("draw_all", [] {});
    m.def("get_current_fig_manager",
             [] { return py::cast(gcf()); });
    m.def("waitforbuttonpress", [](double) { return false; },
             py::arg("timeout") = -1.0);
}

inline void pyplot_005(py::module_& m) {
    m.def("setp",
          [](py::object obj, py::args args, py::kwargs kw) {
              std::vector<py::object> targets;
              if (py::isinstance<py::list>(obj) ||
                  py::isinstance<py::tuple>(obj) ||
                  py::isinstance<py::set>(obj)) {
                  for (auto o : obj)
                      targets.push_back(
                          py::reinterpret_borrow<py::object>(o));
              } else {
                  targets.push_back(obj);
              }
              auto setProp = [](py::object& t, const std::string& name,
                                py::object v) {
                  std::string setter = "set_" + name;
                  if (py::hasattr(t, setter.c_str())) {
                      t.attr(setter.c_str())(v);
                  } else if (py::hasattr(t, "set")) {
                      py::dict d;
                      d[py::str(name)] = v;
                      PyObject_Call(t.attr("set").ptr(),
                                    py::tuple().ptr(), d.ptr());
                  } else {
                      throw py::attribute_error(
                          "object has no property '" + name + "'");
                  }
              };
              py::list out;
              size_t i = 0;
              while (i < args.size()) {
                  std::string name = args[i].cast<std::string>();
                  if (i + 1 < args.size()) {
                      for (auto& t : targets)
                          setProp(t, name,
                                  py::reinterpret_borrow<py::object>(
                                      args[i + 1]));
                      i += 2;
                  } else {
                      // mpl query form: setp(obj, 'prop') → get value.
                      std::string getter = "get_" + name;
                      for (auto& t : targets) {
                          if (py::hasattr(t, getter.c_str()))
                              out.append(t.attr(getter.c_str())());
                          else if (py::hasattr(t, name.c_str()))
                              out.append(t.attr(name.c_str())());
                          else
                              throw py::attribute_error(
                                  "object has no property '" + name +
                                  "'");
                      }
                      ++i;
                  }
              }
              for (auto [k, v] : kw)
                  for (auto& t : targets)
                      setProp(t, k.cast<std::string>(),
                              py::reinterpret_borrow<py::object>(v));
              return out;
          });
    m.def("getp",
          [](py::object obj, const py::object& prop) -> py::object {
              if (prop.is_none()) return py::list();
              auto name = prop.cast<std::string>();
              std::string getter = "get_" + name;
              if (py::hasattr(obj, getter.c_str()))
                  return py::reinterpret_steal<py::object>(
                      PyObject_CallNoArgs(
                          obj.attr(getter.c_str()).ptr()));
              if (py::hasattr(obj, name.c_str()))
                  return py::reinterpret_steal<py::object>(
                      PyObject_CallNoArgs(obj.attr(name.c_str()).ptr()));
              throw py::attribute_error(
                  "object has no property '" + name + "'");
          },
          py::arg("obj"), py::arg("prop") = py::none());
        // mpl plt.xkcd(scale, length, randomness) — context manager
        // applying the xkcd style for the `with` block.
    m.def("xkcd",
          [](float scale, float length, float randomness) {
              // mpl plt.xkcd: rc_context with the xkcd style plus
              // path.sketch = (scale, length, randomness).
              auto ctx = plot::style::context("xkcd");
              auto& p = plot::rc::params();
              p.sketchScale = scale;
              p.sketchLength = length;
              p.sketchRandomness = randomness;
              return std::make_shared<PyStyleContext>(std::move(ctx));
          },
          py::arg("scale") = 1.0f, py::arg("length") = 100.0f,
          py::arg("randomness") = 2.0f);
}

inline void pyplot_006(py::class_<PyRcParams, std::shared_ptr<PyRcParams>>& cls_pyplot_1) {
    cls_pyplot_1.def("__setitem__", &PyRcParams::set);
    cls_pyplot_1.def("__getitem__", &PyRcParams::get);
    cls_pyplot_1.def("__contains__", &PyRcParams::contains);
    cls_pyplot_1.def("keys", &PyRcParams::keys);
}

} // namespace vpbind

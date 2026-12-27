// text_artists bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void text_artists_003(py::class_<PyAnnotation>& cls_text_artists_3, py::module_& m) {
    cls_text_artists_3.def("get_text",
             [](const PyAnnotation& a) { return a.an->text; });
    cls_text_artists_3.def("set_text",
             [](PyAnnotation& a, const std::string& s) {
                 a.an->text = s; a.touch();
             });
    cls_text_artists_3.def("get_color",
             [](const PyAnnotation& a) { return colorToPy(a.an->color); });
    cls_text_artists_3.def("set_color",
             [](PyAnnotation& a, const py::object& c) {
                 a.an->color = parseColor(c); a.touch();
             });
    cls_text_artists_3.def("get_fontsize",
             [](const PyAnnotation& a) { return a.an->fontSize; });
    cls_text_artists_3.def("set_fontsize",
             [](PyAnnotation& a, const py::object& s) {
                 float sz = normSize(s);
                 a.an->font.size = sz; a.an->fontSize = sz;
                 a.touch();
             });
    cls_text_artists_3.def("get_fontfamily",
             [](const PyAnnotation& a) {
                 return std::vector<std::string>{a.an->font.family};
             });
    cls_text_artists_3.def("get_fontstyle",
             [](const PyAnnotation& a) { return a.an->font.style; });
    cls_text_artists_3.def("get_fontweight",
             [](const PyAnnotation& a) { return a.an->font.weight; });
    cls_text_artists_3.def("get_fontvariant",
             [](const PyAnnotation& a) { return a.an->font.variant; });
    cls_text_artists_3.def("get_fontstretch",
             [](const PyAnnotation& a) { return a.an->font.stretch; });
    cls_text_artists_3.def("set_fontproperties",
             [](PyAnnotation& a, const py::object& fp) {
                 applyFontPropertiesArg(a.an->font, fp);
                 a.an->fontSize = a.an->font.size;
                 a.touch();
             },
             py::arg("fontproperties"));
    cls_text_artists_3.def("get_fontproperties",
             [](const PyAnnotation& a) {
                 auto p = std::make_unique<PyFontProps>();
                 p->family = {a.an->font.family};
                 p->style = a.an->font.style;
                 p->variant = a.an->font.variant;
                 p->weight = py::str(a.an->font.weight);
                 p->stretch = py::str(a.an->font.stretch);
                 p->size = a.an->font.size;
                 p->file = a.an->font.file;
                 return p;
             });
    cls_text_artists_3.def("set_fontfamily",
             [](PyAnnotation& a, const py::object& f) {
                 if (py::isinstance<py::str>(f))
                     a.an->font.family = f.cast<std::string>();
                 else {
                     auto seq = f.cast<std::vector<std::string>>();
                     if (!seq.empty()) a.an->font.family = seq.front();
                 }
                 a.touch();
             },
             py::arg("fontfamily"));
    cls_text_artists_3.def("set_fontstyle",
             [](PyAnnotation& a, const std::string& s) {
                 a.an->font.style = s; a.touch();
             });
    cls_text_artists_3.def("set_fontweight",
             [](PyAnnotation& a, const py::object& w) {
                 if (py::isinstance<py::str>(w))
                     a.an->font.weight = w.cast<std::string>();
                 else
                     a.an->font.weight =
                         w.cast<int>() >= 600 ? "bold" : "normal";
                 a.touch();
             });
    cls_text_artists_3.def("get_usetex",
             [](const PyAnnotation& a) { return a.an->usetex; });
    cls_text_artists_3.def("set_usetex",
             [](PyAnnotation& a, const py::object& v) {
                 a.an->usetex = !v.is_none() && v.cast<bool>();
                 a.touch();
             });
    cls_text_artists_3.def("get_wrap",
             [](const PyAnnotation& a) { return a.an->wrap; });
    cls_text_artists_3.def("set_wrap",
             [](PyAnnotation& a, bool v) { a.an->wrap = v; a.touch(); });
    cls_text_artists_3.def("get_rotation_mode",
             [](const PyAnnotation& a) { return a.an->rotationMode; });
    cls_text_artists_3.def("set_rotation_mode",
             [](PyAnnotation& a, const py::object& m) {
                 a.an->rotationMode =
                     m.is_none() ? "default" : m.cast<std::string>();
                 a.touch();
             });
    cls_text_artists_3.def("get_linespacing",
             [](const PyAnnotation& a) { return a.an->lineSpacing; });
    cls_text_artists_3.def("set_linespacing",
             [](PyAnnotation& a, float s) {
                 a.an->lineSpacing = s; a.touch();
             });
    cls_text_artists_3.def("set_backgroundcolor",
             [](PyAnnotation& a, const py::object& c) {
                 a.an->backgroundColor = parseColor(c);
                 a.touch();
             });
    cls_text_artists_3.def("get_visible",
             [](const PyAnnotation& a) { return !a.an->detached; });
    cls_text_artists_3.def("set_visible",
             [](PyAnnotation& a, bool v) {
                 a.an->detached = !v; a.touch();
             });
        // mpl Annotation.xyann / xy / annocoords introspection.
    cls_text_artists_3.def_property_readonly("xyann",
             [](const PyAnnotation& a) {
                 return std::pair{a.an->xyText[0], a.an->xyText[1]};
             });
    cls_text_artists_3.def_property_readonly("xy",
             [](const PyAnnotation& a) {
                 return std::pair{a.an->xy[0], a.an->xy[1]};
             });
    cls_text_artists_3.def("remove",
             [](PyAnnotation& a) {
                 a.an->detached = true; a.touch();
             });
}

inline void text_artists_004(py::class_<PyQuiver>& cls_text_artists_4) {
    cls_text_artists_4.def("set_visible",
             [](PyQuiver& q, bool v) {
                 q.quiver->visible = v; q.quiver->touch();
             });
    cls_text_artists_4.def("get_visible",
             [](const PyQuiver& q) { return q.quiver->visible; });
    cls_text_artists_4.def("set_zorder",
             [](PyQuiver& q, float z) {
                 q.quiver->zorder = z; q.quiver->touch();
             });
    cls_text_artists_4.def("get_zorder",
             [](const PyQuiver& q) { return q.quiver->zorder; });
    cls_text_artists_4.def("remove", [](PyQuiver& q) {
                 if (auto o = detachArtist(*q.owner, q.quiver))
                     q.owned = std::move(o);
             });
        // mpl Quiver config accessors (matplotlib.quiver.Quiver).
    cls_text_artists_4.def("set_UVEC",
             [](PyQuiver& q, const py::object& u, const py::object& v) {
                 auto [uv, ud] = flat2d(u);
                 auto [vv, vd] = flat2d(v);
                 if (ud != vd)
                     throw std::invalid_argument("u and v shapes differ");
                 q.quiver->setUV(std::move(uv), std::move(vv));
                 q.props_["_uvec"] = py::make_tuple(u, v);
             },
             py::arg("U"), py::arg("V"));
    cls_text_artists_4.def("get_UVEC",
             [](const PyQuiver& q) -> py::object {
                 if (q.props_.contains("_uvec"))
                     return q.props_["_uvec"];
                 return py::none();
             });
    cls_text_artists_4.def("get_color",
             [](const PyQuiver& q) {
                 return colorToPy(q.quiver->config().color);
             });
    cls_text_artists_4.def("set_color",
             [](PyQuiver& q, const py::object& c) {
                 q.quiver->mutableConfig().color = parseColor(c);
                 q.quiver->touch();
             },
             py::arg("color"));
    cls_text_artists_4.def("get_linewidth",
             [](const PyQuiver& q) {
                 return q.quiver->config().lineWidth;
             });
    cls_text_artists_4.def("set_linewidth",
             [](PyQuiver& q, float w) {
                 q.quiver->mutableConfig().lineWidth = w;
                 q.quiver->touch();
             },
             py::arg("w"));
    cls_text_artists_4.def("get_label",
             [](const PyQuiver& q) { return q.quiver->config().label; });
    cls_text_artists_4.def("set_label",
             [](PyQuiver& q, const std::string& l) {
                 q.quiver->mutableConfig().label = l;
                 q.quiver->touch();
             },
             py::arg("s"));
    cls_text_artists_4.def_property("scale",
                      [](const PyQuiver& q) {
                          return q.quiver->config().scale;
                      },
                      [](PyQuiver& q, float v) {
                          q.quiver->mutableConfig().scale = v;
                          q.quiver->touch();
                      });
    cls_text_artists_4.def_property("width",
                      [](const PyQuiver& q) {
                          return q.quiver->config().width;
                      },
                      [](PyQuiver& q, float v) {
                          q.quiver->mutableConfig().width = v;
                          q.quiver->touch();
                      });
    cls_text_artists_4.def_property("headwidth",
                      [](const PyQuiver& q) {
                          return q.quiver->config().headwidth;
                      },
                      [](PyQuiver& q, float v) {
                          q.quiver->mutableConfig().headwidth = v;
                          q.quiver->touch();
                      });
    cls_text_artists_4.def_property("headlength",
                      [](const PyQuiver& q) {
                          return q.quiver->config().headlength;
                      },
                      [](PyQuiver& q, float v) {
                          q.quiver->mutableConfig().headlength = v;
                          q.quiver->touch();
                      });
    cls_text_artists_4.def_property("headaxislength",
                      [](const PyQuiver& q) {
                          return q.quiver->config().headaxislength;
                      },
                      [](PyQuiver& q, float v) {
                          q.quiver->mutableConfig().headaxislength = v;
                          q.quiver->touch();
                      });
    cls_text_artists_4.def_property("pivot",
                      [](const PyQuiver& q) {
                          switch (q.quiver->config().pivot) {
                          case plot::QuiverConfig::Pivot::Middle:
                              return "middle";
                          case plot::QuiverConfig::Pivot::Tip:
                              return "tip";
                          default: return "tail";
                          }
                      },
                      [](PyQuiver& q, const std::string& p) {
                          auto& pv = q.quiver->mutableConfig().pivot;
                          if (p == "middle" || p == "mid")
                              pv = plot::QuiverConfig::Pivot::Middle;
                          else if (p == "tip" || p == "top")
                              pv = plot::QuiverConfig::Pivot::Tip;
                          else if (p == "tail" || p == "bottom")
                              pv = plot::QuiverConfig::Pivot::Tail;
                          else
                              throw py::value_error(std::format(
                                  "unknown pivot '{}'", p));
                          q.quiver->touch();
                      });
}

inline void text_artists_005(py::class_<PyQuiverKey>& cls_text_artists_5) {
    cls_text_artists_5.def_property_readonly("Q",
                               [](const PyQuiverKey& k) {
                                   const auto* r = k.key->ref();
                                   return py::cast(
                                       PyQuiver{k.owner, k.ax,
                                           const_cast<plot::QuiverPlot*>(
                                               r)});
                               });
    cls_text_artists_5.def_property_readonly("X",
                               [](const PyQuiverKey& k) {
                                   return k.key->anchorX();
                               });
    cls_text_artists_5.def_property_readonly("Y",
                               [](const PyQuiverKey& k) {
                                   return k.key->anchorY();
                               });
    cls_text_artists_5.def_property_readonly("U",
                               [](const PyQuiverKey& k) {
                                   return k.key->keyU();
                               });
    cls_text_artists_5.def_property("label",
                      [](const PyQuiverKey& k) {
                          return k.key->config().label;
                      },
                      [](PyQuiverKey& k, const std::string& l) {
                          k.key->config().label = l;
                          k.key->touch();
                      });
    cls_text_artists_5.def_property("angle",
                      [](const PyQuiverKey& k) {
                          return k.key->config().angleDeg;
                      },
                      [](PyQuiverKey& k, float a) {
                          k.key->config().angleDeg = a;
                          k.key->touch();
                      });
    cls_text_artists_5.def_property("labelpos",
                      [](const PyQuiverKey& k) {
                          switch (k.key->config().labelPos) {
                          case plot::QuiverKeyPlot::LabelPos::S:
                              return "S";
                          case plot::QuiverKeyPlot::LabelPos::E:
                              return "E";
                          case plot::QuiverKeyPlot::LabelPos::W:
                              return "W";
                          default: return "N";
                          }
                      },
                      [](PyQuiverKey& k, const std::string& p) {
                          auto& lp = k.key->config().labelPos;
                          if (p == "S") lp = plot::QuiverKeyPlot::LabelPos::S;
                          else if (p == "E")
                              lp = plot::QuiverKeyPlot::LabelPos::E;
                          else if (p == "W")
                              lp = plot::QuiverKeyPlot::LabelPos::W;
                          else lp = plot::QuiverKeyPlot::LabelPos::N;
                          k.key->touch();
                      });
    cls_text_artists_5.def_property("labelsep",
                      [](const PyQuiverKey& k) {
                          return k.key->config().labelSepPx;
                      },
                      [](PyQuiverKey& k, float s) {
                          k.key->config().labelSepPx = s;
                          k.key->touch();
                      });
    cls_text_artists_5.def("set_color",
             [](PyQuiverKey& k, const py::object& c) {
                 k.key->config().color = parseColor(c);
                 k.key->touch();
             },
             py::arg("color"));
    cls_text_artists_5.def("get_color",
             [](const PyQuiverKey& k) -> py::object {
                 const auto c = k.key->config().color;
                 if (c.a <= 0) return py::none();
                 return colorToPy(c);
             });
    cls_text_artists_5.def("set_labelcolor",
             [](PyQuiverKey& k, const py::object& c) {
                 k.key->config().labelColor = parseColor(c);
                 k.key->touch();
             },
             py::arg("color"));
    cls_text_artists_5.def("set_visible",
             [](PyQuiverKey& k, bool v) {
                 k.key->visible = v; k.key->touch();
             });
    cls_text_artists_5.def("get_visible",
             [](const PyQuiverKey& k) { return k.key->visible; });
    cls_text_artists_5.def("remove", [](PyQuiverKey& k) {
                 if (auto o = detachArtist(*k.owner, k.key))
                     k.owned = std::move(o);
             });
}

} // namespace vpbind

// offsetbox bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void offsetbox_001(py::class_<PyTextArea>& cls_offsetbox_1) {
    cls_offsetbox_1.def(py::init([](const std::string& s,
                         const py::object& textprops,
                         bool multilinebaseline) {
                 (void)multilinebaseline;
                 PyTextArea t;
                 t.s = s;
                 if (!textprops.is_none())
                     applyFontPropertiesArg(t.font, textprops);
                 return t;
             }),
             py::arg("s"), py::arg("textprops") = py::none(),
             py::arg("multilinebaseline") = false);
    cls_offsetbox_1.def("get_text",
             [](const PyTextArea& t) { return t.s; });
    cls_offsetbox_1.def("set_text",
             [](PyTextArea& t, const std::string& s) { t.s = s; });
    cls_offsetbox_1.def("get_fontsize",
             [](const PyTextArea& t) { return t.font.size; });
    cls_offsetbox_1.def("set_fontsize",
             [](PyTextArea& t, float s) { t.font.size = s; });
}

inline void offsetbox_002(py::class_<PyDrawingArea>& cls_offsetbox_2) {
    cls_offsetbox_2.def(py::init([](float w, float h, float xd, float yd,
                         bool clip) {
                 return PyDrawingArea{w, h, xd, yd, clip, {}};
             }),
             py::arg("width"), py::arg("height"),
             py::arg("xdescent") = 0.0f, py::arg("ydescent") = 0.0f,
             py::arg("clip") = false);
}

inline void offsetbox_003(py::class_<PyPacker, std::shared_ptr<PyPacker>>& cls_offsetbox_3) {
    cls_offsetbox_3.def_readonly("children", &PyPacker::children);
    cls_offsetbox_3.def("get_children",
             [](const PyPacker& p) { return p.children; });
}

inline void offsetbox_004(py::class_<PyHPacker, PyPacker,
                   std::shared_ptr<PyHPacker>>& cls_offsetbox_4, auto&& packerInit) {
    cls_offsetbox_4.def(py::init([packerInit](float pad, float sep,
                                   const py::object& width,
                                   const py::object& height,
                                   const std::string& align,
                                   const std::string& mode,
                                   const py::object& children) {
                 PyHPacker p;
                 *static_cast<PyPacker*>(&p) = packerInit(false)(
                     pad, sep, width, height, align, mode,
                     children);
                 return p;
             }),
             py::arg("pad") = 0.0f, py::arg("sep") = 0.0f,
             py::arg("width") = py::none(),
             py::arg("height") = py::none(),
             py::arg("align") = "baseline",
             py::arg("mode") = "fixed",
             py::arg("children") = py::none());
}

inline void offsetbox_005(py::class_<PyVPacker, PyPacker,
                   std::shared_ptr<PyVPacker>>& cls_offsetbox_5, auto&& packerInit) {
    cls_offsetbox_5.def(py::init([packerInit](float pad, float sep,
                                   const py::object& width,
                                   const py::object& height,
                                   const std::string& align,
                                   const std::string& mode,
                                   const py::object& children) {
                 PyVPacker p;
                 *static_cast<PyPacker*>(&p) = packerInit(true)(
                     pad, sep, width, height, align, mode,
                     children);
                 return p;
             }),
             py::arg("pad") = 0.0f, py::arg("sep") = 0.0f,
             py::arg("width") = py::none(),
             py::arg("height") = py::none(),
             py::arg("align") = "baseline",
             py::arg("mode") = "fixed",
             py::arg("children") = py::none());
}

inline void offsetbox_006(py::class_<PyAnchoredOffsetbox>& cls_offsetbox_6) {
    cls_offsetbox_6.def(py::init([](const py::object& loc, float pad,
                         float borderpad, const py::object& child,
                         const py::object& prop, bool frameon,
                         const py::object& bboxToAnchor,
                         const py::object& bboxTransform) {
                 (void)bboxTransform;
                 PyAnchoredOffsetbox b;
                 b.loc = py::isinstance<py::int_>(loc)
                             ? std::to_string(loc.cast<int>())
                             : loc.cast<std::string>();
                 b.pad = pad; b.borderpad = borderpad;
                 b.frameon = frameon;
                 b.child = child;
                 if (py::isinstance<PyBbox>(bboxToAnchor)) {
                     b.bboxToAnchor = bboxToAnchor.cast<PyBbox>();
                     b.hasBboxToAnchor = true;
                 }
                 // mpl prop= cascades to TextArea children.
                 if (!prop.is_none() &&
                     py::isinstance<PyTextArea>(child))
                     applyFontPropertiesArg(
                         child.cast<PyTextArea&>().font, prop);
                 return b;
             }),
             py::arg("loc"), py::arg("pad") = 0.4f,
             py::arg("borderpad") = 0.5f,
             py::arg("child") = py::none(),
             py::arg("prop") = py::none(), py::arg("frameon") = true,
             py::arg("bbox_to_anchor") = py::none(),
             py::arg("bbox_transform") = py::none());
    cls_offsetbox_6.def("set_child",
             [](PyAnchoredOffsetbox& b, const py::object& child) {
                 b.child = child;
                 if (auto* at = anchoredTextSlot(b))
                     at->text = flattenOffsetbox(child);
                 if (auto* at = anchoredTextSlot(b))
                     if (auto f = offsetboxFont(child))
                         at->font = *f;
             },
             py::arg("child"));
    cls_offsetbox_6.def("get_child",
             [](const PyAnchoredOffsetbox& b) { return b.child; });
    cls_offsetbox_6.def("get_children",
             [](const PyAnchoredOffsetbox& b) {
                 py::list out;
                 out.append(b.child);
                 return out;
             });
    cls_offsetbox_6.def("set_frame_on",
             [](PyAnchoredOffsetbox& b, bool on) {
                 b.frameon = on;
                 if (auto* at = anchoredTextSlot(b))
                     at->frameon = on;
             },
             py::arg("b"));
    cls_offsetbox_6.def("get_frame_on",
             [](const PyAnchoredOffsetbox& b) { return b.frameon; });
    cls_offsetbox_6.def("set_bbox_to_anchor",
             [](PyAnchoredOffsetbox& b, const py::object& anchor,
                const py::object& transform) {
                 (void)transform;
                 if (py::isinstance<PyBbox>(anchor)) {
                     b.bboxToAnchor = anchor.cast<PyBbox>();
                     b.hasBboxToAnchor = true;
                 }
             },
             py::arg("anchor"), py::arg("transform") = py::none());
    cls_offsetbox_6.def("get_bbox_to_anchor",
             [](const PyAnchoredOffsetbox& b) {
                 return b.bboxToAnchor;
             });
    cls_offsetbox_6.def("get_visible",
             [](const PyAnchoredOffsetbox& b) {
                 auto* at = anchoredTextSlot(b);
                 return at ? !at->detached : true;
             });
    cls_offsetbox_6.def("set_visible",
             [](PyAnchoredOffsetbox& b, bool v) {
                 if (auto* at = anchoredTextSlot(b))
                     at->detached = !v;
             },
             py::arg("b"));
    cls_offsetbox_6.def("remove", [](PyAnchoredOffsetbox& b) {
            if (auto* at = anchoredTextSlot(b))
                at->detached = true;
            b.ax = nullptr; b.atIndex = SIZE_MAX; b.owner.reset();
        });
}

inline void offsetbox_007(py::class_<PyAnchoredText>& cls_offsetbox_7) {
    cls_offsetbox_7.def(py::init([](const std::string& s, const py::object& loc,
                         float pad, float borderpad,
                         const py::object& prop, bool frameon,
                         const py::kwargs&) {
                 PyAnchoredText t;
                 t.loc = py::isinstance<py::int_>(loc)
                             ? std::to_string(loc.cast<int>())
                             : loc.cast<std::string>();
                 t.pad = pad; t.borderpad = borderpad;
                 t.frameon = frameon;
                 PyTextArea ta;
                 ta.s = s;
                 if (!prop.is_none())
                     applyFontPropertiesArg(ta.font, prop);
                 t.txt = py::cast(ta);
                 return t;
             }),
             py::arg("s"), py::arg("loc"), py::arg("pad") = 0.4f,
             py::arg("borderpad") = 0.5f,
             py::arg("prop") = py::none(),
             py::arg("frameon") = true);
    cls_offsetbox_7.def_readonly("txt", &PyAnchoredText::txt);
    cls_offsetbox_7.def("get_children",
             [](const PyAnchoredText& t) {
                 py::list out;
                 out.append(t.txt);
                 return out;
             });
    cls_offsetbox_7.def("set_frame_on",
             [](PyAnchoredText& t, bool on) {
                 t.frameon = on;
                 if (auto* at = t.at()) at->frameon = on;
             },
             py::arg("b"));
    cls_offsetbox_7.def("get_frame_on",
             [](const PyAnchoredText& t) { return t.frameon; });
    cls_offsetbox_7.def("get_visible",
             [](const PyAnchoredText& t) {
                 auto* at = t.at();
                 return at ? !at->detached : true;
             });
    cls_offsetbox_7.def("set_visible",
             [](PyAnchoredText& t, bool v) {
                 if (auto* at = t.at()) at->detached = !v;
             },
             py::arg("b"));
    cls_offsetbox_7.def("remove", [](PyAnchoredText& t) {
            if (auto* at = t.at()) at->detached = true;
            t.ax = nullptr; t.index = SIZE_MAX; t.owner.reset();
        });
}

inline void offsetbox_008(py::class_<PyAnchoredSizeBar>& cls_offsetbox_8) {
    cls_offsetbox_8.def(py::init([](const py::object& transform, float size,
                         const std::string& label,
                         const py::object& loc, float pad,
                         float borderpad, float sep, bool frameon,
                         float sizeVertical,
                         const py::object& color, bool labelTop,
                         const py::object& fontproperties,
                         const py::object& fillBar) {
                 (void)transform;
                 PyAnchoredSizeBar h;
                 h.pending.size = size;
                 h.pending.label = label;
                 h.pending.loc = py::isinstance<py::int_>(loc)
                                     ? std::to_string(loc.cast<int>())
                                     : loc.cast<std::string>();
                 h.pending.pad = pad;
                 h.pending.borderpad = borderpad;
                 h.pending.sep = sep;
                 h.pending.frameon = frameon;
                 h.pending.sizeVertical = sizeVertical;
                 h.pending.labelTop = labelTop;
                 if (!color.is_none())
                     h.pending.color = parseColor(color);
                 if (!fillBar.is_none())
                     h.pending.fillBar = fillBar.cast<bool>();
                 plot::FontProperties fp{.size = h.pending.fontSize};
                 if (!fontproperties.is_none())
                     applyFontPropertiesArg(fp, fontproperties);
                 h.pending.fontSize = fp.size;
                 PyDrawingArea da;
                 da.width = size;
                 da.height = sizeVertical > 0 ? sizeVertical : 1;
                 PyTextArea ta;
                 ta.s = label;
                 ta.font = fp;
                 h.children.append(py::cast(da));
                 h.children.append(py::cast(ta));
                 return h;
             }),
             py::arg("transform"), py::arg("size"),
             py::arg("label"), py::arg("loc"),
             py::arg("pad") = 0.1f, py::arg("borderpad") = 0.1f,
             py::arg("sep") = 2.0f, py::arg("frameon") = true,
             py::arg("size_vertical") = 0.0f,
             py::arg("color") = py::str("black"),
             py::arg("label_top") = false,
             py::arg("fontproperties") = py::none(),
             py::arg("fill_bar") = py::none());
    cls_offsetbox_8.def_readonly("children", &PyAnchoredSizeBar::children);
    cls_offsetbox_8.def("get_children",
             [](const PyAnchoredSizeBar& h) { return h.children; });
    cls_offsetbox_8.def("set_frame_on",
             [](PyAnchoredSizeBar& h, bool on) {
                 if (auto* sb = h.sb()) sb->frameon = on;
             },
             py::arg("b"));
    cls_offsetbox_8.def("get_visible",
             [](const PyAnchoredSizeBar& h) {
                 auto* sb = h.sb();
                 return sb ? !sb->detached : true;
             });
    cls_offsetbox_8.def("set_visible",
             [](PyAnchoredSizeBar& h, bool v) {
                 if (auto* sb = h.sb()) sb->detached = !v;
             },
             py::arg("b"));
    cls_offsetbox_8.def("remove", [](PyAnchoredSizeBar& h) {
            if (auto* sb = h.sb()) sb->detached = true;
            h.ax = nullptr; h.index = SIZE_MAX; h.owner.reset();
        });
}

inline void offsetbox_009(py::module_& m) {
    auto ob = m.def_submodule("offsetbox");
    auto cls_offsetbox_1 = py::class_<PyTextArea>(ob, "TextArea");
    offsetbox_001(cls_offsetbox_1);
    auto cls_offsetbox_2 = py::class_<PyDrawingArea>(ob, "DrawingArea");
    offsetbox_002(cls_offsetbox_2);
    auto cls_offsetbox_3 = py::class_<PyPacker, std::shared_ptr<PyPacker>>(ob, "PackerBase");
    offsetbox_003(cls_offsetbox_3);
    // mpl PackerBase(pad=0, sep=0, width=None, height=None,
    //                align="baseline", mode="fixed", children=None)
    auto packerInit = [](bool vertical) {
        return [vertical](float pad, float sep,
                          const py::object& width,
                          const py::object& height,
                          const std::string& align,
                          const std::string& mode,
                          const py::object& children) {
            PyPacker p;
            if (!children.is_none())
                p.children = children.cast<py::list>();
            p.pad = pad; p.sep = sep;
            if (!width.is_none()) p.width = width.cast<float>();
            if (!height.is_none()) p.height = height.cast<float>();
            p.align = align; p.mode = mode;
            p.vertical = vertical;
            return p;
        };
    };
    auto cls_offsetbox_4 = py::class_<PyHPacker, PyPacker,
               std::shared_ptr<PyHPacker>>(ob, "HPacker");
    offsetbox_004(cls_offsetbox_4, packerInit);
    auto cls_offsetbox_5 = py::class_<PyVPacker, PyPacker,
               std::shared_ptr<PyVPacker>>(ob, "VPacker");
    offsetbox_005(cls_offsetbox_5, packerInit);
    auto cls_offsetbox_6 = py::class_<PyAnchoredOffsetbox>(ob, "AnchoredOffsetbox");
    // mpl AnchoredOffsetbox(loc, pad, borderpad, child, prop,
    //                       frameon, bbox_to_anchor, bbox_transform)
    offsetbox_006(cls_offsetbox_6);
    auto cls_offsetbox_7 = py::class_<PyAnchoredText>(ob, "AnchoredText");
    // mpl AnchoredText(s, loc, pad=0.4, borderpad=0.5, prop=None)
    offsetbox_007(cls_offsetbox_7);
    auto cls_offsetbox_8 = py::class_<PyAnchoredSizeBar>(ob, "AnchoredSizeBar");
    // mpl_toolkits.axes_grid1.AnchoredSizeBar — bound under
    // offsetbox (the discoverable mpl surface).
    offsetbox_008(cls_offsetbox_8);
    // mpl OffsetBox base alias.
    ob.attr("OffsetBox") = ob.attr("AnchoredOffsetbox");
}

} // namespace vpbind

// patches_mod bindings — generated part 03
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void patches_mod_029(py::module_& m, auto&& patches) {
    // mpl ConnectionStyle — Arc3/Angle3/Angle/Arc/Bar.
    {
        py::class_<PyConnectionStyle> cs(patches, "ConnectionStyle");
        // mpl ConnectionStyle('arc3', rad=...) — factory on the
        // stylename via _style_list.
        cs.def(py::init([](const std::string& stylename,
                           const py::kwargs& kw) {
            static const std::set<std::string> valid = {
                "arc3", "angle3", "angle", "arc", "bar"};
            if (!valid.contains(stylename))
                throw py::value_error(
                    "Unknown connectionstyle: " + stylename);
            PyConnectionStyle s; s.name = stylename;
            if (kw) s.params = kw;
            return s;
        }), py::arg("stylename"));
        auto mk = [&](auto* tag, const char* name) {
            using T = std::remove_pointer_t<decltype(tag)>;
            py::class_<T, PyConnectionStyle> sub(
                m, ("_ConnectionStyle" + std::string(name)).c_str());
            sub.def(py::init([name](const py::kwargs& kw) {
                    T s; s.name = name;
                    if (kw) s.params = kw;
                    return s;
                }));
            return sub;
        };
        cs.attr("Arc3")   = mk((PyConnectionStyleT<0>*)nullptr, "Arc3");
        cs.attr("Angle3") = mk((PyConnectionStyleT<1>*)nullptr, "Angle3");
        cs.attr("Angle")  = mk((PyConnectionStyleT<2>*)nullptr, "Angle");
        cs.attr("Arc")    = mk((PyConnectionStyleT<3>*)nullptr, "Arc");
        cs.attr("Bar")    = mk((PyConnectionStyleT<4>*)nullptr, "Bar");
    }
}

inline void patches_mod_030(py::enum_<plot::CapStyle>& cls_patches_mod_2) {
    cls_patches_mod_2.value("butt", plot::CapStyle::Butt);
    cls_patches_mod_2.value("projecting", plot::CapStyle::Projecting);
    cls_patches_mod_2.value("round", plot::CapStyle::Round);
}

inline void patches_mod_031(py::enum_<plot::JoinStyle>& cls_patches_mod_3) {
    cls_patches_mod_3.value("miter", plot::JoinStyle::Miter);
    cls_patches_mod_3.value("round", plot::JoinStyle::Round);
    cls_patches_mod_3.value("bevel", plot::JoinStyle::Bevel);
}

} // namespace vpbind

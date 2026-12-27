// patches_mod bindings — module registration (generated)
#include "../common.hpp"
#include "patches_mod_01.hpp"
#include "patches_mod_02.hpp"
#include "patches_mod_03.hpp"

namespace vpbind {

void register_patches_mod(py::module_& m) {
    auto cls_patches_mod_1 = py::class_<plot::Cycler>(m, "Cycler");
    // mpl cycler.Cycler — buildable via vp.cycler(...) or
    // vp.cycler('color', [...]); supports + (concat) and * (outer product).
    patches_mod_001(cls_patches_mod_1);
    patches_mod_002(m);
    // mpl matplotlib.patches submodule.
    auto patches = m.def_submodule("patches");
    patches_mod_003(patches);
    patches_mod_004(patches);
    patches_mod_005(patches);
    patches_mod_006(patches);
    patches_mod_007(patches);
    patches_mod_008(patches);
    patches_mod_009(patches);
    patches_mod_010(patches);
    patches_mod_011(patches);
    // ── mpl patch classes beyond the basic shapes ──
    patches.attr("Patch") = m.attr("Patch");
    patches.attr("Path") = m.attr("Path");
    patches.attr("Affine2D") = m.attr("transforms").attr("Affine2D");
    patches.attr("transforms") = m.attr("transforms");
    patches_mod_012(patches);
    patches_mod_013(patches);
    patches_mod_014(patches);
    patches_mod_015(patches);
    patches_mod_016(patches);
    patches_mod_017(patches);
    patches_mod_018(patches);
    patches_mod_019(patches);
    patches_mod_020(patches);
    patches_mod_021(patches);
    patches_mod_022(patches);
    patches_mod_023(patches);
    patches_mod_024(patches);
    patches_mod_025(patches);
    patches_mod_026(patches);
    auto nonIntersect =
        py::register_exception<PyNonIntersectingPath>(patches,
                                                      "NonIntersectingPathException");
    patches_mod_027(m, patches);
    patches_mod_028(m, patches);
    patches_mod_029(m, patches);
    auto cls_patches_mod_2 = py::enum_<plot::CapStyle>(patches, "CapStyle");
    // mpl CapStyle/JoinStyle enums.
    patches_mod_030(cls_patches_mod_2);
    auto cls_patches_mod_3 = py::enum_<plot::JoinStyle>(patches, "JoinStyle");
    patches_mod_031(cls_patches_mod_3);
}

} // namespace vpbind

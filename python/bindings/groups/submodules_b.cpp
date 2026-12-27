// submodules_b bindings — module registration (generated)
#include "../common.hpp"
#include "submodules_b_01.hpp"
#include "submodules_b_02.hpp"

namespace vpbind {

void register_submodules_b(py::module_& m) {
    // plt.style submodule: use / available / context
    // ── vp.font_manager (matplotlib.font_manager) ──
    auto fmMod = m.def_submodule("font_manager");
    submodules_b_007(fmMod, m);
    // ── vp.image (matplotlib.image) ──
    auto imageMod = m.def_submodule("image");
    submodules_b_008(imageMod, m);
    auto styleMod = m.def_submodule("style");
    submodules_b_009(styleMod);
    // mpl gridspec submodule — GridSpec/SubplotSpec are bound on `m`;
    // re-export them plus GridSpecFromSubplotSpec.
    auto gsMod = m.def_submodule("gridspec");
    gsMod.attr("GridSpec") = m.attr("GridSpec");
    gsMod.attr("SubplotSpec") = m.attr("SubplotSpec");
    gsMod.attr("GridSpecBase") = m.attr("GridSpec");
    submodules_b_010(gsMod);
}

} // namespace vpbind

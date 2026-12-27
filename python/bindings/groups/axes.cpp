// axes bindings — module registration (generated)
#include "../common.hpp"
#include "axes_01.hpp"
#include "axes_02.hpp"
#include "axes_03.hpp"
#include "axes_04.hpp"
#include "axes_05.hpp"
#include "axes_06.hpp"
#include "axes_07.hpp"
#include "axes_08.hpp"
#include "axes_09.hpp"
#include "axes_10.hpp"
#include "axes_11.hpp"
#include "axes_12.hpp"
#include "axes_13.hpp"
#include "axes_14.hpp"
#include "axes_15.hpp"
#include "axes_16.hpp"
#include "axes_17.hpp"

namespace vpbind {

void register_axes(py::module_& m) {
    auto cls_axes_1 = py::class_<PyAxes>(m, "Axes");
    // mpl gca()/subplot() return the identical Axes object — expose
    // pointer-identity equality and hashing so `is`-like checks work.
    axes_001(cls_axes_1);
    axes_002(cls_axes_1);
    axes_003(cls_axes_1);
    axes_004(cls_axes_1);
    axes_005(cls_axes_1, m);
    axes_006(cls_axes_1, m);
    axes_007(cls_axes_1);
    axes_008(cls_axes_1);
    axes_009(cls_axes_1);
    axes_010(cls_axes_1);
    axes_011(cls_axes_1);
    axes_012(cls_axes_1);
    axes_013(cls_axes_1);
    axes_014(cls_axes_1);
    axes_015(cls_axes_1);
    axes_016(cls_axes_1);
    // vp.FuncAnimation — compat alias for vp.animation.FuncAnimation
    // (the canonical class lives in the animation submodule).
    m.attr("FuncAnimation") = m.attr("animation").attr("FuncAnimation");
    axes_033(m);
    auto cls_axes_8 = py::class_<plot::LegendStyle>(m, "LegendStyle");
    axes_034(cls_axes_8);
}

} // namespace vpbind

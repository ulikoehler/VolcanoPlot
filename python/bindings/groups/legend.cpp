// legend bindings — module registration (generated)
#include "../common.hpp"
#include "legend_01.hpp"
#include "legend_02.hpp"
#include "legend_03.hpp"

namespace vpbind {

void register_legend(py::module_& m) {
    auto cls_legend_1 = py::class_<PyLegendText>(m, "LegendText");
    legend_001(cls_legend_1);
    auto cls_legend_2 = py::class_<PyLegend>(m, "Legend");
    legend_002(cls_legend_2, m);
    legend_003(m);
    auto cls_legend_3 = py::class_<PyLegendFrame>(m, "LegendFrame");
    // mpl Legend.legendPatch — frame artist with the legend's box
    // styling; mpl FancyBboxPatch surface.
    legend_004(cls_legend_3);
    legend_015(m);
}

} // namespace vpbind

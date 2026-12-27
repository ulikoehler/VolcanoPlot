// axis bindings — module registration (generated)
#include "../common.hpp"
#include "axis_01.hpp"
#include "axis_02.hpp"

namespace vpbind {

void register_axis(py::module_& m) {
    auto cls_axis_1 = py::class_<PyAxis>(m, "Axis");
    // mpl Axis.units — the unit object of the last unit-typed
    // data (e.g. category.UnitData for categorical axes), or None.
    // mpl ax.xaxis / ax.yaxis proxy.
    axis_001(cls_axis_1);
    axis_002(cls_axis_1);
    auto cls_axis_2 = py::class_<PyXAxis, PyAxis>(m, "XAxis");
    // mpl matplotlib.axis subclasses — typed views of the same proxy
    // (XAxis.get_major_ticks returns XTicks, etc.).
    axis_003(cls_axis_2);
    auto cls_axis_3 = py::class_<PyYAxis, PyAxis>(m, "YAxis");
    axis_004(cls_axis_3);
    auto cls_axis_4 = py::class_<PyXTick, PyTick>(m, "XTick");
    axis_005(cls_axis_4);
    auto cls_axis_5 = py::class_<PyYTick, PyTick>(m, "YTick");
    axis_006(cls_axis_5);
}

} // namespace vpbind

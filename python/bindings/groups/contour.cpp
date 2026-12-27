// contour bindings — module registration (generated)
#include "../common.hpp"
#include "contour_01.hpp"

namespace vpbind {

void register_contour(py::module_& m) {
    auto cls_contour_1 = py::class_<PyContourSet>(m, "ContourSet");
    // mpl ContourSet — returned by contour/contourf, accepted by clabel.
    contour_001(cls_contour_1);
    contour_002(cls_contour_1);
    contour_003(m);
}

} // namespace vpbind

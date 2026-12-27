// colorbar_class bindings — module registration (generated)
#include "../common.hpp"
#include "colorbar_class_01.hpp"

namespace vpbind {

void register_colorbar_class(py::module_& m) {
    auto cls_colorbar_class_1 = py::class_<PyColorbar>(m, "Colorbar");
    // mpl colorbar.Colorbar — fig.colorbar result.
    colorbar_class_001(cls_colorbar_class_1);
    // mpl: Colorbar lives in matplotlib.colorbar.
    m.attr("colorbar").attr("Colorbar") = m.attr("Colorbar");
    m.attr("colorbar").attr("ColorbarBase") = m.attr("Colorbar");
}

} // namespace vpbind

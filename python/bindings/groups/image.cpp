// image bindings — module registration (generated)
#include "../common.hpp"
#include "image_01.hpp"

namespace vpbind {

void register_image(py::module_& m) {
    // mpl AxesImage — imshow/pcolorfast result.
    py::class_<PyImage> imgCls(m, "AxesImage");
    image_001(imgCls);
    mappableDefs(imgCls,
                 [](const PyImage& i) -> plot::IPlot* { return i.img; });
    auto cls_image_1 = py::class_<PyInsetIndicator>(m, "InsetIndicator");
    // mpl InsetIndicator — ax.indicate_inset(_zoom) result.
    image_002(cls_image_1);
}

} // namespace vpbind

// path bindings — module registration (generated)
#include "../common.hpp"
#include "path_01.hpp"
#include "path_02.hpp"
#include "path_03.hpp"

namespace vpbind {

void register_path(py::module_& m) {
    auto cls_path_1 = py::class_<plot::Path>(m, "Path");
    path_001(cls_path_1);
    path_002(cls_path_1);
    path_003(m);
    path_004(m);
    // mpl re-exports Path inside matplotlib.transforms.
    m.attr("transforms").attr("Path") = m.attr("Path");
    path_005(m);
    path_006(m);
}

} // namespace vpbind

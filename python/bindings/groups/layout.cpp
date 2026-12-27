// layout bindings — module registration (generated)
#include "../common.hpp"
#include "layout_01.hpp"

namespace vpbind {

void register_layout(py::module_& m) {
    // mpl Legend artist (ax.legend/fig.legend result). Mutations go to
    // the owning axes'/figure's LegendStyle.
    // mpl gridspec.GridSpec — constructible, indexable (gs[i, j],
    // gs[:, 0]), with geometry + spacing params.
    py::class_<PyGridSpec, std::shared_ptr<PyGridSpec>> gridSpecCls(
        m, "GridSpec");
    layout_001(gridSpecCls);
    auto cls_layout_1 = py::class_<PySubplotParams>(m, "SubplotParams");
    layout_002(cls_layout_1);
    auto cls_layout_2 = py::class_<PySubplotSpec>(m, "SubplotSpec");
    layout_003(cls_layout_2);
}

} // namespace vpbind

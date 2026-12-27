// containers bindings — module registration (generated)
#include "../common.hpp"
#include "containers_01.hpp"
#include "containers_02.hpp"

namespace vpbind {

void register_containers(py::module_& m) {
    auto cls_containers_1 = py::class_<PyGrouperView>(m, "GrouperView");
    // mpl cbook.GrouperView (get_shared_x_axes/get_shared_y_axes).
    containers_001(cls_containers_1);
    auto cls_containers_2 = py::class_<PyStickyEdges>(m, "_XYPair");
    // mpl artist._XYPair (ax.sticky_edges).
    containers_002(cls_containers_2);
    auto cls_containers_3 = py::class_<PyBarContainer>(m, "BarContainer");
    // mpl container.BarContainer — return value of ax.bar/barh.
    // A tuple-like container of per-bar patch artists.
    containers_003(cls_containers_3);
    auto cls_containers_4 = py::class_<PyErrorbarContainer>(m, "ErrorbarContainer");
    // mpl container.ErrorbarContainer — tuple (data_line, caplines,
    // barlinecols) of channel artists.
    containers_004(cls_containers_4);
    auto cls_containers_5 = py::class_<PyStemContainer>(m, "StemContainer");
    // mpl container.StemContainer — tuple (markerline, stemlines,
    // baseline).
    containers_005(cls_containers_5);
    auto cls_containers_6 = py::class_<PyEventCollection>(m, "EventCollection");
    // mpl collections.EventCollection — one per eventplot row.
    containers_006(cls_containers_6);
    auto cls_containers_7 = py::class_<PyQuadMesh>(m, "QuadMesh");
    // mpl collections.QuadMesh — pcolormesh/pcolor artist.
    containers_007(cls_containers_7);
}

} // namespace vpbind

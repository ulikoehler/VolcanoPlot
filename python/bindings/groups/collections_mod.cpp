// collections_mod bindings — module registration (generated)
#include "../common.hpp"
#include "collections_mod_01.hpp"

namespace vpbind {

void register_collections_mod(py::module_& m) {
    // mpl matplotlib.collections submodule.
    auto colls = m.def_submodule("collections");
    collections_mod_001(colls);
    collections_mod_002(colls);
    collections_mod_003(colls);
    collections_mod_004(colls);
    // mpl exposes the concrete collection classes under
    // matplotlib.collections.
    colls.attr("EventCollection") = m.attr("EventCollection");
    colls.attr("QuadMesh") = m.attr("QuadMesh");
    colls.attr("Collection") = m.attr("Collection");
    colls.attr("PathCollection") = m.attr("PathCollection");
    // mpl matplotlib.container — tuple-like artist containers.
    auto contMod = m.def_submodule("container");
    contMod.attr("BarContainer") = m.attr("BarContainer");
    contMod.attr("ErrorbarContainer") = m.attr("ErrorbarContainer");
    contMod.attr("StemContainer") = m.attr("StemContainer");
}

} // namespace vpbind

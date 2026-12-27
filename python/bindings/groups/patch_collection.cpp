// patch_collection bindings — module registration (generated)
#include "../common.hpp"
#include "patch_collection_01.hpp"

namespace vpbind {

void register_patch_collection(py::module_& m) {
    auto cls_patch_collection_1 = py::class_<PyPatch>(m, "Patch");
    // ── mpl Patch ────────────────────────────────────────────────
    patch_collection_001(cls_patch_collection_1);
    auto cls_patch_collection_2 = py::class_<PyColl>(m, "Collection");
    // ── mpl Collection ───────────────────────────────────────────
    patch_collection_002(cls_patch_collection_2);
}

} // namespace vpbind

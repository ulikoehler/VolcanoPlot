// spines bindings — module registration (generated)
#include "../common.hpp"
#include "spines_01.hpp"
#include "spines_02.hpp"

namespace vpbind {

void register_spines(py::module_& m) {
    auto cls_spines_1 = py::class_<PySpine>(m, "Spine");
    // mpl Spine(axes, spine_type, path, **kwargs)
    // mpl Spine — visibility proxy for ax.spines['top'].
    spines_001(cls_spines_1, m);
    spines_002(cls_spines_1);
    auto cls_spines_2 = py::class_<PySpines>(m, "Spines");
    // ── mpl spines.Spines — ax.spines MutableMapping ─────────────────
    // __getitem__ supports str, list (→SpinesProxy), [:] (→SpinesProxy)
    // and rejects tuple indexing like mpl.
    spines_003(cls_spines_2, m);
    auto cls_spines_3 = py::class_<PySpinesProxy>(m, "SpinesProxy");
    // mpl spines.SpinesProxy — shares the parent's mapping (mutations
    // propagate); ours shares the Axes-backed side table.
    spines_004(cls_spines_3);
    spines_005(m);
}

} // namespace vpbind

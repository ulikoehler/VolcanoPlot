// tri bindings — module registration (generated)
#include "../common.hpp"
#include "tri_01.hpp"
#include "tri_02.hpp"
#include "tri_03.hpp"
#include "tri_04.hpp"
#include "tri_05.hpp"

namespace vpbind {

void register_tri(py::module_& m) {
    // ── mpl matplotlib.tri submodule ────────────────────────────────
    auto triMod = m.def_submodule("tri");
    auto cls_tri_1 = py::class_<PyTriangulation, std::shared_ptr<PyTriangulation>>(
        triMod, "Triangulation");
    tri_001(cls_tri_1, m);
    auto cls_tri_2 = py::class_<PyTrapezoidMapTriFinder,
               std::shared_ptr<PyTrapezoidMapTriFinder>>(
        triMod, "TrapezoidMapTriFinder");
    tri_002(cls_tri_2);
    triMod.attr("TriFinder") = triMod.attr("TrapezoidMapTriFinder");
    auto cls_tri_3 = py::class_<PyLinearTriInterpolator,
               std::shared_ptr<PyLinearTriInterpolator>>(
        triMod, "LinearTriInterpolator");
    tri_003(cls_tri_3);
    // mpl CubicTriInterpolator — approximated with linear barycentric
    // interpolation (same constructor/__call__/gradient surface).
    triMod.attr("CubicTriInterpolator") =
        triMod.attr("LinearTriInterpolator");
    auto cls_tri_4 = py::class_<PyUniformTriRefiner,
               std::shared_ptr<PyUniformTriRefiner>>(
        triMod, "UniformTriRefiner");
    tri_004(cls_tri_4);
    auto cls_tri_5 = py::class_<PyTriAnalyzer, std::shared_ptr<PyTriAnalyzer>>(
        triMod, "TriAnalyzer");
    tri_005(cls_tri_5);
    triMod.attr("TriRefiner") = triMod.attr("UniformTriRefiner");
    tri_010(m);
    tri_011(m);
}

} // namespace vpbind

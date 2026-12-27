// figure bindings — module registration (generated)
#include "../common.hpp"
#include "figure_01.hpp"
#include "figure_02.hpp"
#include "figure_03.hpp"
#include "figure_04.hpp"
#include "figure_05.hpp"
#include "figure_06.hpp"

namespace vpbind {

void register_figure(py::module_& m) {
    auto cls_figure_1 = py::class_<PyFigure, std::shared_ptr<PyFigure>>(m, "Figure");
    // Pointer-identity equality — mpl figure() returns the same
    // managed Figure object for a repeated num/label.
    figure_001(cls_figure_1);
    figure_002(cls_figure_1);
    figure_003(cls_figure_1);
    figure_004(cls_figure_1);
    // mpl Line2D artist property dispatch — shared by Line2D.set(**kw),
    // update(...), and the module-level setp().
    auto lineSetProp = [](PyLine2D& l, const std::string& k,
                          const py::object& v) {
        vpbind::lineSetProp(l, k, v);
    };
    auto cls_figure_2 = py::class_<PyLine2D>(m, "Line2D");
    figure_005(cls_figure_2, lineSetProp);
    py::class_<PyCollection> pathCollCls(m, "PathCollection");
    mappableDefs(pathCollCls,
                 [](const PyCollection& c) -> plot::IPlot* {
                     return c.scatter;
                 });
    figure_006(pathCollCls);
}

} // namespace vpbind

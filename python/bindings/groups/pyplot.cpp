// pyplot bindings — module registration (generated)
#include "../common.hpp"
#include "pyplot_01.hpp"
#include "pyplot_02.hpp"
#include "pyplot_03.hpp"
#include "pyplot_04.hpp"

namespace vpbind {

void register_pyplot(py::module_& m) {
    pyplot_001(m);
    pyplot_002(m);
    pyplot_003(m);
    pyplot_004(m);
    // mpl pyplot: most pyplot functions are thin wrappers that call the
    // same-named method on the current Axes (gca()).
    static const char* const kAxesForwards[] = {
        "acorr", "angle_spectrum", "annotate", "arrow", "autoscale",
        "axline", "bar", "bar_label", "barbs", "barh", "boxplot",
        "broken_barh", "clabel", "cohere", "contourf", "csd",
        "ecdf", "errorbar", "eventplot", "fill", "fill_between",
        "fill_betweenx", "hexbin", "hist", "hist2d", "imshow",
        "locator_params", "loglog", "magnitude_spectrum", "margins",
        "matshow", "pcolor", "pcolormesh", "phase_spectrum", "pie",
        "plot_date", "psd", "quiverkey", "rgrids",
        "semilogx", "semilogy", "set_rgrids", "set_thetagrids",
        "specgram", "spy", "stackplot", "stairs", "stem", "step",
        "thetagrids", "tricontour", "tricontourf",
        "tripcolor", "triplot", "violinplot", "xcorr",
    };
    for (const char* name : kAxesForwards)
        m.def(name,
              [n = std::string(name)](py::args args, py::kwargs kw) {
                  return py::cast(gca()).attr(n.c_str())(*args, **kw);
              });
    // mpl matplotlib.tri also re-exports the tri* plotting functions.
    for (const char* name :
         {"triplot", "tripcolor", "tricontour", "tricontourf"})
        m.attr("tri").attr(name) = m.attr(name);
    // mpl plt.<cmap>() shortcuts — plt.viridis() etc. set the default
    // colormap (set_cmap).
    for (const char* cmapName :
         {"autumn", "bone", "cool", "copper", "flag", "gray", "hot",
          "hsv", "inferno", "jet", "magma", "nipy_spectral", "pink",
          "plasma", "prism", "spring", "summer", "viridis", "winter"})
        m.def(cmapName,
              [n = std::string(cmapName)] {
                  gRcParams->set("image.cmap", py::str(n));
              });
    pyplot_005(m);
    auto cls_pyplot_1 = py::class_<PyRcParams, std::shared_ptr<PyRcParams>>(m, "RcParams");
    pyplot_006(cls_pyplot_1);
    m.attr("rcParams") = gRcParams;
}

} // namespace vpbind

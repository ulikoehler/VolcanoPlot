// volcano/plot/RcStyle.cpp — rcParam key/value dispatch (split from Rc.cpp)
#include "volcano/plot/Rc.hpp"
#include "RcInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace volcano::plot {

// ─── style ────────────────────────────────────────────────────────────────

namespace style {

const std::vector<std::string>& available() {
    static const std::vector<std::string> names = {
        "default", "classic", "ggplot", "bmh", "fivethirtyeight",
        "dark_background", "grayscale", "Solarize_Light2", "fast", "xkcd",
        "seaborn-v0_8", "seaborn-v0_8-bright", "seaborn-v0_8-colorblind",
        "seaborn-v0_8-dark", "seaborn-v0_8-dark-palette",
        "seaborn-v0_8-darkgrid", "seaborn-v0_8-deep",
        "seaborn-v0_8-muted", "seaborn-v0_8-notebook", "seaborn-v0_8-paper",
        "seaborn-v0_8-pastel", "seaborn-v0_8-poster", "seaborn-v0_8-talk",
        "seaborn-v0_8-ticks", "seaborn-v0_8-white", "seaborn-v0_8-whitegrid",
        "tableau-colorblind10", "petroff6", "petroff8", "petroff10",
    };
    return names;
}

bool use(const std::string& name) {
    if (auto* fn = styles::byName(name)) {
        // mpl style.use applies the sheet's params on top of the current
        // rcParams — complete sheets rewrite everything, palette/context
        // sheets are deltas that preserve the rest.
        rc::params() = fn(rc::params());
        return true;
    }
    // Not a builtin name — treat as a path to a .mplstyle/matplotlibrc file.
    return rc::loadFile(name);
}

bool use(const std::vector<std::string>& names) {
    // matplotlib applies composable styles on top of the current params,
    // in order — e.g. use({"seaborn-v0_8-darkgrid", "seaborn-v0_8-pastel"})
    // gives the darkgrid theme with the pastel cycle.
    bool ok = true;
    for (const auto& n : names) {
        if (auto* fn = styles::byName(n)) {
            rc::params() = fn(rc::params());
        } else if (!rc::loadFile(n)) {
            ok = false;
        }
    }
    return ok;
}

bool use(std::initializer_list<std::string> names) {
    return use(std::vector<std::string>(names));
}

rc::Context context(const std::string& name) {
    rc::Context ctx;
    use(name);
    return ctx;
}

rc::Context context(const std::vector<std::string>& names) {
    rc::Context ctx;
    use(names);
    return ctx;
}

} // namespace style
} // namespace volcano::plot

// volcano/plot/Axes.cpp
#include "volcano/plot/Axes.hpp"
#include "volcano/plot/Collections.hpp"
#include "volcano/plot/Dates.hpp"
#include "volcano/plot/Specialized.hpp"
#include "volcano/plot/plots/ReferenceLines.hpp"
#include "volcano/plot/plots/HeatmapPlot.hpp"
#include "volcano/plot/plots/QuiverKeyPlot.hpp"
#include "volcano/plot/plots/LinePlot.hpp"
#include "volcano/plot/plots/ScatterPlot.hpp"
#include "volcano/plot/plots/SpyPlot.hpp"
#include "volcano/plot/plots/MatshowPlot.hpp"
#include "volcano/plot/plots/PiePlot.hpp"
#include "volcano/plot/plots/BoxPlot.hpp"
#include "volcano/plot/Plot.hpp"
#include "volcano/plot/Rc.hpp"
#include "volcano/plot/Ticks.hpp"
#include "volcano/render/primitives/ReduceRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace volcano::plot {

// ── mpl Axes pan/zoom navigation ──────────────────────────────────────

void Axes::startPan(float x, float y) {
    auto t = transData();
    panStart_ = PanState{viewport_, t, t->inverted(), rect, x, y};
}

void Axes::endPan() { panStart_.reset(); }

void Axes::dragPan(int button, const std::string& key, float x, float y) {
    if (!panStart_) return;
    const auto& p = *panStart_;
    float dx = x - p.x, dy = y - p.y;
    if (dx == 0 && dy == 0) return;
    // mpl _get_pan_points format_deltas.
    auto formatDeltas = [&](float ddx, float ddy)
        -> std::pair<float, float> {
        if (key == "control") {
            if (std::abs(ddx) > std::abs(ddy)) ddy = ddx;
            else ddx = ddy;
        } else if (key == "x") {
            ddy = 0;
        } else if (key == "y") {
            ddx = 0;
        } else if (key == "shift") {
            if (2 * std::abs(ddx) < std::abs(ddy)) ddx = 0;
            else if (2 * std::abs(ddy) < std::abs(ddx)) ddy = 0;
            else if (std::abs(ddx) > std::abs(ddy))
                ddy = std::copysign(std::abs(ddx), ddy);
            else ddx = std::copysign(std::abs(ddy), ddx);
        }
        return {ddx, ddy};
    };
    Point2D lo, hi;
    if (button == 1) {  // mpl BUTTON1: pan
        auto [ddx, ddy] = formatDeltas(dx, dy);
        // Our display is Y-down: the bottom pixel maps to ymin, the top
        // to ymax (mpl's Y-up bbox needs no such reordering).
        float x0 = float(p.bbox.x) - ddx;
        float yBottom = float(p.bbox.y + p.bbox.height) - ddy;
        float x1 = x0 + float(p.bbox.width);
        float yTop = yBottom - float(p.bbox.height);
        lo = p.transInverse->apply({x0, yBottom});
        hi = p.transInverse->apply({x1, yTop});
    } else if (button == 3) {  // mpl BUTTON3: zoom to point
        dx = -dx / float(p.bbox.width);
        // mpl negates dy for its Y-up display; ours is Y-down (drag up
        // → dy<0), so the sign is already correct for zoom-in-on-up.
        dy = dy / float(p.bbox.height);
        auto [ddx, ddy] = formatDeltas(dx, dy);
        if (aspect_ != AspectMode::Auto) ddx = ddy = 0.5f * (ddx + ddy);
        float ax = std::pow(10.0f, ddx), ay = std::pow(10.0f, ddy);
        auto olo = p.trans->apply({p.lim.x.min, p.lim.y.min});
        auto ohi = p.trans->apply({p.lim.x.max, p.lim.y.max});
        lo = p.transInverse->apply({p.x + ax * (olo.x - p.x),
                                   p.y + ay * (olo.y - p.y)});
        hi = p.transInverse->apply({p.x + ax * (ohi.x - p.x),
                                   p.y + ay * (ohi.y - p.y)});
    } else {
        return;
    }
    // mpl keeps the prior coordinate where the new limit is non-finite
    // (typically log-scale underflow).
    auto finite = [&](Point2D q) {
        auto r = p.trans->apply(q);
        return std::isfinite(r.x) && std::isfinite(r.y);
    };
    if (!finite(lo)) lo = {p.lim.x.min, p.lim.y.min};
    if (!finite(hi)) hi = {p.lim.x.max, p.lim.y.max};
    setXlim(lo.x, hi.x);
    setYlim(lo.y, hi.y);
}

} // namespace volcano::plot

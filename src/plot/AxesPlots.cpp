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

namespace {
template <class T, class... Args>
T& addOwned(Axes& ax, Args&&... args) {
    auto p = std::make_unique<T>(std::forward<Args>(args)...);
    auto* raw = p.get();
    ax.addPlot(std::move(p));
    return *raw;
}
} // namespace

AxhLine& Axes::axhline(float y, Color color, float width) {
    return addOwned<AxhLine>(*this, y, color, width);
}
AxvLine& Axes::axvline(float x, Color color, float width) {
    return addOwned<AxvLine>(*this, x, color, width);
}
AxLine& Axes::axline(Point2D xy1, Point2D xy2, Color color, float width) {
    return addOwned<AxLine>(*this, xy1, xy2, color, width);
}
AxLine& Axes::axline(Point2D xy1, float slope, Color color, float width) {
    // mpl axline(xy1, slope=s): second point at xy1 + (1, slope).
    Point2D xy2{xy1.x + 1.0f, xy1.y + slope};
    return addOwned<AxLine>(*this, xy1, xy2, color, width);
}
AxhSpan& Axes::axhspan(float y1, float y2, Color color) {
    return addOwned<AxhSpan>(*this, y1, y2, color);
}
AxvSpan& Axes::axvspan(float x1, float x2, Color color) {
    return addOwned<AxvSpan>(*this, x1, x2, color);
}
Hlines& Axes::hlines(std::vector<float> y, float xMin, float xMax,
                     Color color, float width) {
    return addOwned<Hlines>(*this, std::move(y), xMin, xMax, color, width);
}
Vlines& Axes::vlines(std::vector<float> x, float yMin, float yMax,
                     Color color, float width) {
    return addOwned<Vlines>(*this, std::move(x), yMin, yMax, color, width);
}
EventPlot& Axes::eventplot(std::vector<std::vector<float>> positions) {
    return addOwned<EventPlot>(*this, std::move(positions));
}
EventPlot& Axes::eventplot(std::vector<float> positions) {
    return addOwned<EventPlot>(*this, std::move(positions));
}
BoxPlot& Axes::bxp(std::vector<BxpStats> stats, BxpConfig cfg) {
    if (cfg.manageTicks) {
        std::vector<float> locs;
        std::vector<std::string> labs;
        locs.reserve(stats.size());
        labs.reserve(stats.size());
        for (size_t i = 0; i < stats.size(); ++i) {
            locs.push_back(i < cfg.positions.size() ? cfg.positions[i]
                                                  : float(i + 1));
            labs.push_back(stats[i].label);
        }
        style_.xAxis.ticks.locator =
            std::make_shared<FixedLocator>(std::move(locs));
        style_.xAxis.ticks.formatter =
            std::make_shared<FixedFormatter>(std::move(labs));
    }
    auto p = std::make_unique<BoxPlot>(std::move(stats), std::move(cfg));
    return *static_cast<BoxPlot*>(addPlot(std::move(p)));
}
PiePlot& Axes::pie(PieData data) {
    // mpl Axes.pie validation: negative wedge sizes, an unnormalized
    // pie summing past a full circle, and nonpositive radii all raise.
    for (float v : data.values)
        if (v < 0)
            throw std::invalid_argument(
                "pie: wedge sizes must be non negative values");
    if (!data.normalize) {
        float sum = 0;
        for (float v : data.values) sum += v;
        if (sum > 1.0f)
            throw std::invalid_argument(
                "pie: cannot plot an unnormalized pie with sum(x) > 1");
    }
    if (data.radius <= 0.0f)
        throw std::invalid_argument("pie: 'radius' must be positive");
    // mpl Axes.pie(frame=False) — the default — hides the axes frame
    // and ticks and pins the view to the pie extent (-1.25..1.25 + c).
    if (!data.frame) {
        setFrameOn(false);
        setAspect(AspectMode::Equal);
        style_.xAxis.ticks.locator =
            std::make_shared<FixedLocator>(std::vector<float>{});
        style_.yAxis.ticks.locator =
            std::make_shared<FixedLocator>(std::vector<float>{});
        setViewport({-1.25f + data.center.x, 1.25f + data.center.x,
                     -1.25f + data.center.y, 1.25f + data.center.y});
    }
    return *static_cast<PiePlot*>(
        addPlot(std::make_unique<PiePlot>(std::move(data))));
}

HeatmapPlot& Axes::imshow(Grid2D grid, const Colormap& cmap,
                          std::string_view interpolation,
                          std::string_view aspect,
                          std::string_view origin) {
    grid.interpolation = std::string(interpolation);
    grid.origin = std::string(origin);
    // mpl imshow defaults to aspect="equal" (rcParams image.aspect);
    // "auto" stretches the image to fill the axes box.
    if (aspect == "equal")
        setAspect(AspectMode::Equal);
    // mpl AxesImage.set_extent: viewLim := the extent verbatim (so the
    // default origin='upper' extent (l, r, h-0.5, -0.5) inverts the y
    // axis), gated on autoscale-on; the autoscale flags themselves are
    // preserved and later autoscale keeps the inversion direction.
    const Range exX = grid.xRange, exY = grid.yRange;
    auto& h = addOwned<HeatmapPlot>(*this, std::move(grid), cmap);
    if (!manualX_) viewport_.x = exX;
    if (!manualY_) viewport_.y = exY;
    touch();
    return h;
}

namespace {
/// mpl Axes.spy/Axes.matshow axes wiring: imshow with origin='upper'
/// sets the extent [-0.5,nc-0.5] x [nr-0.5,-0.5] (inverted y → row 0
/// on top), aspect='equal', integer index locators (MaxNLocator
/// nbins=9, steps [1,2,5,10]), x ticks on top with marks on both
/// sides, and the title anchored at y=1.05.
void matrixAxesSetup(Axes& ax, uint32_t ncols, uint32_t nrows) {
    ax.setAspect(AspectMode::Equal);
    ax.setXlim(-0.5f, float(ncols) - 0.5f);
    ax.setYlim(float(nrows) - 0.5f, -0.5f);
    ax.xaxisTickTop();
    ax.setXTicksPosition("both");
    auto integerLoc = [] {
        auto l = std::make_shared<MaxNLocator>(9);
        l->setSteps({1.0f, 2.0f, 5.0f, 10.0f});
        l->setInteger(true);
        return l;
    };
    ax.setXLocator(integerLoc());
    ax.setYLocator(integerLoc());
    ax.style().title.y = 1.05f;
}
} // namespace

SpyPlot& Axes::spy(std::vector<float> data, uint32_t nrows,
                   uint32_t ncols) {
    return spy(std::move(data), nrows, ncols, SpyConfig{});
}

SpyPlot& Axes::spy(std::vector<float> data, uint32_t nrows,
                   uint32_t ncols, SpyConfig config) {
    auto& p = addOwned<SpyPlot>(*this, std::move(data), nrows, ncols,
                                std::move(config));
    matrixAxesSetup(*this, ncols, nrows);
    return p;
}

MatshowPlot& Axes::matshow(std::vector<float> data, uint32_t nrows,
                           uint32_t ncols) {
    return matshow(std::move(data), nrows, ncols, MatshowConfig{});
}

MatshowPlot& Axes::matshow(std::vector<float> data, uint32_t nrows,
                           uint32_t ncols, MatshowConfig config) {
    auto& p = addOwned<MatshowPlot>(*this, std::move(data), nrows, ncols,
                                    std::move(config));
    matrixAxesSetup(*this, ncols, nrows);
    return p;
}

QuiverKeyPlot& Axes::quiverKey(const QuiverPlot& ref, float x, float y,
                               float u, std::string label,
                               std::string_view labelPos,
                               float angleDeg) {
    QuiverKeyPlot::Config cfg{};
    cfg.label = std::move(label);
    cfg.angleDeg = angleDeg;
    if (labelPos == "S" || labelPos == "s")
        cfg.labelPos = QuiverKeyPlot::LabelPos::S;
    else if (labelPos == "E" || labelPos == "e")
        cfg.labelPos = QuiverKeyPlot::LabelPos::E;
    else if (labelPos == "W" || labelPos == "w")
        cfg.labelPos = QuiverKeyPlot::LabelPos::W;
    auto* raw = new QuiverKeyPlot(x, y, u, &ref, std::move(cfg));
    addPlot(std::unique_ptr<IPlot>(raw));
    return *raw;
}

WordCloudPlot& Axes::wordcloud(
        std::vector<std::pair<std::string, double>> words) {
    auto p = std::make_unique<WordCloudPlot>();
    p->words.reserve(words.size());
    for (auto& [t, w] : words)
        p->words.push_back({std::move(t), w});
    auto* raw = p.get();
    addPlot(std::move(p));
    return *raw;
}

NetworkPlot& Axes::network(
        uint32_t nodeCount,
        std::vector<std::pair<uint32_t, uint32_t>> edges) {
    return addOwned<NetworkPlot>(*this, nodeCount, std::move(edges));
}

LinePlot& Axes::plot(const std::vector<float>& x,
                     const std::vector<float>& y) {
    Series2D s;
    const size_t n = std::min(x.size(), y.size());
    s.points.reserve(n);
    for (size_t i = 0; i < n; ++i) s.points.push_back({x[i], y[i]});
    auto p = std::make_unique<LinePlot>(std::move(s));
    auto& ref = *p;
    addPlot(std::move(p));
    return ref;
}

} // namespace volcano::plot

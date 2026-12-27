#include "bindings_internal.hpp"

#ifdef __EMSCRIPTEN__
namespace volcano::web::detail {

uintptr_t line(uint32_t axesIdx, em::val xs, em::val ys,
               em::val color, double width, const std::string& style) {
    auto s = seriesFrom(xs, ys);
    if (color.typeOf().as<std::string>() == "string") {
        if (auto c = plot::Color::parse(color.as<std::string>()))
            s.color = *c;
    }
    if (width > 0.0) s.lineWidth = float(width);
    if (!style.empty()) {
        if (auto ls = plot::lineStyleFromString(style)) s.lineStyle = *ls;
    }
    auto* ax = targetAxes(axesIdx);
    auto plot = std::make_shared<plot::LinePlot>(std::move(s));
    auto* raw = plot.get();
    ax->addPlot(std::move(plot));
    S().figure.markStale();
    return reinterpret_cast<uintptr_t>(raw);
}

uintptr_t scatter(uint32_t axesIdx, em::val xs, em::val ys,
                  em::val color) {
    auto s = seriesFrom(xs, ys);
    s.marker = plot::MarkerStyle::Circle;
    if (color.typeOf().as<std::string>() == "string") {
        if (auto c = plot::Color::parse(color.as<std::string>()))
            s.color = *c;
    }
    auto* ax = targetAxes(axesIdx);
    auto plot = std::make_shared<plot::ScatterPlot>(std::move(s));
    auto* raw = plot.get();
    ax->addPlot(std::move(plot));
    S().figure.markStale();
    return reinterpret_cast<uintptr_t>(raw);
}

uintptr_t func(uint32_t axesIdx, const std::string& body,
               double xMin, double xMax, em::val color) {
    auto* ax = targetAxes(axesIdx);
    plot::Color col = plot::Color::blue();
    if (color.typeOf().as<std::string>() == "string") {
        if (auto c = plot::Color::parse(color.as<std::string>()))
            col = *c;
    }
    auto plot = std::make_shared<plot::FunctionPlot>(
        body, plot::Range{float(xMin), float(xMax)}, 1024, col);
    auto* raw = plot.get();
    ax->addPlot(std::move(plot));
    S().figure.markStale();
    return reinterpret_cast<uintptr_t>(raw);
}

/// JS array of strings → std::vector<std::string>.
std::vector<std::string> strvec(em::val arr) {
    std::vector<std::string> v;
    const size_t n = arr["length"].as<size_t>();
    v.reserve(n);
    for (size_t i = 0; i < n; ++i) v.push_back(arr[i].as<std::string>());
    return v;
}

uintptr_t bar(uint32_t axesIdx, em::val heights, em::val labels,
              em::val color) {
    plot::BarData d;
    d.heights = f32vec(heights);
    d.labels = strvec(labels);
    if (color.typeOf().as<std::string>() == "string") {
        if (auto c = plot::Color::parse(color.as<std::string>()))
            d.colors.push_back(*c);
    }
    auto* ax = targetAxes(axesIdx);
    auto plot = std::make_shared<plot::BarPlot>(std::move(d));
    auto* raw = plot.get();
    ax->addPlot(std::move(plot));
    S().figure.markStale();
    return reinterpret_cast<uintptr_t>(raw);
}

uintptr_t hist(uint32_t axesIdx, em::val samples, int bins,
               em::val color) {
    plot::HistConfig cfg;
    // bins <= 0 follows mpl's default 'auto' (max(Sturges, FD)); the FD
    // half needs the IQR, so it engages the order-statistics offload.
    cfg.bins = bins > 0 ? plot::HistBinMethod::Fixed
                      : plot::HistBinMethod::Auto;
    cfg.binCount = bins > 0 ? bins : 10;
    if (color.typeOf().as<std::string>() == "string") {
        if (auto c = plot::Color::parse(color.as<std::string>()))
            cfg.color = *c;
    }
    auto* ax = targetAxes(axesIdx);
    auto plot = std::make_shared<plot::HistPlot>(f32vec(samples), cfg);
    auto* raw = plot.get();
    ax->addPlot(std::move(plot));
    S().figure.markStale();
    return reinterpret_cast<uintptr_t>(raw);
}

uintptr_t pie(uint32_t axesIdx, em::val values, em::val labels) {
    plot::PieData d;
    d.values = f32vec(values);
    d.labels = strvec(labels);
    auto* ax = targetAxes(axesIdx);
    auto plot = std::make_shared<plot::PiePlot>(std::move(d));
    auto* raw = plot.get();
    ax->addPlot(std::move(plot));
    S().figure.markStale();
    return reinterpret_cast<uintptr_t>(raw);
}

uintptr_t heatmap(uint32_t axesIdx, em::val values, uint32_t w,
                  uint32_t h, const std::string& cmapName) {
    plot::Grid2D g;
    g.values = f32vec(values);
    g.width = w; g.height = h;
    g.xRange = {0, float(w)}; g.yRange = {0, float(h)};
    const plot::Colormap& cm = plot::Colormap::byName(cmapName);
    auto* ax = targetAxes(axesIdx);
    auto plot = std::make_shared<plot::HeatmapPlot>(std::move(g), cm);
    auto* raw = plot.get();
    ax->addPlot(std::move(plot));
    S().figure.markStale();
    return reinterpret_cast<uintptr_t>(raw);
}

uintptr_t errorbar(uint32_t axesIdx, em::val xs, em::val ys,
                   em::val yerr, em::val color) {
    plot::ErrorbarConfig cfg;
    cfg.yerr = f32vec(yerr);
    if (color.typeOf().as<std::string>() == "string") {
        if (auto c = plot::Color::parse(color.as<std::string>())) {
            cfg.color = *c; cfg.markerColor = *c; cfg.errorbarColor = *c;
        }
    }
    return addPlot<plot::ErrorbarPlot>(axesIdx, f32vec(xs), f32vec(ys),
                                       std::move(cfg));
}

uintptr_t stem(uint32_t axesIdx, em::val xs, em::val ys) {
    return addPlot<plot::StemPlot>(axesIdx, f32vec(xs), f32vec(ys),
                                   plot::StemConfig{});
}

uintptr_t step(uint32_t axesIdx, em::val xs, em::val ys,
               const std::string& where) {
    auto w = where == "post" ? plot::StepWhere::Post
           : where == "mid"  ? plot::StepWhere::Mid
                             : plot::StepWhere::Pre;
    return addPlot<plot::StepPlot>(axesIdx, f32vec(xs), f32vec(ys), w);
}

uintptr_t ecdf(uint32_t axesIdx, em::val samples) {
    return addPlot<plot::ECDFPlot>(axesIdx, f32vec(samples));
}

uintptr_t fillBetween(uint32_t axesIdx, em::val xs, em::val y1,
                      em::val y2, em::val color) {
    plot::Color col = plot::Color::fromRgba8(31, 119, 180, 128);
    if (color.typeOf().as<std::string>() == "string") {
        if (auto c = plot::Color::parse(color.as<std::string>()))
            col = *c;
    }
    return addPlot<plot::FillBetweenPlot>(axesIdx, f32vec(xs), f32vec(y1),
                                          f32vec(y2), col);
}

uintptr_t boxplot(uint32_t axesIdx, em::val groups) {
    std::vector<std::vector<float>> gs;
    const size_t n = groups["length"].as<size_t>();
    gs.reserve(n);
    for (size_t i = 0; i < n; ++i) gs.push_back(f32vec(groups[i]));
    return addPlot<plot::BoxPlot>(axesIdx, std::move(gs));
}

uintptr_t hist2d(uint32_t axesIdx, em::val xs, em::val ys,
                 uint32_t bins, const std::string& cmapName) {
    plot::Hist2DConfig cfg;
    cfg.bins = plot::Hist2DBinMethod::Fixed;
    cfg.nBinsX = cfg.nBinsY = int(bins ? bins : 10);
    cfg.cmap = &plot::Colormap::byName(cmapName);
    return addPlot<plot::Hist2DPlot>(axesIdx, f32vec(xs), f32vec(ys),
                                     std::move(cfg));
}

uintptr_t hexbin(uint32_t axesIdx, em::val xs, em::val ys) {
    return addPlot<plot::HexbinPlot>(axesIdx, f32vec(xs), f32vec(ys),
                                     plot::HexbinConfig{});
}

uintptr_t quiver(uint32_t axesIdx, em::val xs, em::val ys,
                 em::val us, em::val vs) {
    return addPlot<plot::QuiverPlot>(axesIdx, f32vec(xs), f32vec(ys),
                                     f32vec(us), f32vec(vs),
                                     plot::QuiverConfig{});
}

uintptr_t contour(uint32_t axesIdx, em::val values, uint32_t w,
                  uint32_t h, uint32_t levels, const std::string& cmapName) {
    plot::Grid2D g;
    g.values = f32vec(values);
    g.width = w; g.height = h;
    g.xRange = {0, float(w)}; g.yRange = {0, float(h)};
    plot::ContourConfig cfg;
    cfg.numLevels = int(levels ? levels : 10);
    cfg.cmap = &plot::Colormap::byName(cmapName);
    return addPlot<plot::ContourPlot>(axesIdx, std::move(g), std::move(cfg));
}

uintptr_t pcolormesh(uint32_t axesIdx, em::val xs, em::val ys,
                     em::val cs, uint32_t nCols, uint32_t nRows) {
    return addPlot<plot::PcolormeshPlot>(axesIdx, f32vec(xs), f32vec(ys),
                                         f32vec(cs), nCols, nRows,
                                         plot::PcolormeshConfig{});
}

uintptr_t kde(uint32_t axesIdx, em::val xs, em::val ys,
              const std::string& cmapName) {
    size_t nx = 0, ny = 0;
    const float* px = f32Span(xs, nx);
    const float* py = f32Span(ys, ny);
    const size_t n = std::min(nx, ny);
    std::vector<plot::Point2D> pts(n);
    for (size_t i = 0; i < n; ++i) pts[i] = {px[i], py[i]};
    return addPlot<plot::KDEPlot>(axesIdx, std::move(pts), 256, 256, 0.0f,
                                  plot::Colormap::byName(cmapName));
}

} // namespace volcano::web::detail
#endif // __EMSCRIPTEN__

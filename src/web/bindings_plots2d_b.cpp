#include "bindings_internal.hpp"

#ifdef __EMSCRIPTEN__
namespace volcano::web::detail {

/// Violin plot: `groups` is a JS array of Float32Arrays (one per violin).
uintptr_t violin(uint32_t axesIdx, em::val groups, double width,
                 bool showBox, const std::string& color) {
    std::vector<std::vector<float>> gs;
    const size_t n = groups["length"].as<size_t>();
    gs.reserve(n);
    for (size_t i = 0; i < n; ++i) gs.push_back(f32vec(groups[i]));
    plot::ViolinConfig cfg;
    if (width > 0) cfg.width = float(width);
    cfg.showBox = showBox;
    if (auto c = plot::Color::parse(color)) {
        cfg.bodyColor = *c; cfg.edgeColor = *c;
    }
    return addPlot<plot::ViolinPlot>(axesIdx, std::move(gs),
                                     std::move(cfg));
}

/// Stacked area: `ys` is a JS array of Float32Arrays (one per layer).
uintptr_t stackplot(uint32_t axesIdx, em::val xs, em::val ys) {
    std::vector<std::vector<float>> layers;
    const size_t n = ys["length"].as<size_t>();
    layers.reserve(n);
    for (size_t i = 0; i < n; ++i) layers.push_back(f32vec(ys[i]));
    return addPlot<plot::StackPlot>(axesIdx, f32vec(xs),
                                    std::move(layers));
}

/// mpl fill(): filled polygon from x/y arrays.
uintptr_t fill(uint32_t axesIdx, em::val xs, em::val ys,
               const std::string& color) {
    auto s = seriesFrom(xs, ys);
    if (auto c = plot::Color::parse(color)) s.color = *c;
    return addPlot<plot::FillPlot>(axesIdx, std::move(s));
}

/// mpl spy(): sparsity pattern of a row-major matrix.
uintptr_t spy(uint32_t axesIdx, em::val data, uint32_t nrows,
              uint32_t ncols) {
    return addPlot<plot::SpyPlot>(axesIdx, f32vec(data), nrows, ncols,
                                  plot::SpyConfig{});
}

/// mpl tripcolor: Delaunay triangulation of x/y colored by z.
uintptr_t tripcolor(uint32_t axesIdx, em::val xs, em::val ys,
                    em::val zs) {
    return addPlot<plot::TripcolorPlot>(axesIdx, f32vec(xs), f32vec(ys),
                                        f32vec(zs),
                                        plot::TripcolorConfig{});
}

/// mpl streamplot: vector field over a regular grid (row-major u/v).
uintptr_t streamplot(uint32_t axesIdx, em::val us, em::val vs,
                     uint32_t w, uint32_t h) {
    plot::Grid2D gu, gv;
    gu.values = f32vec(us); gv.values = f32vec(vs);
    gu.width = gv.width = w; gu.height = gv.height = h;
    gu.xRange = gv.xRange = {0, float(w)};
    gu.yRange = gv.yRange = {0, float(h)};
    return addPlot<plot::StreamPlot>(axesIdx, std::move(gu),
                                     std::move(gv), plot::StreamConfig{});
}

uintptr_t matshow(uint32_t axesIdx, em::val data, uint32_t nrows,
                  uint32_t ncols) {
    return addPlot<plot::MatshowPlot>(axesIdx, f32vec(data), nrows, ncols);
}

uintptr_t pcolorfast(uint32_t axesIdx, em::val C, uint32_t nCols,
                     uint32_t nRows, double x0, double x1, double y0,
                     double y1) {
    return addPlot<plot::PcolorfastPlot>(axesIdx, f32vec(C), nCols, nRows,
        plot::Range{float(x0), float(x1)},
        plot::Range{float(y0), float(y1)});
}

/// mpl broken_barh: flat [xStart, xWidth, yStart, yHeight]* tuples.
uintptr_t brokenBarh(uint32_t axesIdx, em::val segs) {
    std::vector<float> f = f32vec(segs);
    std::vector<plot::BarHSegment> s(f.size() / 4);
    for (size_t i = 0; i < s.size(); ++i)
        s[i] = {f[i*4], f[i*4+1], f[i*4+2], f[i*4+3]};
    return addPlot<plot::BrokenBarHPlot>(axesIdx, std::move(s));
}

uintptr_t tricontour(uint32_t axesIdx, em::val xs, em::val ys, em::val zs) {
    return addPlot<plot::TriContourPlot>(axesIdx, f32vec(xs), f32vec(ys),
                                         f32vec(zs));
}

/// mpl tricontourf — filled variant; defaults to viridis like contourf.
uintptr_t tricontourf(uint32_t axesIdx, em::val xs, em::val ys,
                      em::val zs) {
    plot::TriContourConfig cfg;
    cfg.cmap = &plot::Colormap::byName("viridis");
    return addPlot<plot::TriContourfPlot>(axesIdx, f32vec(xs), f32vec(ys),
                                          f32vec(zs), std::move(cfg));
}

uintptr_t triplot(uint32_t axesIdx, em::val xs, em::val ys) {
    return addPlot<plot::TriplotPlot>(axesIdx, f32vec(xs), f32vec(ys));
}

uintptr_t specgram(uint32_t axesIdx, em::val signal, double fs) {
    plot::SpecgramConfig c; c.sampleRate = float(fs);
    return addPlot<plot::SpecgramPlot>(axesIdx, f32vec(signal), c);
}

uintptr_t spectrum(uint32_t axesIdx, em::val signal, double fs) {
    plot::SpectrumConfig c; c.sampleRate = float(fs);
    return addPlot<plot::SpectrumPlot>(axesIdx, f32vec(signal), c);
}

uintptr_t psd(uint32_t axesIdx, em::val signal, double fs) {
    plot::PsdConfig c; c.sampleRate = float(fs);
    return addPlot<plot::PsdPlot>(axesIdx, f32vec(signal), c);
}

uintptr_t csd(uint32_t axesIdx, em::val xs, em::val ys, double fs) {
    plot::CsdConfig c; c.sampleRate = float(fs);
    return addPlot<plot::CsdPlot>(axesIdx, f32vec(xs), f32vec(ys), c);
}

uintptr_t xcorr(uint32_t axesIdx, em::val xs, em::val ys) {
    return addPlot<plot::XCorrPlot>(axesIdx, f32vec(xs), f32vec(ys));
}

uintptr_t cohere(uint32_t axesIdx, em::val xs, em::val ys, double fs) {
    plot::CohereConfig c; c.sampleRate = float(fs);
    return addPlot<plot::CoherePlot>(axesIdx, f32vec(xs), f32vec(ys), c);
}


/// mpl barbs — wind barbs on a regular grid.
uintptr_t barbs(uint32_t axesIdx, em::val xs, em::val ys,
                em::val us, em::val vs) {
    return addPlot<plot::BarbsPlot>(axesIdx, f32vec(xs), f32vec(ys),
                                    f32vec(us), f32vec(vs),
                                    plot::BarbsConfig{});
}

/// mpl grouped bars — `heights` is a JS array of Float32Arrays
/// (one per series).
uintptr_t groupedBar(uint32_t axesIdx, em::val heights) {
    std::vector<std::vector<float>> hs;
    const size_t n = heights["length"].as<size_t>();
    hs.reserve(n);
    for (size_t i = 0; i < n; ++i) hs.push_back(f32vec(heights[i]));
    return addPlot<plot::GroupedBarPlot>(axesIdx, std::move(hs));
}

/// mpl figimage — RGBA8 pixels (uint32 per px) overlaid on the figure.
uintptr_t figimage(uint32_t axesIdx, em::val pixels, uint32_t w,
                   uint32_t h) {
    std::vector<uint32_t> px;
    const size_t n = pixels["length"].as<size_t>();
    px.resize(n);
    em::val mem = em::val(em::memory_view<uint32_t>(n, px.data()));
    mem.call<void>("set", pixels);
    return addPlot<plot::FigImagePlot>(axesIdx, std::move(px), w, h);
}

/// Chirp signal demo (f0→f1 over duration, xRange in seconds).
uintptr_t chirp(uint32_t axesIdx, double f0, double f1, double duration,
                double xMax) {
    return addPlot<plot::ChirpPlot>(axesIdx, f0, f1, duration,
                                    plot::Range{0.f, float(xMax)});
}

/// mpl bar_label — value labels on bar tops.
uintptr_t barLabel(uint32_t axesIdx, em::val xs, em::val heights,
                   double baseline) {
    return addPlot<plot::BarLabelPlot>(axesIdx, f32vec(xs),
                                       f32vec(heights), float(baseline));
}

/// Orientation indicator overlay (Blender/Paraview-style axis triad).
/// corner: 0=UL 1=UR 2=LL 3=LR; mode: 0=triad 1=cube.
uintptr_t navcube(uint32_t axesIdx, double elevDeg, double azimDeg,
                  uint32_t corner, uint32_t mode) {
    plot::NavCubeConfig cfg;
    cfg.camera = plot::Camera3D::viewInit(float(elevDeg), float(azimDeg));
    cfg.corner = plot::NavCubeCorner(corner & 3);
    cfg.mode = mode ? plot::NavCubeMode::Cube : plot::NavCubeMode::Triad;
    return addPlot<plot::NavCubePlot>(axesIdx, std::move(cfg));
}

/// mpl quiverkey — reference arrow + label for a quiver plot.
/// `quiverHandle` is the uintptr_t returned by quiver() (0 = unscaled).
uintptr_t quiverkey(uint32_t axesIdx, double x, double y, double u,
                    uintptr_t quiverHandle, const std::string& label) {
    const plot::QuiverPlot* ref = nullptr;
    if (quiverHandle)
        ref = dynamic_cast<const plot::QuiverPlot*>(
            reinterpret_cast<const plot::IPlot*>(quiverHandle));
    plot::QuiverKeyPlot::Config cfg;
    cfg.label = label;
    return addPlot<plot::QuiverKeyPlot>(axesIdx, float(x), float(y),
                                        float(u), ref, std::move(cfg));
}

} // namespace volcano::web::detail
#endif // __EMSCRIPTEN__

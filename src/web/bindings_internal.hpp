#pragma once
// src/web/bindings_internal.hpp — shared decls/helpers for the embind
// bindings split across bindings*.cpp (VOLCANO_WEB / __EMSCRIPTEN__).
#ifdef __EMSCRIPTEN__
#include <emscripten/bind.h>

#include "WebBackend.hpp"
#include <volcano/render/Renderer.hpp>
#include <volcano/plot/Plot.hpp>
#include <volcano/plot/Interaction.hpp>
#include <volcano/plot/Events.hpp>
#include <volcano/plot/plots/LinePlot.hpp>
#include <volcano/plot/plots/ScatterPlot.hpp>
#include <volcano/plot/plots/FunctionPlot.hpp>
#include <volcano/plot/plots/BarPlot.hpp>
#include <volcano/plot/plots/HistPlot.hpp>
#include <volcano/plot/plots/PiePlot.hpp>
#include <volcano/plot/plots/HeatmapPlot.hpp>
#include <volcano/plot/plots/SurfacePlot.hpp>
#include <volcano/plot/plots/ErrorbarPlot.hpp>
#include <volcano/plot/plots/StemPlot.hpp>
#include <volcano/plot/plots/StepPlot.hpp>
#include <volcano/plot/plots/ECDFPlot.hpp>
#include <volcano/plot/plots/FillBetweenPlot.hpp>
#include <volcano/plot/plots/BoxPlot.hpp>
#include <volcano/plot/plots/Hist2DPlot.hpp>
#include <volcano/plot/plots/HexbinPlot.hpp>
#include <volcano/plot/plots/QuiverPlot.hpp>
#include <volcano/plot/plots/ContourPlot.hpp>
#include <volcano/plot/plots/PcolormeshPlot.hpp>
#include <volcano/plot/plots/KDEPlot.hpp>
#include <volcano/plot/plots/ViolinPlot.hpp>
#include <volcano/plot/plots/StackPlot.hpp>
#include <volcano/plot/plots/FillPlot.hpp>
#include <volcano/plot/plots/SpyPlot.hpp>
#include <volcano/plot/plots/TripcolorPlot.hpp>
#include <volcano/plot/plots/StreamPlot.hpp>
#include <volcano/plot/plots/MatshowPlot.hpp>
#include <volcano/plot/plots/PcolorfastPlot.hpp>
#include <volcano/plot/plots/BrokenBarHPlot.hpp>
#include <volcano/plot/plots/TriContourPlot.hpp>
#include <volcano/plot/plots/TricontourPlot.hpp>
#include <volcano/plot/plots/NavCubePlot.hpp>
#include <volcano/plot/plots/QuiverKeyPlot.hpp>
#include <volcano/plot/plots/TriplotPlot.hpp>
#include <volcano/plot/plots/SpecgramPlot.hpp>
#include <volcano/plot/plots/SpectrumPlot.hpp>
#include <volcano/plot/plots/PsdPlot.hpp>
#include <volcano/plot/plots/CsdPlot.hpp>
#include <volcano/plot/plots/XCorrPlot.hpp>
#include <volcano/plot/plots/CoherePlot.hpp>
#include <volcano/plot/plots/WireframePlot.hpp>
#include <volcano/plot/plots/TrisurfPlot.hpp>
#include <volcano/plot/plots/Plot3D.hpp>
#include <volcano/plot/plots/Scatter3D.hpp>
#include <volcano/plot/plots/Bar3D.hpp>
#include <volcano/plot/plots/Quiver3D.hpp>
#include <volcano/plot/plots/Errorbar3D.hpp>
#include <volcano/plot/plots/Contour3D.hpp>
#include <volcano/plot/plots/VoxelsPlot.hpp>
#include <volcano/plot/plots/Text3D.hpp>
#include <volcano/plot/plots/BarbsPlot.hpp>
#include <volcano/plot/plots/GroupedBarPlot.hpp>
#include <volcano/plot/plots/FigImagePlot.hpp>
#include <volcano/plot/plots/ChirpPlot.hpp>
#include <volcano/plot/plots/MexicanHatPlot.hpp>
#include <volcano/plot/plots/BarLabelPlot.hpp>
#include <volcano/plot/plots/Axes3DPlot.hpp>
#include <volcano/plot/Colormap.hpp>
#include <volcano/render/Offload.hpp>
#include <volcano/text/TextRenderer.hpp>
#include <algorithm>
#include <limits>
#include <unordered_map>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace volcano;
namespace em = emscripten;

namespace volcano::web::detail {

struct Session {
    web::WebBackend backend;
    render::Renderer renderer{backend};
    plot::Figure figure{1, 1};
};

extern Session g_session;
inline Session& S() { return g_session; }

/// Axes are indexed by insertion order in Figure::allAxes().
inline plot::Axes* targetAxes(uint32_t axesIdx) {
    auto& fig = S().figure;
    auto ax = fig.allAxes();
    if (ax.empty()) return fig.addAxes(0, 0);
    if (axesIdx >= ax.size()) return ax.front();
    return ax[axesIdx];
}

/// A Float32Array view over the WASM heap carries its linear-memory
/// address in byteOffset — directly usable as a C++ pointer.
inline const float* f32Span(em::val arr, size_t& n) {
    n = arr["length"].as<size_t>();
    auto off = static_cast<uintptr_t>(arr["byteOffset"].as<double>());
    return reinterpret_cast<const float*>(off);
}

inline plot::Series2D seriesFrom(em::val xs, em::val ys) {
    size_t nx, ny;
    const float* px = f32Span(xs, nx);
    const float* py = f32Span(ys, ny);
    const size_t n = std::min(nx, ny);
    plot::Series2D s;
    s.points.reserve(n);
    for (size_t i = 0; i < n; ++i)
        s.points.push_back({px[i], py[i]});
    return s;
}

inline std::vector<float> f32vec(em::val arr) {
    size_t n; const float* p = f32Span(arr, n);
    return {p, p + n};
}

/// Register a freshly-built plot on `axesIdx`; returns a JS handle.
template <typename P, typename... Args>
uintptr_t addPlot(uint32_t axesIdx, Args&&... args) {
    auto* ax = targetAxes(axesIdx);
    auto plot = std::make_shared<P>(std::forward<Args>(args)...);
    auto* raw = plot.get();
    ax->addPlot(std::move(plot));
    S().figure.markStale();
    return reinterpret_cast<uintptr_t>(raw);
}

// ── frame / session (bindings.cpp) ──────────────────────────────────
uintptr_t framePtr();
size_t frameLen();
void resize(uint32_t w, uint32_t h);
bool renderNow();
bool renderIfStale();
uint32_t subplot(uint32_t nrows, uint32_t ncols, uint32_t index);
void setInteractive(bool on);
bool dispatchEvent(uint32_t type, double x, double y, int32_t button,
                   double step);

// ── 2D plot creators ────────────────────────────────────────────────
uintptr_t line(uint32_t axesIdx, em::val xs, em::val ys,
               em::val color, double width, const std::string& style);
uintptr_t scatter(uint32_t axesIdx, em::val xs, em::val ys,
                  em::val color);
uintptr_t func(uint32_t axesIdx, const std::string& body,
               double xMin, double xMax, em::val color);
uintptr_t bar(uint32_t axesIdx, em::val heights, em::val labels,
              em::val color);
uintptr_t hist(uint32_t axesIdx, em::val samples, int bins,
               em::val color);
uintptr_t pie(uint32_t axesIdx, em::val values, em::val labels);
uintptr_t heatmap(uint32_t axesIdx, em::val values, uint32_t w,
                  uint32_t h, const std::string& cmapName);
uintptr_t errorbar(uint32_t axesIdx, em::val xs, em::val ys,
                   em::val yerr, em::val color);
uintptr_t stem(uint32_t axesIdx, em::val xs, em::val ys);
uintptr_t step(uint32_t axesIdx, em::val xs, em::val ys,
               const std::string& where);
uintptr_t ecdf(uint32_t axesIdx, em::val samples);
uintptr_t fillBetween(uint32_t axesIdx, em::val xs, em::val y1,
                      em::val y2, em::val color);
uintptr_t boxplot(uint32_t axesIdx, em::val groups);
uintptr_t hist2d(uint32_t axesIdx, em::val xs, em::val ys,
                 uint32_t bins, const std::string& cmapName);
uintptr_t hexbin(uint32_t axesIdx, em::val xs, em::val ys);
uintptr_t quiver(uint32_t axesIdx, em::val xs, em::val ys,
                 em::val us, em::val vs);
uintptr_t contour(uint32_t axesIdx, em::val values, uint32_t w,
                  uint32_t h, uint32_t levels, const std::string& cmapName);
uintptr_t pcolormesh(uint32_t axesIdx, em::val xs, em::val ys,
                     em::val cs, uint32_t nCols, uint32_t nRows);
uintptr_t kde(uint32_t axesIdx, em::val xs, em::val ys,
              const std::string& cmapName);
uintptr_t violin(uint32_t axesIdx, em::val groups, double width,
                 bool showBox, const std::string& color);
uintptr_t stackplot(uint32_t axesIdx, em::val xs, em::val ys);
uintptr_t fill(uint32_t axesIdx, em::val xs, em::val ys,
               const std::string& color);
uintptr_t spy(uint32_t axesIdx, em::val data, uint32_t nrows,
              uint32_t ncols);
uintptr_t tripcolor(uint32_t axesIdx, em::val xs, em::val ys,
                    em::val zs);
uintptr_t streamplot(uint32_t axesIdx, em::val us, em::val vs,
                     uint32_t w, uint32_t h);
uintptr_t matshow(uint32_t axesIdx, em::val data, uint32_t nrows,
                  uint32_t ncols);
uintptr_t pcolorfast(uint32_t axesIdx, em::val C, uint32_t nCols,
                     uint32_t nRows, double x0, double x1, double y0,
                     double y1);
uintptr_t brokenBarh(uint32_t axesIdx, em::val segs);
uintptr_t tricontour(uint32_t axesIdx, em::val xs, em::val ys, em::val zs);
uintptr_t tricontourf(uint32_t axesIdx, em::val xs, em::val ys, em::val zs);
uintptr_t triplot(uint32_t axesIdx, em::val xs, em::val ys);
uintptr_t specgram(uint32_t axesIdx, em::val signal, double fs);
uintptr_t spectrum(uint32_t axesIdx, em::val signal, double fs);
uintptr_t psd(uint32_t axesIdx, em::val signal, double fs);
uintptr_t csd(uint32_t axesIdx, em::val xs, em::val ys, double fs);
uintptr_t xcorr(uint32_t axesIdx, em::val xs, em::val ys);
uintptr_t cohere(uint32_t axesIdx, em::val xs, em::val ys, double fs);
uintptr_t barbs(uint32_t axesIdx, em::val xs, em::val ys,
                em::val us, em::val vs);
uintptr_t groupedBar(uint32_t axesIdx, em::val heights);
uintptr_t figimage(uint32_t axesIdx, em::val pixels, uint32_t w,
                   uint32_t h);
uintptr_t chirp(uint32_t axesIdx, double f0, double f1, double duration,
                double xMax);
uintptr_t barLabel(uint32_t axesIdx, em::val xs, em::val heights,
                   double baseline);
uintptr_t navcube(uint32_t axesIdx, double elevDeg, double azimDeg,
                  uint32_t corner, uint32_t mode);
uintptr_t quiverkey(uint32_t axesIdx, double x, double y, double u,
                    uintptr_t quiverHandle, const std::string& label);

// ── 3D plots ────────────────────────────────────────────────────────
uintptr_t surface(uint32_t axesIdx, em::val values, uint32_t w,
                  uint32_t h, double elevDeg, double azimDeg);
uintptr_t wireframe(uint32_t axesIdx, em::val values, uint32_t w,
                    uint32_t h, double elevDeg, double azimDeg);
uintptr_t trisurf(uint32_t axesIdx, em::val xs, em::val ys, em::val zs,
                  double elevDeg, double azimDeg);
uintptr_t plot3d(uint32_t axesIdx, em::val xs, em::val ys, em::val zs,
                 double elevDeg, double azimDeg);
uintptr_t scatter3d(uint32_t axesIdx, em::val xs, em::val ys, em::val zs,
                    double elevDeg, double azimDeg);
uintptr_t bar3d(uint32_t axesIdx, em::val xs, em::val ys, em::val zs,
                em::val dxs, em::val dys, em::val dzs,
                double elevDeg, double azimDeg);
uintptr_t quiver3d(uint32_t axesIdx, em::val xs, em::val ys, em::val zs,
                   em::val us, em::val vs, em::val ws,
                   double elevDeg, double azimDeg);
uintptr_t errorbar3d(uint32_t axesIdx, em::val xs, em::val ys, em::val zs,
                     em::val zerr, double elevDeg, double azimDeg);
uintptr_t contour3d(uint32_t axesIdx, em::val values, uint32_t w,
                    uint32_t h, bool filled, double elevDeg,
                    double azimDeg);
uintptr_t voxels(uint32_t axesIdx, em::val filled, uint32_t nx,
                 uint32_t ny, uint32_t nz, double elevDeg,
                 double azimDeg);
uintptr_t text3d(uint32_t axesIdx, double x, double y, double z,
                 const std::string& txt, double elevDeg,
                 double azimDeg);
uintptr_t mexicanHat(uint32_t axesIdx, double sigma, double range,
                     double elevDeg, double azimDeg);
uintptr_t tricontour3d(uint32_t axesIdx, em::val xs, em::val ys,
                       em::val zs, double elevDeg, double azimDeg);
uintptr_t tricontourf3d(uint32_t axesIdx, em::val xs, em::val ys,
                        em::val zs, double elevDeg, double azimDeg);

// ── annotations / styling / misc (bindings.cpp) ─────────────────────
void axhline(uint32_t a, double y, em::val color, double width);
void axvline(uint32_t a, double x, em::val color, double width);
void axhspan(uint32_t a, double y1, double y2, em::val color);
void axvspan(uint32_t a, double x1, double x2, em::val color);
void hlines(uint32_t a, em::val ys, double xMin, double xMax,
            em::val color, double width);
void vlines(uint32_t a, em::val xs, double yMin, double yMax,
            em::val color, double width);
void legend(uint32_t a, const std::string& loc);
void colorbar(uint32_t a);
void axesText(uint32_t a, double x, double y, const std::string& txt,
              uint32_t coords);
void setXlim(uint32_t a, double lo, double hi);
void setYlim(uint32_t a, double lo, double hi);
void setXscale(uint32_t a, const std::string& name);
void setYscale(uint32_t a, const std::string& name);
void setTitle(uint32_t a, const std::string& t);
void setXlabel(uint32_t a, const std::string& t);
void setYlabel(uint32_t a, const std::string& t);
void setGrid(uint32_t a, bool on);
void suptitle(const std::string& t);
void setData(uintptr_t handle, em::val xs, em::val ys);
uintptr_t alloc(size_t nbytes);
void free_(uintptr_t p);
void mailbox(uint32_t slot, float v0, float v1, float v2, float v3);

} // namespace volcano::web::detail
#endif // __EMSCRIPTEN__

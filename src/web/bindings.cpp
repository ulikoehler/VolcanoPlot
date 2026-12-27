// src/web/bindings.cpp — embind API for @volcanoplot/web (VOLCANO_WEB)
//
// JS surface (mirrors the native API at the Figure level):
//   const fig = new volcano.Figure();
//   const ax = fig.addAxes(...); ax.plot(x, y, {color: ...});
//   fig.renderIfStale(); const frame = volcano.frameBytes();
//   interpreter.draw(frame)  // JS side walks the op stream
#include "bindings_internal.hpp"

#ifdef __EMSCRIPTEN__
namespace volcano::web::detail {

Session g_session;

uintptr_t framePtr() { return uintptr_t(S().backend.lastFrame().first); }
size_t frameLen() { return S().backend.lastFrame().second; }

void resize(uint32_t w, uint32_t h) { S().backend.resize(w, h); }
bool renderNow() {
    // Renderer reads the canvas extent from the backend each frame.
    S().backend.resetStream();
    S().renderer.prepare(S().figure);
    S().renderer.renderFrame(S().figure);
    return true;
}
bool renderIfStale() {
    if (!S().figure.stale()) return false;
    S().backend.resetStream();
    S().renderer.prepare(S().figure);
    S().renderer.renderFrame(S().figure);
    return true;
}
/// mpl subplot(nrows, ncols, index) — resets the top grid and places an
/// axes at the 1-based cell index. Returns the axesIdx for plot calls.
uint32_t subplot(uint32_t nrows, uint32_t ncols, uint32_t index) {
    auto& fig = S().figure;
    const uint32_t i = index ? index - 1 : 0;
    plot::Axes* created = fig.subplot2grid({nrows, ncols},
        {i / ncols, i % ncols});
    auto all = fig.allAxes();
    for (uint32_t k = 0; k < all.size(); ++k)
        if (all[k] == created) return k;
    return 0;
}

/// Enable mpl-style interaction: button-1 drag pans, scroll zooms
/// (scale-aware) about the cursor. Figure::dispatch does hit-testing,
/// widget routing and legend dragging on its own.
void setInteractive(bool on) {
    auto& nav = S().figure.nav();
    nav.scrollZoom = on;
    const bool panMode = nav.mode() == plot::Navigation::Mode::Pan;
    if (on != panMode) nav.pan();
}

/// Feed a UI event into the figure's mpl-style dispatch. Returns true
/// when the event changed the figure (caller should re-render).
bool dispatchEvent(uint32_t type, double x, double y, int32_t button,
                   double step) {
    auto& fig = S().figure;
    plot::Event e;
    e.type = static_cast<plot::Event::Type>(type);
    e.x = float(x); e.y = float(y);
    e.button = button; e.step = float(step);
    fig.dispatch(std::move(e));
    return fig.stale();
}

// ── reference lines / spans / annotations ───────────────────────────
plot::Color colorOr(em::val v, plot::Color def) {
    if (v.typeOf().as<std::string>() == "string")
        if (auto c = plot::Color::parse(v.as<std::string>())) return *c;
    return def;
}
void axhline(uint32_t a, double y, em::val color, double width) {
    targetAxes(a)->axhline(float(y), colorOr(color, plot::Color::black()),
                           float(width));
    S().figure.markStale();
}
void axvline(uint32_t a, double x, em::val color, double width) {
    targetAxes(a)->axvline(float(x), colorOr(color, plot::Color::black()),
                           float(width));
    S().figure.markStale();
}
void axhspan(uint32_t a, double y1, double y2, em::val color) {
    targetAxes(a)->axhspan(float(y1), float(y2),
        colorOr(color, plot::Color::fromRgba8(200, 200, 200, 128)));
    S().figure.markStale();
}
void axvspan(uint32_t a, double x1, double x2, em::val color) {
    targetAxes(a)->axvspan(float(x1), float(x2),
        colorOr(color, plot::Color::fromRgba8(200, 200, 200, 128)));
    S().figure.markStale();
}
void hlines(uint32_t a, em::val ys, double xMin, double xMax,
            em::val color, double width) {
    targetAxes(a)->hlines(f32vec(ys), float(xMin), float(xMax),
                          colorOr(color, plot::Color::black()),
                          float(width));
    S().figure.markStale();
}
void vlines(uint32_t a, em::val xs, double yMin, double yMax,
            em::val color, double width) {
    targetAxes(a)->vlines(f32vec(xs), float(yMin), float(yMax),
                          colorOr(color, plot::Color::black()),
                          float(width));
    S().figure.markStale();
}
/// mpl ax.legend(loc) — enables the legend box.
void legend(uint32_t a, const std::string& loc) {
    auto& l = targetAxes(a)->legend();
    if (!loc.empty()) l.location = loc;
    S().figure.markStale();
}
/// mpl fig.colorbar() — enables the per-axes colorbar strip.
void colorbar(uint32_t a) {
    targetAxes(a)->style().colorbar.visible = true;
    S().figure.markStale();
}
/// mpl ax.text — coords: 0=data, 1=axes-frac, 2=figure-frac.
void axesText(uint32_t a, double x, double y, const std::string& txt,
          uint32_t coords) {
    static constexpr plot::CoordSystem cs[] = {
        plot::CoordSystem::Data, plot::CoordSystem::Axes,
        plot::CoordSystem::Figure, plot::CoordSystem::Display};
    targetAxes(a)->text(float(x), float(y), txt,
                        cs[std::min(coords, 3u)]);
    S().figure.markStale();
}

// ── axes/figure styling ─────────────────────────────────────────────
void setXlim(uint32_t a, double lo, double hi) {
    targetAxes(a)->setXlim(float(lo), float(hi)); S().figure.markStale();
}
void setYlim(uint32_t a, double lo, double hi) {
    targetAxes(a)->setYlim(float(lo), float(hi)); S().figure.markStale();
}
void setXscale(uint32_t a, const std::string& name) {
    targetAxes(a)->setXscale(name); S().figure.markStale();
}
void setYscale(uint32_t a, const std::string& name) {
    targetAxes(a)->setYscale(name); S().figure.markStale();
}
void setTitle(uint32_t a, const std::string& t) {
    targetAxes(a)->setTitle(t); S().figure.markStale();
}
void setXlabel(uint32_t a, const std::string& t) {
    targetAxes(a)->style().xAxis.label = t; S().figure.markStale();
}
void setYlabel(uint32_t a, const std::string& t) {
    targetAxes(a)->style().yAxis.label = t; S().figure.markStale();
}
void setGrid(uint32_t a, bool on) {
    auto& st = targetAxes(a)->style();
    st.xAxis.grid = st.yAxis.grid = on; S().figure.markStale();
}
void suptitle(const std::string& t) { S().figure.suptitle(t); }

/// In-place data update for a plot handle returned by line()/scatter()
/// (the oscilloscope/ring-buffer path — no plot reallocation).
void setData(uintptr_t handle, em::val xs, em::val ys) {
    size_t nx, ny;
    const float* px = f32Span(xs, nx);
    const float* py = f32Span(ys, ny);
    const size_t n = std::min(nx, ny);
    std::vector<float> x(px, px + n), y(py, py + n);
    auto* p = reinterpret_cast<plot::IPlot*>(handle);
    if (auto* lp = dynamic_cast<plot::LinePlot*>(p)) lp->setData(std::move(x), std::move(y));
    else if (auto* sp = dynamic_cast<plot::ScatterPlot*>(p)) sp->setData(std::move(x), std::move(y));
    S().figure.markStale();
}

/// Allocate nbytes in the WASM heap for JS-side data staging.
/// JS writes a Float32Array over HEAPF32.subarray(ptr/4, ...) then
/// passes the view to line()/scatter() — zero copies.
uintptr_t alloc(size_t nbytes) {
    return reinterpret_cast<uintptr_t>(std::malloc(nbytes));
}
void free_(uintptr_t p) { std::free(reinterpret_cast<void*>(p)); }

/// Mailbox callback target: the JS interpreter calls this after
/// mapAsync with the 4×f32 result; routed to the waiting plot.
void mailbox(uint32_t slot, float v0, float v1, float v2, float v3) {
    static_cast<web::OpGpuServices&>(S().backend.gpu())
        .deliverMailbox(slot, v0, v1, v2, v3);
}

} // namespace volcano::web::detail

using namespace volcano::web::detail;

EMSCRIPTEN_BINDINGS(volcanoplot) {
    em::function("_vp_framePtr", &framePtr);
    em::function("_vp_frameLen", &frameLen);
    em::function("_vp_resize", &resize);
    em::function("_vp_render", &renderNow);
    em::function("_vp_renderIfStale", &renderIfStale);
    em::function("_vp_line",
        +[](uint32_t axesIdx, em::val xs, em::val ys, em::val color,
            double width, const std::string& style) {
            return line(axesIdx, xs, ys, color, width, style);
        });
    em::function("_vp_scatter", &scatter);
    em::function("_vp_alloc", &alloc);
    em::function("_vp_free", &free_);
    em::function("_vp_mailbox", &mailbox);
    em::function("_vp_setData", &setData);
    em::function("_vp_function", &func);
    em::function("_vp_bar", &bar);
    em::function("_vp_hist", &hist);
    em::function("_vp_pie", &pie);
    em::function("_vp_heatmap", &heatmap);
    em::function("_vp_surface", &surface);
    em::function("_vp_errorbar", &errorbar);
    em::function("_vp_stem", &stem);
    em::function("_vp_step", &step);
    em::function("_vp_ecdf", &ecdf);
    em::function("_vp_fillBetween", &fillBetween);
    em::function("_vp_boxplot", &boxplot);
    em::function("_vp_hist2d", &hist2d);
    em::function("_vp_hexbin", &hexbin);
    em::function("_vp_quiver", &quiver);
    em::function("_vp_contour", &contour);
    em::function("_vp_pcolormesh", &pcolormesh);
    em::function("_vp_kde", &kde);
    em::function("_vp_subplot", &subplot);
    em::function("_vp_setInteractive", &setInteractive);
    em::function("_vp_setOffload",
        +[](const std::string& csv) {
            render::OffloadConfig::global().parse(csv);
        });
    em::function("_vp_dispatch", &dispatchEvent);
    em::function("_vp_violin", &violin);
    em::function("_vp_stackplot", &stackplot);
    em::function("_vp_fill", &fill);
    em::function("_vp_spy", &spy);
    em::function("_vp_tripcolor", &tripcolor);
    em::function("_vp_streamplot", &streamplot);
    em::function("_vp_xlim", &setXlim);
    em::function("_vp_ylim", &setYlim);
    em::function("_vp_xscale", &setXscale);
    em::function("_vp_yscale", &setYscale);
    em::function("_vp_title", &setTitle);
    em::function("_vp_xlabel", &setXlabel);
    em::function("_vp_ylabel", &setYlabel);
    em::function("_vp_grid", &setGrid);
    em::function("_vp_suptitle", &suptitle);
    em::function("_vp_matshow", &matshow);
    em::function("_vp_pcolorfast", &pcolorfast);
    em::function("_vp_brokenBarh", &brokenBarh);
    em::function("_vp_tricontour", &tricontour);
    em::function("_vp_tricontourf", &tricontourf);
    em::function("_vp_triplot", &triplot);
    em::function("_vp_specgram", &specgram);
    em::function("_vp_spectrum", &spectrum);
    em::function("_vp_psd", &psd);
    em::function("_vp_csd", &csd);
    em::function("_vp_xcorr", &xcorr);
    em::function("_vp_cohere", &cohere);
    em::function("_vp_wireframe", &wireframe);
    em::function("_vp_trisurf", &trisurf);
    em::function("_vp_axhline", &axhline);
    em::function("_vp_axvline", &axvline);
    em::function("_vp_axhspan", &axhspan);
    em::function("_vp_axvspan", &axvspan);
    em::function("_vp_hlines", &hlines);
    em::function("_vp_vlines", &vlines);
    em::function("_vp_legend", &legend);
    em::function("_vp_colorbar", &colorbar);
    em::function("_vp_text", &axesText);
    em::function("_vp_plot3d", &plot3d);
    em::function("_vp_scatter3d", &scatter3d);
    em::function("_vp_bar3d", &bar3d);
    em::function("_vp_quiver3d", &quiver3d);
    em::function("_vp_errorbar3d", &errorbar3d);
    em::function("_vp_contour3d", &contour3d);
    em::function("_vp_voxels", &voxels);
    em::function("_vp_text3d", &text3d);
    em::function("_vp_barbs", &barbs);
    em::function("_vp_groupedBar", &groupedBar);
    em::function("_vp_figimage", &figimage);
    em::function("_vp_chirp", &chirp);
    em::function("_vp_mexicanHat", &mexicanHat);
    em::function("_vp_barLabel", &barLabel);
    em::function("_vp_tricontour3d", &tricontour3d);
    em::function("_vp_tricontourf3d", &tricontourf3d);
    em::function("_vp_navcube", &navcube);
    em::function("_vp_quiverkey", &quiverkey);
    em::function("_vp_mailboxDest",
        +[](uint32_t slot, uint32_t bytes) -> uintptr_t {
            return S().backend.opGpu().mailboxDest(slot, bytes);
        });
    em::function("_vp_mailboxDone",
        +[](uint32_t slot) { S().backend.opGpu().mailboxDone(slot); });
    em::function("_vp_setMsdfText",
        +[](bool on) { text::setMsdfTextEnabled(on); });
    em::function("_vp_atlasCacheReady",
        +[]() { text::atlasCacheReady(); });
}
#endif // __EMSCRIPTEN__

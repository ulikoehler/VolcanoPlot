#include "bindings_internal.hpp"

#ifdef __EMSCRIPTEN__
namespace volcano::web::detail {

// Forward decls — helpers defined further down.
plot::Point3D min3(const std::vector<float>& a,
                   const std::vector<float>& b,
                   const std::vector<float>& c);
plot::Point3D max3(const std::vector<float>& a,
                   const std::vector<float>& b,
                   const std::vector<float>& c);
std::pair<plot::Point3D, plot::Point3D>
sync3DBox(uint32_t axesIdx, double elevDeg, double azimDeg,
          plot::Point3D dataMin, plot::Point3D dataMax);

/// 3D surface: row-major height grid, camera via mpl viewInit angles.
uintptr_t surface(uint32_t axesIdx, em::val values, uint32_t w,
                  uint32_t h, double elevDeg, double azimDeg) {
    plot::Grid2D g;
    g.values = f32vec(values);
    g.width = w; g.height = h;
    g.xRange = {0, float(w)}; g.yRange = {0, float(h)};
    float vmin = std::numeric_limits<float>::max(),
          vmax = std::numeric_limits<float>::lowest();
    for (float v : g.values) {
        vmin = std::min(vmin, v); vmax = std::max(vmax, v);
    }
    auto cam = plot::Camera3D::viewInit(float(elevDeg), float(azimDeg));
    auto box = sync3DBox(axesIdx, elevDeg, azimDeg,
        {0, 0, vmin}, {float(w), float(h), vmax});
    cam.dataMin = box.first; cam.dataMax = box.second;
    auto* ax = targetAxes(axesIdx);
    auto plot = std::make_shared<plot::SurfacePlot>(std::move(g), cam);
    auto* raw = plot.get();
    ax->addPlot(std::move(plot));
    S().figure.markStale();
    return reinterpret_cast<uintptr_t>(raw);
}

/// 3D wireframe: row-major height grid + viewInit camera.
uintptr_t wireframe(uint32_t axesIdx, em::val values, uint32_t w,
                    uint32_t h, double elevDeg, double azimDeg) {
    plot::Grid2D g;
    g.values = f32vec(values);
    g.width = w; g.height = h;
    g.xRange = {0, float(w)}; g.yRange = {0, float(h)};
    float vmin = std::numeric_limits<float>::max(),
          vmax = std::numeric_limits<float>::lowest();
    for (float v : g.values) {
        vmin = std::min(vmin, v); vmax = std::max(vmax, v);
    }
    auto cam = plot::Camera3D::viewInit(float(elevDeg), float(azimDeg));
    auto box = sync3DBox(axesIdx, elevDeg, azimDeg,
        {0, 0, vmin}, {float(w), float(h), vmax});
    cam.dataMin = box.first; cam.dataMax = box.second;
    auto plot = std::make_shared<plot::WireframePlot>(std::move(g));
    plot->setCamera(cam);
    auto* ax = targetAxes(axesIdx);
    auto* raw = plot.get();
    ax->addPlot(std::move(plot));
    S().figure.markStale();
    return reinterpret_cast<uintptr_t>(raw);
}

/// mpl plot_trisurf: Delaunay-triangulated scattered (x,y,z).
uintptr_t trisurf(uint32_t axesIdx, em::val xs, em::val ys, em::val zs,
                  double elevDeg, double azimDeg) {
    auto x = f32vec(xs), y = f32vec(ys), z = f32vec(zs);
    auto cam = plot::Camera3D::viewInit(float(elevDeg), float(azimDeg));
    auto box = sync3DBox(axesIdx, elevDeg, azimDeg,
                         min3(x, y, z), max3(x, y, z));
    cam.dataMin = box.first; cam.dataMax = box.second;
    auto plot = std::make_shared<plot::TrisurfPlot>(
        std::move(x), std::move(y), std::move(z));
    plot->setCamera(cam);
    auto* ax = targetAxes(axesIdx);
    auto* raw = plot.get();
    ax->addPlot(std::move(plot));
    S().figure.markStale();
    return reinterpret_cast<uintptr_t>(raw);
}

/// Shared registration for 3D plots: attach a viewInit camera, add,
/// return the raw handle.
// Per-axes union of 3D data extents — mpl's Axes3D shares one
// (4,4,3) box normalization across all 3D artists, so every new 3D
// plot widens the box on every existing 3D camera.
std::unordered_map<uint32_t, std::pair<plot::Point3D, plot::Point3D>>
    axes3DBox;

void expandBox(std::pair<plot::Point3D, plot::Point3D>& b,
               plot::Point3D lo, plot::Point3D hi) {
    auto mn = [](float a, float c) { return std::min(a, c); };
    auto mx = [](float a, float c) { return std::max(a, c); };
    b.first = {mn(b.first.x, lo.x), mn(b.first.y, lo.y),
               mn(b.first.z, lo.z)};
    b.second = {mx(b.second.x, hi.x), mx(b.second.y, hi.y),
                mx(b.second.z, hi.z)};
}

/// Expand the per-axes 3D box and (re)sync every 3D camera on it.
/// Also ensures an mpl-style Axes3D box plot exists behind the data.
/// Returns the shared extents.
std::pair<plot::Point3D, plot::Point3D>
sync3DBox(uint32_t axesIdx, double elevDeg, double azimDeg,
          plot::Point3D dataMin, plot::Point3D dataMax) {
    auto* ax = targetAxes(axesIdx);
    auto& box = axes3DBox[axesIdx];
    if (box.first.x == 0.0f && box.second.x == 0.0f &&
        box.first.y == 0.0f && box.second.y == 0.0f &&
        box.first.z == 0.0f && box.second.z == 0.0f) {
        // first 3D plot on this axes
        box = {dataMin, dataMax};
    } else {
        expandBox(box, dataMin, dataMax);
    }
    // mpl Axes3D draws a 3D box (panes, edges, tick labels) behind the
    // data — auto-add one per axes, tracking the shared data box.
    plot::Viewport vr;
    vr.x = {box.first.x, box.second.x};
    vr.y = {box.first.y, box.second.y};
    vr.z = {box.first.z, box.second.z};
    plot::Axes3DPlot* box3d = nullptr;
    for (auto& p : ax->plots())
        if (auto* b = dynamic_cast<plot::Axes3DPlot*>(p.get()))
            box3d = b;
    if (!box3d) {
        auto bp = std::make_shared<plot::Axes3DPlot>(
            plot::Camera3D::viewInit(float(elevDeg), float(azimDeg)), vr);
        bp->zorder = -10;
        box3d = static_cast<plot::Axes3DPlot*>(
            ax->addPlot(std::move(bp)));
    } else {
        box3d->setRange(vr);
    }
    // mpl (4,4,3) box normalization — shared extents across artists.
    for (auto& p : ax->plots())
        if (auto* c = p->camera3D()) {
            c->dataMin = box.first;
            c->dataMax = box.second;
        }
    return box;
}

template <typename P, typename... Args>
uintptr_t add3D(uint32_t axesIdx, double elevDeg, double azimDeg,
                plot::Point3D dataMin, plot::Point3D dataMax,
                Args&&... args) {
    auto plot = std::make_shared<P>(std::forward<Args>(args)...);
    plot->setCamera(
        plot::Camera3D::viewInit(float(elevDeg), float(azimDeg)));
    auto box = sync3DBox(axesIdx, elevDeg, azimDeg, dataMin, dataMax);
    plot->camera3D()->dataMin = box.first;
    plot->camera3D()->dataMax = box.second;
    auto* ax = targetAxes(axesIdx);
    auto* raw = plot.get();
    ax->addPlot(std::move(plot));
    S().figure.markStale();
    return reinterpret_cast<uintptr_t>(raw);
}

/// Min/max of three f32 arrays → camera box extents.
plot::Point3D min3(const std::vector<float>& a,
                   const std::vector<float>& b,
                   const std::vector<float>& c) {
    auto m = [](const std::vector<float>& v) {
        return v.empty() ? 0.0f
            : *std::ranges::min_element(v); };
    return {m(a), m(b), m(c)};
}
plot::Point3D max3(const std::vector<float>& a,
                   const std::vector<float>& b,
                   const std::vector<float>& c) {
    auto m = [](const std::vector<float>& v) {
        return v.empty() ? 0.0f
            : *std::ranges::max_element(v); };
    return {m(a), m(b), m(c)};
}

/// mpl Axes3D.plot — 3D line.
uintptr_t plot3d(uint32_t axesIdx, em::val xs, em::val ys, em::val zs,
                 double elevDeg, double azimDeg) {
    auto x = f32vec(xs), y = f32vec(ys), z = f32vec(zs);
    return add3D<plot::Plot3D>(axesIdx, elevDeg, azimDeg,
        min3(x, y, z), max3(x, y, z),
        std::move(x), std::move(y), std::move(z), plot::Plot3DConfig{});
}

/// mpl Axes3D.scatter — 3D point cloud.
uintptr_t scatter3d(uint32_t axesIdx, em::val xs, em::val ys, em::val zs,
                    double elevDeg, double azimDeg) {
    auto x = f32vec(xs), y = f32vec(ys), z = f32vec(zs);
    return add3D<plot::Scatter3D>(axesIdx, elevDeg, azimDeg,
        min3(x, y, z), max3(x, y, z),
        std::move(x), std::move(y), std::move(z),
        plot::Scatter3DConfig{});
}

/// mpl Axes3D.bar3d — x/y bases, z heights, dx/dy/dz sizes.
uintptr_t bar3d(uint32_t axesIdx, em::val xs, em::val ys, em::val zs,
                em::val dxs, em::val dys, em::val dzs,
                double elevDeg, double azimDeg) {
    auto x = f32vec(xs), y = f32vec(ys), z = f32vec(zs);
    auto dx = f32vec(dxs), dy = f32vec(dys), dz = f32vec(dzs);
    // bar tops = z + dz
    std::vector<float> zt(z.size());
    for (size_t i = 0; i < z.size(); ++i) zt[i] = z[i] + dz[i];
    return add3D<plot::Bar3D>(axesIdx, elevDeg, azimDeg,
        min3(x, y, z), max3(x, y, zt),
        std::move(x), std::move(y), std::move(z),
        std::move(dx), std::move(dy), std::move(dz),
        plot::Bar3DConfig{});
}

/// mpl Axes3D.quiver — 3D vector field.
uintptr_t quiver3d(uint32_t axesIdx, em::val xs, em::val ys, em::val zs,
                   em::val us, em::val vs, em::val ws,
                   double elevDeg, double azimDeg) {
    auto x = f32vec(xs), y = f32vec(ys), z = f32vec(zs);
    auto u = f32vec(us), v = f32vec(vs), w = f32vec(ws);
    std::vector<float> xe(x.size()), ye(y.size()), ze(z.size());
    for (size_t i = 0; i < x.size(); ++i) {
        xe[i] = x[i] + u[i]; ye[i] = y[i] + v[i]; ze[i] = z[i] + w[i];
    }
    return add3D<plot::Quiver3D>(axesIdx, elevDeg, azimDeg,
        min3(x, y, z), max3(xe, ye, ze),
        std::move(x), std::move(y), std::move(z),
        std::move(u), std::move(v), std::move(w),
        plot::Quiver3DConfig{});
}

/// mpl Axes3D.errorbar — points with optional z-error bars (via config).
uintptr_t errorbar3d(uint32_t axesIdx, em::val xs, em::val ys, em::val zs,
                     em::val zerr, double elevDeg, double azimDeg) {
    plot::Errorbar3DConfig cfg;
    cfg.zerrLower = cfg.zerrUpper = f32vec(zerr);
    auto x = f32vec(xs), y = f32vec(ys), z = f32vec(zs);
    std::vector<float> zt(z.size());
    for (size_t i = 0; i < z.size(); ++i)
        zt[i] = z[i] + cfg.zerrUpper[i];
    return add3D<plot::Errorbar3D>(axesIdx, elevDeg, azimDeg,
        min3(x, y, z), max3(x, y, zt),
        std::move(x), std::move(y), std::move(z), std::move(cfg));
}

/// mpl Axes3D.contour / contourf on a z=const projected surface.
uintptr_t contour3d(uint32_t axesIdx, em::val values, uint32_t w,
                    uint32_t h, bool filled, double elevDeg,
                    double azimDeg) {
    plot::Grid2D g;
    g.values = f32vec(values);
    g.width = w; g.height = h;
    g.xRange = {0, float(w)}; g.yRange = {0, float(h)};
    // Enable the mpl (4,4,3) box normalization: project3D collapses
    // everything to a constant point if the data sits far from the
    // orbit target. Same box extents mpl uses for a grid plot.
    float vmin = std::numeric_limits<float>::max(),
          vmax = std::numeric_limits<float>::lowest();
    for (float v : g.values) {
        vmin = std::min(vmin, v); vmax = std::max(vmax, v);
    }
    auto box = sync3DBox(axesIdx, elevDeg, azimDeg,
        {g.xRange.min, g.yRange.min, vmin},
        {g.xRange.max, g.yRange.max, vmax});
    auto mk = [&](auto P) {
        auto* ax = targetAxes(axesIdx);
        auto plot = std::make_shared<decltype(P)>(std::move(P));
        plot->setCamera(plot::Camera3D::viewInit(float(elevDeg),
                                               float(azimDeg)));
        plot->camera3D()->dataMin = box.first;
        plot->camera3D()->dataMax = box.second;
        auto* raw = plot.get();
        ax->addPlot(std::move(plot));
        S().figure.markStale();
        return reinterpret_cast<uintptr_t>(raw);
    };
    // mpl 3D contour/contourf (offset=None) draw each band/line at its
    // own level z and color by the cmap.
    plot::Contour3DConfig cfg;
    cfg.cmap = &plot::Colormap::byName("viridis");
    cfg.levelsAsZ = true;
    if (filled)
        return mk(plot::Contourf3D(std::move(g), std::move(cfg)));
    return mk(plot::Contour3D(std::move(g), std::move(cfg)));
}

/// mpl Axes3D.voxels — binary occupancy grid.
uintptr_t voxels(uint32_t axesIdx, em::val filled, uint32_t nx,
                 uint32_t ny, uint32_t nz, double elevDeg,
                 double azimDeg) {
    std::vector<uint8_t> f;
    const size_t n = filled["length"].as<size_t>();
    f.resize(n);
    em::val mem = em::val(em::memory_view<uint8_t>(n, f.data()));
    mem.call<void>("set", filled);
    return add3D<plot::VoxelsPlot>(axesIdx, elevDeg, azimDeg,
        plot::Point3D{0, 0, 0},
        plot::Point3D{float(nx), float(ny), float(nz)},
        std::move(f), nx, ny, nz, plot::VoxelsConfig{});
}

/// mpl ax.text with 3D coords (single item convenience).
uintptr_t text3d(uint32_t axesIdx, double x, double y, double z,
                 const std::string& txt, double elevDeg,
                 double azimDeg) {
    return add3D<plot::Text3D>(axesIdx, elevDeg, azimDeg,
        plot::Point3D{float(x), float(y), float(z)},
        plot::Point3D{float(x) + 1.0f, float(y) + 1.0f, float(z) + 1.0f},
        float(x), float(y), float(z), txt);
}

/// Mexican-hat (Ricker) 2D surface on a sigma-scaled grid.
uintptr_t mexicanHat(uint32_t axesIdx, double sigma, double range,
                     double elevDeg, double azimDeg) {
    return add3D<plot::MexicanHatPlot>(axesIdx, elevDeg, azimDeg,
        plot::Point3D{-float(range), -float(range), -0.25f},
        plot::Point3D{float(range), float(range), 1.0f},
        float(sigma), plot::Range{-float(range), float(range)},
        plot::Range{-float(range), float(range)});
}

/// mpl Axes3D.tricontour — contour lines on scattered 3D data.
uintptr_t tricontour3d(uint32_t axesIdx, em::val xs, em::val ys,
                       em::val zs, double elevDeg, double azimDeg) {
    auto x = f32vec(xs), y = f32vec(ys), z = f32vec(zs);
    plot::TricontourConfig cfg;
    cfg.cmap = &plot::Colormap::byName("viridis");
    cfg.levelsAsZ = true;
    return add3D<plot::TricontourPlot>(axesIdx, elevDeg, azimDeg,
        min3(x, y, z), max3(x, y, z),
        std::move(x), std::move(y), std::move(z), std::move(cfg));
}

/// mpl Axes3D.tricontourf — filled contours on scattered 3D data.
uintptr_t tricontourf3d(uint32_t axesIdx, em::val xs, em::val ys,
                        em::val zs, double elevDeg, double azimDeg) {
    auto x = f32vec(xs), y = f32vec(ys), z = f32vec(zs);
    plot::TricontourConfig cfg;
    cfg.cmap = &plot::Colormap::byName("viridis");
    cfg.levelsAsZ = true;
    return add3D<plot::TricontourfPlot>(axesIdx, elevDeg, azimDeg,
        min3(x, y, z), max3(x, y, z),
        std::move(x), std::move(y), std::move(z), std::move(cfg));
}

} // namespace volcano::web::detail
#endif // __EMSCRIPTEN__

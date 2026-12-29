// Helper module: 04_images_text
#pragma once
#include <cstdlib>
#include <list>
#include "03_fonts.hpp"
namespace vpbind {
/// mpl `norm=` arg: a Normalize object, a scale-name string
/// ('linear'/'log'/'symlog'/'asinh' — mpl normalize_kwargs scale
/// names), or None (→ nullptr = default linear autoscale).
inline std::shared_ptr<plot::Normalize> normArg(const py::object& o) {
    if (o.is_none()) return nullptr;
    if (py::isinstance<py::str>(o)) {
        auto s = o.cast<std::string>();
        if (s == "linear") return plot::norms::linear();
        if (s == "log") return plot::norms::log();
        if (s == "symlog") return plot::norms::symlog();
        if (s == "asinh") return plot::norms::asinh();
        throw std::invalid_argument(
            "norm must be a Normalize or one of "
            "'linear'/'log'/'symlog'/'asinh'");
    }
    return o.cast<std::shared_ptr<plot::Normalize>>();
}
/// mpl figimage input: (H,W) scalars → cmap-mapped RGBA8, or
/// (H,W,3|4) uint8/float RGB(A) → RGBA8 packed 0xAABBGGRR.
struct RgbaImage { std::vector<uint32_t> px; uint32_t w, h; };
inline RgbaImage toRgbaImage(const py::object& obj, const std::string& cmap,
                      const py::object& vmin, const py::object& vmax) {
    py::array_t<float, py::array::forcecast | py::array::c_style> arr =
        py::array_t<float,
                    py::array::forcecast | py::array::c_style>::ensure(obj);
    if (!arr)
        throw std::invalid_argument("figimage expects an array-like");
    RgbaImage out;
    if (arr.ndim() == 2) {
        // Scalar field → colormap with mpl vmin/vmax normalization.
        auto r = arr.unchecked<2>();
        out.h = uint32_t(r.shape(0)); out.w = uint32_t(r.shape(1));
        float lo = std::numeric_limits<float>::max(),
              hi = std::numeric_limits<float>::lowest();
        for (py::ssize_t j = 0; j < r.shape(0); ++j)
            for (py::ssize_t i = 0; i < r.shape(1); ++i) {
                float v = r(j, i);
                if (std::isfinite(v)) { lo = std::min(lo, v); hi = std::max(hi, v); }
            }
        if (!vmin.is_none()) lo = vmin.cast<float>();
        if (!vmax.is_none()) hi = vmax.cast<float>();
        float span = hi - lo; if (span == 0.0f) span = 1.0f;
        const auto& cm = cmapByName(cmap);
        out.px.resize(size_t(out.w) * out.h);
        auto to8 = [](float v) {
            return uint8_t(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
        };
        for (py::ssize_t j = 0; j < r.shape(0); ++j)
            for (py::ssize_t i = 0; i < r.shape(1); ++i) {
                float t = (r(j, i) - lo) / span;
                auto c = cm.sample(std::clamp(t, 0.0f, 1.0f));
                out.px[size_t(j) * out.w + size_t(i)] =
                    uint32_t(to8(c.r)) | (uint32_t(to8(c.g)) << 8) |
                    (uint32_t(to8(c.b)) << 16) | (uint32_t(to8(c.a)) << 24);
            }
        return out;
    }
    if (arr.ndim() == 3) {
        auto ch = arr.shape(2);
        if (ch != 3 && ch != 4)
            throw std::invalid_argument("image must be (H,W) or (H,W,3|4)");
        auto r = arr.unchecked<3>();
        // uint8 inputs arrive as 0..255 after forcecast; mpl floats are
        // 0..1 — detect by the source dtype kind.
        bool bytes = py::isinstance<py::array>(obj) &&
                     (obj.cast<py::array>().dtype().kind() == 'u' ||
                      obj.cast<py::array>().dtype().kind() == 'i');
        float k = bytes ? 1.0f / 255.0f : 1.0f;
        out.h = uint32_t(r.shape(0)); out.w = uint32_t(r.shape(1));
        out.px.resize(size_t(out.w) * out.h);
        auto ch8 = [&](float v) {
            return uint8_t(std::clamp(v * k, 0.0f, 1.0f) * 255.0f + 0.5f);
        };
        for (py::ssize_t j = 0; j < r.shape(0); ++j)
            for (py::ssize_t i = 0; i < r.shape(1); ++i) {
                uint8_t R = ch8(r(j, i, 0)), G = ch8(r(j, i, 1)),
                        B = ch8(r(j, i, 2));
                uint8_t A = ch == 4 ? ch8(r(j, i, 3)) : 255;
                out.px[size_t(j) * out.w + size_t(i)] =
                    uint32_t(R) | (uint32_t(G) << 8) |
                    (uint32_t(B) << 16) | (uint32_t(A) << 24);
            }
        return out;
    }
    throw std::invalid_argument("figimage expects a 2D or 3D array");
}
/// mpl `imsave` input: float [0,1] or uint8 arrays, 2D (scalar +
/// cmap) or (H,W,3|4). Returns interleaved RGBA8 bytes.
struct RgbaBytes { std::vector<uint8_t> bytes; uint32_t w, h; };
inline RgbaBytes toRgba8Bytes(const py::object& obj, const std::string& cmap,
                       const py::object& vmin, const py::object& vmax,
                       const std::string& origin) {
    auto im = toRgbaImage(obj, cmap, vmin, vmax);
    RgbaBytes out;
    out.w = im.w; out.h = im.h;
    out.bytes.resize(im.px.size() * 4);
    // mpl imsave origin='lower' flips rows so row 0 lands at the bottom.
    for (uint32_t j = 0; j < im.h; ++j) {
        uint32_t dst = origin == "lower" ? im.h - 1 - j : j;
        for (uint32_t i = 0; i < im.w; ++i) {
            uint32_t p = im.px[size_t(j) * im.w + i];
            uint8_t* d = &out.bytes[(size_t(dst) * im.w + i) * 4];
            d[0] = p & 0xFF; d[1] = (p >> 8) & 0xFF;
            d[2] = (p >> 16) & 0xFF; d[3] = (p >> 24) & 0xFF;
        }
    }
    return out;
}
inline plot::Grid2D toGrid2D(const py::object& obj) {
    if (py::isinstance<py::array>(obj)) {
        // mpl imshow: (H,W) scalar or (H,W,3|4) RGB(A).
        auto ndim = obj.cast<py::array>().ndim();
        if (ndim == 3) {
            auto im = toRgbaImage(obj, "viridis", py::none(), py::none());
            plot::Grid2D g;
            g.height = im.h;
            g.width = im.w;
            g.rgba = std::move(im.px);
            g.xRange = {0.0f, float(g.width)};
            g.yRange = {0.0f, float(g.height)};
            return g;
        }
        py::array_t<float, py::array::forcecast | py::array::c_style> f =
            py::array_t<float, py::array::forcecast | py::array::c_style>::ensure(obj);
        if (!f || f.ndim() != 2)
            throw std::invalid_argument("expected a 2D array");
        auto r = f.unchecked<2>();
        plot::Grid2D g;
        g.height = uint32_t(r.shape(0));
        g.width = uint32_t(r.shape(1));
        g.xRange = {0.0f, float(g.width)};
        g.yRange = {0.0f, float(g.height)};
        g.values.resize(size_t(g.width) * g.height);
        for (py::ssize_t j = 0; j < r.shape(0); ++j)
            for (py::ssize_t i = 0; i < r.shape(1); ++i)
                g.values[size_t(j) * g.width + size_t(i)] = r(j, i);
        return g;
    }
    auto rows = obj.cast<std::vector<std::vector<float>>>();
    if (rows.empty() || rows[0].empty())
        throw std::invalid_argument("expected a non-empty 2D array");
    plot::Grid2D g;
    g.height = uint32_t(rows.size());
    g.width = uint32_t(rows[0].size());
    g.xRange = {0.0f, float(g.width)};
    g.yRange = {0.0f, float(g.height)};
    g.values.reserve(size_t(g.width) * g.height);
    for (auto& row : rows) {
        if (row.size() != g.width)
            throw std::invalid_argument("ragged 2D array");
        g.values.insert(g.values.end(), row.begin(), row.end());
    }
    return g;
}
inline plot::Series2D makeSeries(const std::vector<float>& x,
                          const std::vector<float>& y) {
    if (x.size() != y.size())
        throw std::invalid_argument("x and y must have the same length");
    plot::Series2D s;
    s.points.reserve(x.size());
    for (size_t i = 0; i < x.size(); ++i) s.points.push_back({x[i], y[i]});
    return s;
}
/// mpl fmt string "[marker][line][color]" in any order ("ro--", "g^",
/// "b:"). Linestyle tokens are extracted longest-first; every remaining
/// character must be a marker or a single-letter color (each at most
/// once in mpl — here last wins). Throws on unrecognized characters.
inline void applyFmt(plot::Series2D& s, const std::string& fmt) {
    static const std::array<std::string_view, 4> kLineTokens = {
        "--", "-.", "-", ":"};
    std::string rest = fmt;
    bool hasLine = false, hasMarker = false;
    for (auto tok : kLineTokens) {
        if (auto p = rest.find(tok); p != std::string::npos) {
            s.lineStyle = *plot::lineStyleFromString(tok);
            hasLine = true;
            rest.erase(p, tok.size());
            break;
        }
    }
    for (char c : rest) {
        if (auto m = plot::markerFromChar(c)) {
            s.marker = *m; hasMarker = true; continue;
        }
        char cs[2] = {c, '\0'};
        if (auto col = plot::Color::parse(cs)) { s.color = *col; continue; }
        throw std::invalid_argument(
            std::format("unrecognized format string '{}'", fmt));
    }
    // mpl: a marker in fmt without a line token means markers-only
    // (plot(x, y, 'o') draws no connecting line).
    if (hasMarker && !hasLine)
        s.lineStyle = plot::LineStyle::None;
}
/// mpl text coordinate names → CoordSystem ("data", "axes fraction",
/// "figure fraction", "offset points", "display").
inline plot::CoordSystem toCoordSystem(const std::string& name) {
    if (name == "data") return plot::CoordSystem::Data;
    if (name == "axes fraction" || name == "axes points")
        return plot::CoordSystem::Axes;
    if (name == "figure fraction" || name == "figure points")
        return plot::CoordSystem::Figure;
    if (name == "offset points")
        return plot::CoordSystem::OffsetPoints;
    if (name == "display" || name == "figure pixels")
        return plot::CoordSystem::Display;
    throw std::invalid_argument(
        std::format("unknown coordinate system '{}'", name));
}
/// Min/max of three parallel arrays → 3D data Viewport.
inline plot::Viewport range3(const std::vector<float>& x,
                      const std::vector<float>& y,
                      const std::vector<float>& z) {
    plot::Viewport v;
    v.x = {std::numeric_limits<float>::max(),
           std::numeric_limits<float>::lowest()};
    v.y = v.z = v.x;
    auto acc = [](plot::Range& r, const std::vector<float>& a) {
        for (float f : a) {
            if (!std::isfinite(f)) continue;
            r.min = std::min(r.min, f); r.max = std::max(r.max, f);
        }
    };
    acc(v.x, x); acc(v.y, y); acc(v.z, z);
    for (auto* r : {&v.x, &v.y, &v.z})
        if (r->min > r->max) *r = {0, 1};
    return v;
}
/// Min/max over a Grid2D (x/y ranges + z from values).
inline plot::Viewport gridRange3(const plot::Grid2D& g) {
    plot::Viewport v;
    v.x = g.xRange; v.y = g.yRange;
    v.z = {std::numeric_limits<float>::max(),
           std::numeric_limits<float>::lowest()};
    for (float f : g.values) {
        if (!std::isfinite(f)) continue;
        v.z.min = std::min(v.z.min, f); v.z.max = std::max(v.z.max, f);
    }
    if (v.z.min > v.z.max) v.z = {0, 1};
    return v;
}
/// Pooled backend + renderer shared by same-size figures. Vulkan
/// instance/device creation and renderer pipeline init dominate figure
/// setup (~1s), so figures of one size reuse a bundle. All bundles run
/// on the process-wide sharedGpuContext, so a figure can migrate to a
/// different-size bundle on resize and its prepared plot resources
/// stay valid (same device; render passes are format-compatible).
struct PyGpuBundle {
    std::unique_ptr<backend::IBackend> backend;
    std::unique_ptr<render::Renderer> renderer;
};

/// Maximum bundles kept alive in the pool (LRU eviction). Each bundle
/// owns a backend + renderer + its pipelines, so the cap bounds GPU
/// memory per process. `VOLCANO_GPU_BUNDLE_POOL` overrides the default.
inline size_t gpuBundlePoolLimit() {
    static const size_t limit = [] {
        const char* e = std::getenv("VOLCANO_GPU_BUNDLE_POOL");
        if (!e || !*e) return size_t{8};
        char* end = nullptr;
        const auto v = std::strtoull(e, &end, 10);
        // 0 is a valid value: disables pooling (every checkin evicts).
        if (end == e) return size_t{8};
        return static_cast<size_t>(v);
    }();
    return limit;
}

/// Same-size figures share one bundle. The pool holds bundles strongly
/// (bounded LRU): a bundle survives figure teardown so the *next* figure
/// of that size skips backend/pipeline init entirely — the "no reload"
/// path. Eviction only drops the pool's reference; figures still using a
/// bundle keep it alive via their own shared_ptr.
inline std::shared_ptr<PyGpuBundle> gpuBundleFor(uint32_t w,
                                                 uint32_t h) {
    static std::mutex mu;
    static std::list<uint64_t> lru;
    static std::unordered_map<uint64_t, std::shared_ptr<PyGpuBundle>>
        pool;
    std::lock_guard lk(mu);
    const uint64_t key = (uint64_t(w) << 32) | h;
    if (auto it = pool.find(key); it != pool.end()) {
        lru.remove(key);
        lru.push_front(key);
        return it->second;
    }
    auto b = std::make_shared<PyGpuBundle>();
    backend::BackendDesc desc;
    desc.width = w;
    desc.height = h;
    desc.samples = vk::SampleCountFlagBits::e4;
    b->backend =
        backend::createHeadlessBackend(desc, backend::sharedGpuContext());
    b->renderer = std::make_unique<render::Renderer>(*b->backend);
    pool.emplace(key, b);
    lru.push_front(key);
    while (pool.size() > gpuBundlePoolLimit()) {
        pool.erase(lru.back());
        lru.pop_back();
    }
    return b;
}
} // namespace vpbind

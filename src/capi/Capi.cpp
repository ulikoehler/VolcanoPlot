// src/capi/Capi.cpp — stable C ABI over the VolcanoPlot C++ API.
// See include/volcano/capi.h for the contract and threading rules.
#include <volcano/capi.h>

#include <volcano/backend/Backend.hpp>
#include <volcano/compute/Context.hpp>
#include <volcano/compute/Ops.hpp>
#include <volcano/core/CommandBuffer.hpp>
#include <volcano/render/Renderer.hpp>
#include <volcano/plot/Plot.hpp>
#include <volcano/plot/plots/LinePlot.hpp>
#include <volcano/plot/plots/ScatterPlot.hpp>
#include <volcano/plot/plots/FillBetweenPlot.hpp>
#include <volcano/plot/plots/StepPlot.hpp>
#include <volcano/plot/plots/ReferenceLines.hpp>
#include <volcano/plot/plots/ErrorbarPlot.hpp>
#include <volcano/plot/plots/BarPlot.hpp>
#include <volcano/plot/plots/HistPlot.hpp>
#include <volcano/plot/plots/StemPlot.hpp>
#include <volcano/plot/plots/Axes3DPlot.hpp>
#include <volcano/plot/Specialized.hpp>
#include <volcano/plot/Collections.hpp>
#include <volcano/plot/Dates.hpp>
#include <volcano/plot/TicksFormatters.hpp>
#include <volcano/encode/ImageEncoder.hpp>
#include <volcano/encode/VariantEncoder.hpp>
#include "../render/TickLayout.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <new>
#include <algorithm>
#include <list>
#include <span>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

using namespace volcano;

// The opaque typedefs in capi.h are completed here.
struct vp_context {
    backend::BackendDesc desc;
    std::unique_ptr<backend::IBackend> backend;
    std::unique_ptr<render::Renderer> renderer;
    std::shared_ptr<compute::Context> comp;  // lazily created
    std::string lastError;
    vp_result lastCode = VP_OK;
    std::string artistKind;
    size_t artistIndex = 0;
};

struct vp_figure {
    std::unique_ptr<plot::Figure> fig;
    plot::Axes* axes = nullptr;
    vp_axes* defaultAxes = nullptr;
    vp_context* owner = nullptr;   // set by vp_figure_create
};

struct vp_axes {
    vp_figure* figure = nullptr;
    plot::Axes* raw = nullptr;
};

struct vp_cbuf {
    vp_context* owner = nullptr;
    core::Buffer buf;
};

struct vp_artist {
    vp_axes* axes = nullptr;
    plot::IPlot* plot = nullptr;
};

namespace {

/// Backend + renderer pair pooled across vp_context_destroy/create —
/// the C-ABI counterpart of the Python bindings' PyGpuBundle. Backend
/// init (targets, render pass, pipelines) costs ~1 s, so a context of
/// the same size reuses the pair instead of paying it per figure.
/// `renderer` is declared after `backend` so it dies first on eviction
/// (Renderer references the backend's render pass).
struct VpGpuBundle {
    backend::BackendDesc desc;
    std::unique_ptr<backend::IBackend> backend;
    std::unique_ptr<render::Renderer> renderer;
};

/// Max pooled bundles (LRU). `VOLCANO_GPU_BUNDLE_POOL` overrides the
/// default of 8 — same knob as the Python binding pool.
size_t capiBundlePoolLimit() {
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

std::mutex& capiBundleMutex() {
    static std::mutex m;
    return m;
}

using CapiBundlePool =
    std::unordered_map<uint64_t, std::unique_ptr<VpGpuBundle>>;
std::list<uint64_t>& capiBundleLru() {
    static std::list<uint64_t> l;
    return l;
}
CapiBundlePool& capiBundlePool() {
    static CapiBundlePool p;
    return p;
}

uint64_t capiBundleKey(uint32_t w, uint32_t h) {
    return (uint64_t(w) << 32) | h;
}

/// Check out a pooled bundle for (w,h), or nullptr. The caller moves
/// backend/renderer out; the empty shell is erased from the pool.
std::unique_ptr<VpGpuBundle> capiBundleCheckout(uint32_t w, uint32_t h) {
    std::lock_guard lk(capiBundleMutex());
    auto& pool = capiBundlePool();
    auto& lru = capiBundleLru();
    const uint64_t key = capiBundleKey(w, h);
    auto it = pool.find(key);
    if (it == pool.end()) return nullptr;
    lru.remove(key);
    auto b = std::move(it->second);
    pool.erase(it);
    return b;
}

/// Return a bundle to the pool (LRU insert + evict). Only called with
/// both backend and renderer alive — a half-built pair is dropped.
void capiBundleCheckin(std::unique_ptr<VpGpuBundle> b) {
    if (!b || !b->backend || !b->renderer) return;
    std::lock_guard lk(capiBundleMutex());
    auto& pool = capiBundlePool();
    auto& lru = capiBundleLru();
    const uint64_t key = capiBundleKey(b->desc.width, b->desc.height);
    if (pool.count(key)) {
        // Same size checked in twice (shouldn't happen — a live context
        // owns its bundle) — drop the newcomer, keep the pooled one.
        return;
    }
    pool.emplace(key, std::move(b));
    lru.push_front(key);
    while (pool.size() > capiBundlePoolLimit()) {
        pool.erase(lru.back());
        lru.pop_back();
    }
}

vp_result fail(vp_context* ctx, const char* msg, vp_result rc) {
    if (ctx) {
        ctx->lastError = msg ? msg : "";
        ctx->lastCode = rc;
        ctx->artistKind.clear();
        ctx->artistIndex = 0;
    }
    return rc;
}

vp_result failArtist(vp_context* ctx, const char* kind, size_t index,
                     const char* msg, vp_result rc) {
    if (ctx) {
        ctx->lastError = msg ? msg : "";
        ctx->lastCode = rc;
        ctx->artistKind = kind ? kind : "";
        ctx->artistIndex = index;
    }
    return rc;
}

plot::Axes* axesRaw(vp_axes* ax) {
    return ax ? ax->raw : nullptr;
}

vp_axes* figDefault(vp_figure* fig) {
    return fig ? fig->defaultAxes : nullptr;
}

plot::Series2D makeSeries(const float* xs, const float* ys, size_t n,
                          const char* color, float size) {
    plot::Series2D s;
    s.points.reserve(n);
    for (size_t i = 0; i < n; ++i)
        s.points.push_back({xs[i], ys[i]});
    if (color) {
        if (auto c = plot::Color::parse(color)) s.color = *c;
    }
    if (size > 0.0f) s.size = size;
    return s;
}

plot::Series2D makeSeriesD(const double* xs, const double* ys, size_t n,
                           const char* color, const char* label,
                           double x0) {
    plot::Series2D s;
    s.points.reserve(n);
    for (size_t i = 0; i < n; ++i)
        s.points.push_back({float(xs[i] - x0), float(ys[i])});
    if (color) {
        if (auto c = plot::Color::parse(color)) s.color = *c;
    }
    if (label) s.label = label;
    return s;
}

bool validPlotArgs(const float* xs, const float* ys, size_t n) {
    return xs && ys && n > 0;
}

plot::Color parseColorOr(const char* s, plot::Color fallback) {
    if (!s) return fallback;
    // mpl 'none'/'None' → transparent.
    std::string lower(s);
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char ch) { return std::tolower(ch); });
    if (lower == "none") return plot::Color::transparent();
    return plot::Color::parse(s).value_or(fallback);
}

bool finiteArray(const float* p, size_t n) {
    if (!p) return n == 0;
    return std::all_of(p, p + n, [](float v) { return std::isfinite(v); });
}

// ── Compute helpers (templates can't have C linkage) ───────────────

/// Lazily create the shared compute context. May return nullptr when
/// no Vulkan device exists (CPU fallbacks still work).
compute::Context* compCtx(vp_context* ctx) {
    if (!ctx->comp) {
        try { ctx->comp = compute::Context::shared(); }
        catch (...) { ctx->comp.reset(); }
    }
    return ctx->comp.get();
}

/// Device ops require a live GPU compute context and policy != Cpu.
vp_result needGpu(vp_context* ctx, compute::Context*& out) {
    out = compCtx(ctx);
    if (!out || !out->valid() ||
        out->backend() == compute::Backend::Cpu)
        return fail(ctx, "GPU compute unavailable (backend=cpu or no "
                         "Vulkan device)", VP_ERR_BACKEND);
    return VP_OK;
}

template <typename Op, typename Cpu>
vp_result runSpan(vp_context* ctx, Op&& op, Cpu&& cpu) {
    auto* c = compCtx(ctx);
    if (c && op(*c)) return VP_OK;
    if (c && c->backend() == compute::Backend::Gpu)
        return fail(ctx, "GPU compute op failed", VP_ERR_BACKEND);
    if (!c) { cpu(); return VP_OK; }
    // op() returned false under Auto policy: the span op already ran
    // its internal CPU fallback — unreachable, but stay safe.
    cpu();
    return VP_OK;
}

template <typename T>
vp_result compactImpl(vp_context* ctx, const uint32_t* mask, size_t n,
                      size_t ncols, const T* const* cols_in,
                      T* const* cols_out, size_t* kept) {
    if (!ctx || !mask || !cols_in || !cols_out || !kept ||
        ncols == 0 || n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    std::vector<std::span<const T>> inS(ncols);
    std::vector<std::span<T>> outS(ncols);
    for (size_t j = 0; j < ncols; ++j) {
        if (!cols_in[j] || !cols_out[j]) return VP_ERR_INVALID_ARG;
        inS[j] = {cols_in[j], n};
        outS[j] = {cols_out[j], n};
    }
    std::span<const uint32_t> m(mask, n);
    uint32_t k = 0;
    auto* c = compCtx(ctx);
    auto gpu = [&] {
        if constexpr (std::is_same_v<T, float>)
            return compute::compactF32(*c, m, inS, outS, k);
        else
            return compute::compactF64(*c, m, inS, outS, k);
    };
    if (c && gpu()) {
        // ok
    } else if (c && c->backend() == compute::Backend::Gpu) {
        return fail(ctx, "GPU compute op failed", VP_ERR_BACKEND);
    } else {
        std::vector<uint32_t> offs(n + 1);
        k = compute::cpu::compactOffsets(m, offs);
        for (size_t j = 0; j < ncols; ++j)
            compute::cpu::compactApply(inS[j], outS[j], m, offs);
    }
    *kept = k;
    return VP_OK;
}

bool validMetadataPairs(const vp_string_pair* pairs, size_t count,
                        std::map<std::string, std::string>& out,
                        std::string& error) {
    if (count == 0) return true;
    if (!pairs) {
        error = "metadata pointer is null";
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        const vp_string_pair& kv = pairs[i];
        if (!kv.key || kv.key[0] == '\0') {
            error = std::format("metadata key {} is null or empty", i);
            return false;
        }
        if (!kv.value) {
            error = std::format("metadata value {} is null", i);
            return false;
        }
        out[std::string(kv.key)] = std::string(kv.value);
    }
    return true;
}

bool validRgbaColor(const float c[4]) {
    for (float v : {c[0], c[1], c[2], c[3]})
        if (!std::isfinite(v) || v < 0.0f || v > 1.0f) return false;
    return true;
}

bool parseSaveOptions(const vp_save_options* c, const plot::Figure& fig,
                      encode::SaveOptions& out, std::string& error) {
    out = encode::SaveOptions{};
    out.dpi = fig.style().dpi;
    if (!c) return true;
    if (c->struct_size != sizeof(*c)) {
        error = std::format("vp_save_options.struct_size {} does not match {}",
                            c->struct_size, sizeof(*c));
        return false;
    }
    if (!std::isfinite(c->dpi)) {
        error = "save dpi must be finite";
        return false;
    }
    if (c->dpi > 0.0f) out.dpi = c->dpi;
    if (!std::isfinite(c->pad_inches)) {
        error = "save pad_inches must be finite";
        return false;
    }
    if (c->pad_inches >= 0.0f) out.padInches = c->pad_inches;
    if (c->quality < -1 || c->quality > 100) {
        error = "save quality must be in [-1, 100]";
        return false;
    }
    if (c->quality >= 0) out.quality = c->quality;
    if (c->compression_level < -1 || c->compression_level > 9) {
        error = "save compression_level must be in [-1, 9]";
        return false;
    }
    out.compressionLevel = c->compression_level;
    out.transparent = c->transparent != 0;
    out.tight = c->tight != 0;
    switch (c->format) {
        case VP_IMAGE_FORMAT_AUTO: break;
        case VP_IMAGE_FORMAT_PNG: out.format = encode::ImageFormat::Png; break;
        case VP_IMAGE_FORMAT_WEBP: out.format = encode::ImageFormat::Webp; break;
        case VP_IMAGE_FORMAT_BMP: out.format = encode::ImageFormat::Bmp; break;
        case VP_IMAGE_FORMAT_RAW: out.format = encode::ImageFormat::Raw; break;
        case VP_IMAGE_FORMAT_JPEG: out.format = encode::ImageFormat::Jpeg; break;
        case VP_IMAGE_FORMAT_TIFF: out.format = encode::ImageFormat::Tiff; break;
        case VP_IMAGE_FORMAT_PDF: out.format = encode::ImageFormat::Pdf; break;
        case VP_IMAGE_FORMAT_SVG: out.format = encode::ImageFormat::Svg; break;
        case VP_IMAGE_FORMAT_EPS: out.format = encode::ImageFormat::Eps; break;
        case VP_IMAGE_FORMAT_PGF: out.format = encode::ImageFormat::Pgf; break;
        default:
            error = std::format("unknown image format {}", c->format);
            return false;
    }
    if (!validMetadataPairs(c->metadata, c->metadata_count, out.metadata,
                            error))
        return false;
    if (c->has_facecolor) {
        if (!validRgbaColor(c->facecolor)) {
            error = "facecolor components must be finite values in [0, 1]";
            return false;
        }
        out.facecolor = {c->facecolor[0], c->facecolor[1],
                         c->facecolor[2], c->facecolor[3]};
    }
    if (c->has_edgecolor) {
        if (!validRgbaColor(c->edgecolor)) {
            error = "edgecolor components must be finite values in [0, 1]";
            return false;
        }
        out.edgecolor = {c->edgecolor[0], c->edgecolor[1],
                         c->edgecolor[2], c->edgecolor[3]};
    }
    return true;
}

bool parseSaveVariant(const vp_save_variant* v, bool requirePath,
                      encode::SaveVariant& out, std::string& error) {
    out = encode::SaveVariant{};
    if (v->struct_size != sizeof(*v)) {
        error = std::format("vp_save_variant.struct_size {} does not match {}",
                            v->struct_size, sizeof(*v));
        return false;
    }
    if (!std::isfinite(v->scale)) {
        error = "variant scale must be finite";
        return false;
    }
    if (requirePath && (!v->path || v->path[0] == '\0')) {
        error = "file variant requires a non-empty path";
        return false;
    }
    if (v->path) out.path = std::filesystem::path(v->path);
    switch (v->format) {
        case VP_IMAGE_FORMAT_AUTO: break;
        case VP_IMAGE_FORMAT_PNG: out.format = encode::ImageFormat::Png; break;
        case VP_IMAGE_FORMAT_WEBP: out.format = encode::ImageFormat::Webp; break;
        case VP_IMAGE_FORMAT_BMP: out.format = encode::ImageFormat::Bmp; break;
        case VP_IMAGE_FORMAT_RAW: out.format = encode::ImageFormat::Raw; break;
        case VP_IMAGE_FORMAT_JPEG: out.format = encode::ImageFormat::Jpeg; break;
        case VP_IMAGE_FORMAT_TIFF: out.format = encode::ImageFormat::Tiff; break;
        case VP_IMAGE_FORMAT_PDF: out.format = encode::ImageFormat::Pdf; break;
        case VP_IMAGE_FORMAT_SVG: out.format = encode::ImageFormat::Svg; break;
        case VP_IMAGE_FORMAT_EPS: out.format = encode::ImageFormat::Eps; break;
        case VP_IMAGE_FORMAT_PGF: out.format = encode::ImageFormat::Pgf; break;
        default:
            error = std::format("unknown variant image format {}", v->format);
            return false;
    }
    out.scale = v->scale;
    if (v->width) out.width = v->width;
    if (v->height) out.height = v->height;
    switch (v->filter) {
        case VP_RESIZE_FILTER_BILINEAR: out.filter = encode::ResizeFilter::Bilinear; break;
        case VP_RESIZE_FILTER_NEAREST: out.filter = encode::ResizeFilter::Nearest; break;
        case VP_RESIZE_FILTER_BOX: out.filter = encode::ResizeFilter::Box; break;
        case VP_RESIZE_FILTER_HAMMING: out.filter = encode::ResizeFilter::Hamming; break;
        case VP_RESIZE_FILTER_BICUBIC: out.filter = encode::ResizeFilter::Bicubic; break;
        case VP_RESIZE_FILTER_LANCZOS: out.filter = encode::ResizeFilter::Lanczos; break;
        default:
            error = std::format("unknown resize filter {}", v->filter);
            return false;
    }
    if (v->quality < -1 || v->quality > 100) {
        error = "variant quality must be in [-1, 100]";
        return false;
    }
    out.quality = v->quality;
    if (v->compression_level < -1 || v->compression_level > 9) {
        error = "variant compression_level must be in [-1, 9]";
        return false;
    }
    out.compressionLevel = v->compression_level;
    switch (v->backend) {
        case VP_VARIANT_BACKEND_AUTO: out.backend = encode::VariantBackend::Auto; break;
        case VP_VARIANT_BACKEND_CPU: out.backend = encode::VariantBackend::Cpu; break;
        case VP_VARIANT_BACKEND_GPU: out.backend = encode::VariantBackend::Gpu; break;
        default:
            error = std::format("unknown variant backend {}", v->backend);
            return false;
    }
    if (!validMetadataPairs(v->metadata, v->metadata_count, out.metadata,
                            error))
        return false;
    return true;
}

char* copyCString(const std::string& text) {
    char* out = static_cast<char*>(std::malloc(text.size() + 1));
    if (!out) return nullptr;
    std::memcpy(out, text.data(), text.size());
    out[text.size()] = '\0';
    return out;
}

uint8_t* copyBytes(const std::vector<uint8_t>& bytes) {
    if (bytes.empty()) return nullptr;
    uint8_t* out = static_cast<uint8_t*>(std::malloc(bytes.size()));
    if (!out) return nullptr;
    std::memcpy(out, bytes.data(), bytes.size());
    return out;
}

void releaseVariantResults(vp_variant_result* results, size_t count) {
    if (!results) return;
    for (size_t i = 0; i < count; ++i) {
        std::free(results[i].path);
        std::free(results[i].error);
        std::free(results[i].data);
    }
    std::free(results);
}

struct VariantResultsGuard {
    vp_variant_result* results;
    size_t count;

    ~VariantResultsGuard() { releaseVariantResults(results, count); }

    void dismiss() { results = nullptr; }
};

vp_result savefigVariantsImpl(vp_figure* fig,
                              const vp_save_options* options,
                              const vp_save_variant* variants,
                              size_t nvariants, bool toMemory,
                              vp_variant_result** results_out,
                              size_t* results_count_out) {
    if (!fig || !fig->owner || !fig->fig || !fig->owner->renderer ||
        !variants || nvariants == 0 || !results_out || !results_count_out)
        return VP_ERR_INVALID_ARG;
    *results_out = nullptr;
    *results_count_out = 0;
    vp_context* ctx = fig->owner;

    std::vector<encode::SaveVariant> specs;
    encode::SaveOptions base;
    try {
        specs.reserve(nvariants);
        for (size_t i = 0; i < nvariants; ++i) {
            encode::SaveVariant spec;
            std::string error;
            if (!parseSaveVariant(&variants[i], !toMemory, spec, error))
                return fail(ctx, error.c_str(), VP_ERR_INVALID_ARG);
            specs.push_back(std::move(spec));
        }
        std::string error;
        if (!parseSaveOptions(options, *fig->fig, base, error))
            return fail(ctx, error.c_str(), VP_ERR_INVALID_ARG);

        auto native = toMemory
            ? ctx->renderer->savefigVariantsToMemory(*fig->fig, specs, base)
            : ctx->renderer->savefigVariants(*fig->fig, specs, base);
        if (native.size() != nvariants)
            return fail(ctx, "variant result count mismatch",
                        VP_ERR_RENDER);

        auto* results = static_cast<vp_variant_result*>(
            std::calloc(nvariants, sizeof(vp_variant_result)));
        if (!results)
            return fail(ctx, "out of memory", VP_ERR_NOMEM);
        VariantResultsGuard resultsGuard{results, nvariants};
        for (size_t i = 0; i < nvariants; ++i) {
            const auto& src = native[i];
            auto& dst = results[i];
            dst.success = src.success ? 1 : 0;
            dst.width = src.width;
            dst.height = src.height;
            dst.bytes = src.bytes;
            dst.used_gpu = src.usedGpu ? 1 : 0;
            dst.path = copyCString(src.path.string());
            if (!src.error.empty()) dst.error = copyCString(src.error);
            if (toMemory && src.success) dst.data = copyBytes(src.data);
            if (!dst.path || (!src.error.empty() && !dst.error) ||
                (toMemory && src.success && !src.data.empty() && !dst.data))
                return fail(ctx, "out of memory", VP_ERR_NOMEM);
        }
        *results_out = results;
        *results_count_out = nvariants;
        resultsGuard.dismiss();
        return VP_OK;
    } catch (const std::bad_alloc&) {
        return fail(ctx, "out of memory", VP_ERR_NOMEM);
    } catch (const std::exception& e) {
        return fail(ctx, e.what(), VP_ERR_RENDER);
    }
}

vp_result renderFigure(vp_context* ctx, vp_figure* fig) {
    if (!ctx || !ctx->renderer || !ctx->backend || !fig)
        return VP_ERR_INVALID_ARG;
    try {
        ctx->renderer->prepare(*fig->fig);
        ctx->renderer->renderFrame(*fig->fig);
        return VP_OK;
    } catch (const std::exception& e) {
        return fail(ctx, e.what(), VP_ERR_RENDER);
    }
}

} // namespace

extern "C" {

vp_result vp_api_version(uint32_t* major, uint32_t* minor) {
    if (!major || !minor) return VP_ERR_INVALID_ARG;
    *major = VP_API_VERSION_MAJOR;
    *minor = VP_API_VERSION_MINOR;
    return VP_OK;
}

vp_result vp_context_create(vp_context** out,
                            uint32_t width, uint32_t height) {
    if (!out || width == 0 || height == 0)
        return VP_ERR_INVALID_ARG;
    *out = nullptr;
    auto ctx = std::make_unique<vp_context>();
    ctx->desc.width = width;
    ctx->desc.height = height;
    try {
        // Reuse a pooled backend+renderer for this size when available —
        // skips backend/target/pipeline init entirely.
        if (auto b = capiBundleCheckout(width, height)) {
            ctx->backend = std::move(b->backend);
            ctx->renderer = std::move(b->renderer);
        } else {
            // Share the process-wide GPU context so the compute layer
            // and the renderer use one device.
            ctx->backend = backend::createHeadlessBackend(
                ctx->desc, backend::sharedGpuContext());
            if (!ctx->backend) return fail(ctx.get(),
                "no Vulkan device available", VP_ERR_BACKEND);
            ctx->renderer =
                std::make_unique<render::Renderer>(*ctx->backend);
        }
    } catch (const std::exception& e) {
        return fail(ctx.get(), e.what(), VP_ERR_BACKEND);
    }
    *out = ctx.release();
    return VP_OK;
}

void vp_context_destroy(vp_context* ctx) {
    if (ctx) {
        // Return the backend+renderer pair to the pool instead of
        // tearing it down — the next same-size context reuses it.
        // Renderer must stay paired with its backend (it references the
        // backend's render pass), so they are checked in or dropped
        // together. Everything else (compute context, error state)
        // dies with the handle as before.
        if (ctx->backend && ctx->renderer) {
            auto b = std::make_unique<VpGpuBundle>();
            b->desc = ctx->desc;
            b->backend = std::move(ctx->backend);
            b->renderer = std::move(ctx->renderer);
            capiBundleCheckin(std::move(b));
        } else if (ctx->renderer) {
            ctx->renderer.reset();
        }
        delete ctx;
    }
}

const char* vp_last_error(const vp_context* ctx) {
    return ctx ? ctx->lastError.c_str() : "null context";
}

vp_result vp_last_error_ex(const vp_context* ctx, vp_error_info* out) {
    if (!ctx || !out) return VP_ERR_INVALID_ARG;
    if (out->struct_size != sizeof(*out))
        return VP_ERR_INVALID_ARG;
    out->code = ctx->lastCode;
    out->message = ctx->lastError.empty() ? "" : ctx->lastError.c_str();
    out->artist_kind = ctx->artistKind.empty() ? nullptr : ctx->artistKind.c_str();
    out->artist_index = ctx->artistIndex;
    return VP_OK;
}

vp_figure* vp_figure_create(vp_context* ctx) {
    if (!ctx) return nullptr;
    auto* f = new (std::nothrow) vp_figure();
    if (!f) return nullptr;
    f->fig = std::make_unique<plot::Figure>(1, 1);
    f->axes = f->fig->addAxes();
    if (!f->axes) { delete f; return nullptr; }
    f->owner = ctx;
    f->defaultAxes = new (std::nothrow) vp_axes{f, f->axes};
    if (!f->defaultAxes) { delete f; return nullptr; }
    return f;
}

void vp_figure_destroy(vp_context* ctx, vp_figure* fig) {
    (void)ctx;
    if (fig) {
        delete fig->defaultAxes;
        delete fig;
    }
}

vp_axes* vp_figure_default_axes(vp_figure* fig) {
    return figDefault(fig);
}

vp_axes* vp_axes_create(vp_figure* fig) {
    if (!fig || !fig->fig) return nullptr;
    plot::Axes* raw = fig->fig->addAxes();
    if (!raw) return nullptr;
    return new (std::nothrow) vp_axes{fig, raw};
}

void vp_axes_destroy(vp_figure* fig, vp_axes* ax) {
    if (!fig || !fig->fig || !ax) return;
    if (ax == fig->defaultAxes) {
        fig->defaultAxes = nullptr;
        fig->axes = nullptr;
    }
    (void)fig->fig->removeAxes(ax->raw);
    delete ax;
}

vp_result vp_axes_share_x(vp_axes* a, vp_axes* b) {
    if (!axesRaw(a) || !axesRaw(b)) return VP_ERR_INVALID_ARG;
    axesRaw(a)->shareX(*axesRaw(b));
    return VP_OK;
}

vp_result vp_axes_share_y(vp_axes* a, vp_axes* b) {
    if (!axesRaw(a) || !axesRaw(b)) return VP_ERR_INVALID_ARG;
    axesRaw(a)->shareY(*axesRaw(b));
    return VP_OK;
}

vp_result vp_axes_share_z(vp_axes* a, vp_axes* b) {
    if (!axesRaw(a) || !axesRaw(b)) return VP_ERR_INVALID_ARG;
    axesRaw(a)->shareZ(*axesRaw(b));
    return VP_OK;
}

vp_axes* vp_axes_create_fraction(vp_figure* fig, float left, float bottom,
                                 float width, float height) {
    if (!fig || !fig->fig || !std::isfinite(left) || !std::isfinite(bottom) ||
        !std::isfinite(width) || !std::isfinite(height) ||
        width <= 0.0f || height <= 0.0f)
        return nullptr;
    plot::Axes* raw = fig->fig->addAxesFraction(left, bottom, width, height);
    return raw ? new (std::nothrow) vp_axes{fig, raw} : nullptr;
}

vp_axes* vp_axes_create_subplot(vp_figure* fig, uint32_t row, uint32_t col,
                                uint32_t rows, uint32_t cols) {
    if (!fig || !fig->fig || rows == 0 || cols == 0 ||
        row >= rows || col >= cols)
        return nullptr;
    plot::Axes* raw = fig->fig->addAxes(row, col, rows, cols);
    return raw ? new (std::nothrow) vp_axes{fig, raw} : nullptr;
}

vp_result vp_subplots_create(vp_figure* fig, uint32_t rows, uint32_t cols,
                             int sharex, int sharey,
                             vp_axes*** out_axes, size_t* count) {
    if (!fig || !fig->fig || rows == 0 || cols == 0 || !out_axes || !count)
        return VP_ERR_INVALID_ARG;
    *out_axes = nullptr;
    *count = 0;
    try {
        fig->fig->clear();
        if (auto* raw = fig->fig->addAxes()) {
            delete fig->defaultAxes;
            fig->defaultAxes = new (std::nothrow) vp_axes{fig, raw};
            fig->axes = raw;
        }
        // Recreate the requested grid from the figure's top GridSpec.
        auto** arr = static_cast<vp_axes**>(std::calloc(rows * cols, sizeof(vp_axes*)));
        if (!arr) return VP_ERR_NOMEM;
        for (uint32_t r = 0; r < rows; ++r) {
            for (uint32_t c = 0; c < cols; ++c) {
                plot::Axes* raw = fig->fig->addAxes(r, c);
                if (!raw) { std::free(arr); return VP_ERR_NOMEM; }
                arr[r * cols + c] = new (std::nothrow) vp_axes{fig, raw};
                if (!arr[r * cols + c]) { std::free(arr); return VP_ERR_NOMEM; }
            }
        }
        if (sharex) {
            for (uint32_t i = 1; i < rows * cols; ++i)
                arr[i]->raw->shareX(*arr[0]->raw);
        }
        if (sharey) {
            for (uint32_t i = 1; i < rows * cols; ++i)
                arr[i]->raw->shareY(*arr[0]->raw);
        }
        *out_axes = arr;
        *count = rows * cols;
        return VP_OK;
    } catch (const std::exception& e) {
        return fail(fig->owner, e.what(), VP_ERR_NOMEM);
    }
}

void vp_axes_array_destroy(vp_axes** axes) {
    std::free(axes);
}

vp_axes* vp_twinx(vp_figure* fig, vp_axes* parent) {
    if (!fig || !fig->fig || !axesRaw(parent)) return nullptr;
    plot::Axes* raw = fig->fig->twinx(*axesRaw(parent));
    return raw ? new (std::nothrow) vp_axes{fig, raw} : nullptr;
}

vp_axes* vp_twiny(vp_figure* fig, vp_axes* parent) {
    if (!fig || !fig->fig || !axesRaw(parent)) return nullptr;
    plot::Axes* raw = fig->fig->twiny(*axesRaw(parent));
    return raw ? new (std::nothrow) vp_axes{fig, raw} : nullptr;
}

vp_result vp_axes_secondary_x_linear(vp_axes* ax, float scale, float offset) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !std::isfinite(scale) || !std::isfinite(offset) || scale == 0.0f)
        return VP_ERR_INVALID_ARG;
    raw->secondaryXaxis([scale, offset](float v) { return v * scale + offset; },
                        [scale, offset](float v) { return (v - offset) / scale; });
    return VP_OK;
}

vp_result vp_axes_secondary_y_linear(vp_axes* ax, float scale, float offset) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !std::isfinite(scale) || !std::isfinite(offset) || scale == 0.0f)
        return VP_ERR_INVALID_ARG;
    raw->secondaryYaxis([scale, offset](float v) { return v * scale + offset; },
                        [scale, offset](float v) { return (v - offset) / scale; });
    return VP_OK;
}

vp_axes* vp_inset_axes(vp_figure* fig, vp_axes* parent,
                       float x, float y, float w, float h) {
    if (!fig || !fig->fig || !axesRaw(parent) ||
        !std::isfinite(x) || !std::isfinite(y) ||
        !std::isfinite(w) || !std::isfinite(h) ||
        w <= 0.0f || h <= 0.0f)
        return nullptr;
    plot::Axes* raw = fig->fig->insetAxes(*axesRaw(parent), x, y, w, h);
    return raw ? new (std::nothrow) vp_axes{fig, raw} : nullptr;
}

vp_result vp_indicate_inset_zoom(vp_axes* parent, vp_axes* inset) {
    if (!axesRaw(parent) || !axesRaw(inset)) return VP_ERR_INVALID_ARG;
    axesRaw(parent)->indicateInsetZoom(*axesRaw(inset));
    return VP_OK;
}

vp_result vp_indicate_inset(vp_axes* parent, float x0, float y0,
                            float x1, float y1, vp_axes* inset_or_null) {
    plot::Axes* raw = axesRaw(parent);
    if (!raw || !std::isfinite(x0) || !std::isfinite(y0) ||
        !std::isfinite(x1) || !std::isfinite(y1))
        return VP_ERR_INVALID_ARG;
    raw->indicateInset(x0, y0, x1, y1,
                       inset_or_null ? axesRaw(inset_or_null) : nullptr);
    return VP_OK;
}

vp_result vp_axes_plot_line(vp_axes* ax,
                            const float* xs, const float* ys, size_t n,
                            const char* color) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !validPlotArgs(xs, ys, n))
        return VP_ERR_INVALID_ARG;
    if (color && !plot::Color::parse(color)) {
        if (ax && ax->figure && ax->figure->owner)
            return failArtist(ax->figure->owner, "line", raw->plots().size(),
                              "invalid line color", VP_ERR_INVALID_ARG);
        return VP_ERR_INVALID_ARG;
    }
    try {
        auto s = makeSeries(xs, ys, n, color, 0.0f);
        s.marker = plot::MarkerStyle::None;
        raw->addPlot(std::make_unique<plot::LinePlot>(std::move(s)));
        return VP_OK;
    } catch (const std::exception& e) {
        if (ax && ax->figure && ax->figure->owner)
            return failArtist(ax->figure->owner, "line", raw->plots().size(), e.what(), VP_ERR_NOMEM);
        return VP_ERR_NOMEM;
    }
}

vp_result vp_axes_plot_line_d(vp_axes* ax,
                              const double* xs, const double* ys, size_t n,
                              const char* color, const char* label,
                              double x0) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !xs || !ys || n == 0)
        return VP_ERR_INVALID_ARG;
    if (color && !plot::Color::parse(color)) {
        if (ax && ax->figure && ax->figure->owner)
            return failArtist(ax->figure->owner, "line_d", raw->plots().size(),
                              "invalid line color", VP_ERR_INVALID_ARG);
        return VP_ERR_INVALID_ARG;
    }
    try {
        auto s = makeSeriesD(xs, ys, n, color, label, x0);
        s.marker = plot::MarkerStyle::None;
        raw->addPlot(std::make_unique<plot::LinePlot>(std::move(s)));
        return VP_OK;
    } catch (const std::exception& e) {
        if (ax && ax->figure && ax->figure->owner)
            return failArtist(ax->figure->owner, "line_d", raw->plots().size(), e.what(), VP_ERR_NOMEM);
        return VP_ERR_NOMEM;
    }
}

vp_result vp_axes_plot_scatter(vp_axes* ax,
                               const float* xs, const float* ys, size_t n,
                               const char* color, float size) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !validPlotArgs(xs, ys, n))
        return VP_ERR_INVALID_ARG;
    if (color && !plot::Color::parse(color)) {
        if (ax && ax->figure && ax->figure->owner)
            return failArtist(ax->figure->owner, "scatter", raw->plots().size(),
                              "invalid scatter color", VP_ERR_INVALID_ARG);
        return VP_ERR_INVALID_ARG;
    }
    try {
        auto s = makeSeries(xs, ys, n, color, size);
        s.marker = plot::MarkerStyle::Circle;
        raw->addPlot(std::make_unique<plot::ScatterPlot>(std::move(s)));
        return VP_OK;
    } catch (const std::exception& e) {
        if (ax && ax->figure && ax->figure->owner)
            return failArtist(ax->figure->owner, "scatter", raw->plots().size(), e.what(), VP_ERR_NOMEM);
        return VP_ERR_NOMEM;
    }
}

// struct_size-versioned style structs: v1 callers pass the size of the
// struct before the appended v2 fields; v2 callers pass sizeof(current).
// Anything smaller than the v1 size or larger than the current size is
// rejected. `v2` is true only when the caller supplied the full v2 size.
#define VP_STYLE_SIZE_CHECK(style, v1off)                                     \
    ((style) && ((style)->struct_size < (v1off) ||                            \
                 (style)->struct_size > sizeof(*(style))))
#define VP_STYLE_V2(style)                                                    \
    ((style) && (style)->struct_size >= sizeof(*(style)))

vp_result vp_axes_plot_line_styled(vp_axes* ax,
                                   const float* xs, const float* ys, size_t n,
                                   const vp_line_style* style) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !validPlotArgs(xs, ys, n) || !finiteArray(xs, n) ||
        !finiteArray(ys, n))
        return VP_ERR_INVALID_ARG;
    if (VP_STYLE_SIZE_CHECK(style, offsetof(vp_line_style, markersize)))
        return VP_ERR_INVALID_ARG;
    const bool v2 = VP_STYLE_V2(style);
    try {
        plot::Series2D s = makeSeries(xs, ys, n,
            style ? style->color : nullptr,
            style ? style->linewidth : 0.0f);
        s.label = style && style->label ? style->label : "";
        s.marker = plot::MarkerStyle::None;
        s.alpha = style ? (style->alpha > 0.0f ? style->alpha : 1.0f) : 1.0f;
        s.lineWidth = (style && style->linewidth > 0.0f)
                          ? style->linewidth : -1.0f;
        if (v2 && style->markersize > 0.0f) s.size = style->markersize;
        if (style && style->linestyle) {
            if (auto ls = plot::lineStyleFromString(style->linestyle))
                s.lineStyle = *ls;
            else s.lineStyle = plot::LineStyle::Solid;
        }
        if (style && style->marker) s.setMarker(style->marker);
        auto lp = std::make_unique<plot::LinePlot>(std::move(s));
        if (v2 && style->clip_on >= 0) lp->clipOn = style->clip_on != 0;
        raw->addPlot(std::move(lp));
        return VP_OK;
    } catch (const std::exception& e) {
        if (ax && ax->figure && ax->figure->owner)
            return fail(ax->figure->owner, e.what(), VP_ERR_NOMEM);
        return VP_ERR_NOMEM;
    }
}

vp_result vp_axes_plot_scatter_styled(vp_axes* ax,
                                      const float* xs, const float* ys, size_t n,
                                      const vp_scatter_style* style) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !validPlotArgs(xs, ys, n) || !finiteArray(xs, n) ||
        !finiteArray(ys, n))
        return VP_ERR_INVALID_ARG;
    if (VP_STYLE_SIZE_CHECK(style, offsetof(vp_scatter_style, point_colors)))
        return VP_ERR_INVALID_ARG;
    const bool v2 = VP_STYLE_V2(style);
    try {
        plot::Series2D s = makeSeries(xs, ys, n,
            style ? style->color : nullptr,
            style ? style->size : 0.0f);
        s.label = style && style->label ? style->label : "";
        s.marker = plot::MarkerStyle::Circle;
        s.alpha = style ? (style->alpha > 0.0f ? style->alpha : 1.0f) : 1.0f;
        if (style && style->facecolor) {
            auto c = plot::Color::parse(style->facecolor);
            if (!c) return VP_ERR_INVALID_ARG;
            s.markerFaceColor = *c;
        }
        if (style && style->edgecolor) {
            auto c = plot::Color::parse(style->edgecolor);
            if (!c) return VP_ERR_INVALID_ARG;
            s.markerEdgeColor = *c;
        }
        if (style && style->edgewidth > 0.0f) s.markerEdgeWidth = style->edgewidth;
        if (style && style->marker) s.setMarker(style->marker);
        auto sp = std::make_unique<plot::ScatterPlot>(std::move(s));
        if (v2) {
            if (style->point_colors) {
                sp->colors_.reserve(n);
                for (size_t i = 0; i < n; ++i) {
                    const char* pc = style->point_colors[i];
                    auto c = pc ? plot::Color::parse(pc) : std::nullopt;
                    if (!c) return VP_ERR_INVALID_ARG;
                    sp->colors_.push_back(*c);
                }
            }
            if (style->clip_on >= 0) sp->clipOn = style->clip_on != 0;
        }
        raw->addPlot(std::move(sp));
        return VP_OK;
    } catch (const std::exception& e) {
        if (ax && ax->figure && ax->figure->owner)
            return fail(ax->figure->owner, e.what(), VP_ERR_NOMEM);
        return VP_ERR_NOMEM;
    }
}

vp_artist* vp_axes_plot_line_handle(vp_axes* ax,
                                    const float* xs, const float* ys, size_t n,
                                    const vp_line_style* style) {
    if (vp_axes_plot_line_styled(ax, xs, ys, n, style) != VP_OK) return nullptr;
    plot::Axes* raw = axesRaw(ax);
    auto* p = raw->plots().empty() ? nullptr : raw->plots().back().get();
    auto* h = new (std::nothrow) vp_artist{ax, p};
    return h;
}

vp_artist* vp_axes_plot_scatter_handle(vp_axes* ax,
                                       const float* xs, const float* ys, size_t n,
                                       const vp_scatter_style* style) {
    if (vp_axes_plot_scatter_styled(ax, xs, ys, n, style) != VP_OK) return nullptr;
    plot::Axes* raw = axesRaw(ax);
    auto* p = raw->plots().empty() ? nullptr : raw->plots().back().get();
    auto* h = new (std::nothrow) vp_artist{ax, p};
    return h;
}

vp_result vp_axes_fill_between(vp_axes* ax,
                               const float* x, const float* y1,
                               const float* y2, size_t n,
                               const char* color, const char* label) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !x || !y1 || n == 0 || !finiteArray(x, n) ||
        !finiteArray(y1, n) || (y2 && !finiteArray(y2, n)))
        return VP_ERR_INVALID_ARG;
    try {
        std::vector<float> xv(x, x+n), a(y1, y1+n);
        plot::FillBetweenPlot* p = nullptr;
        if (y2) {
            std::vector<float> b(y2, y2+n);
            auto q = std::make_shared<plot::FillBetweenPlot>(
                xv, a, b, parseColorOr(color, plot::Color::blue()));
            p = q.get();
            raw->addPlot(q);
        } else {
            auto q = std::make_shared<plot::FillBetweenPlot>(
                xv, a, parseColorOr(color, plot::Color::blue()));
            p = q.get();
            raw->addPlot(q);
        }
        p->setLabel(label ? label : "");
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_plot_line(vp_figure* fig,
                       const float* xs, const float* ys, size_t n,
                       const char* color) {
    return vp_axes_plot_line(fig ? figDefault(fig) : nullptr, xs, ys, n, color);
}

vp_result vp_plot_line_d(vp_figure* fig,
                         const double* xs, const double* ys, size_t n,
                         const char* color, const char* label,
                         double x0) {
    return vp_axes_plot_line_d(fig ? figDefault(fig) : nullptr,
                               xs, ys, n, color, label, x0);
}

vp_result vp_plot_scatter(vp_figure* fig,
                          const float* xs, const float* ys, size_t n,
                          const char* color, float size) {
    return vp_axes_plot_scatter(fig ? figDefault(fig) : nullptr,
                                xs, ys, n, color, size);
}

vp_result vp_axes_set_title(vp_axes* ax, const char* text) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw) return VP_ERR_INVALID_ARG;
    raw->setTitle(text ? text : "");
    return VP_OK;
}

vp_result vp_axes_set_xlabel(vp_axes* ax, const char* text) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw) return VP_ERR_INVALID_ARG;
    raw->style().xAxis.label = text ? text : "";
    raw->touch();
    return VP_OK;
}

vp_result vp_axes_set_ylabel(vp_axes* ax, const char* text) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw) return VP_ERR_INVALID_ARG;
    raw->style().yAxis.label = text ? text : "";
    raw->touch();
    return VP_OK;
}

vp_result vp_axes_set_grid(vp_axes* ax, int axis_mask,
                           const char* which, int on) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (axis_mask & ~3) != 0 || axis_mask == 0) return VP_ERR_INVALID_ARG;
    const char* w = which ? which : "major";
    if (std::strcmp(w, "major") != 0 && std::strcmp(w, "minor") != 0 &&
        std::strcmp(w, "both") != 0)
        return VP_ERR_INVALID_ARG;
    raw->grid(on != 0, w, axis_mask == 3 ? "both" :
             (axis_mask == 1 ? "x" : "y"));
    return VP_OK;
}

vp_result vp_axes_set_grid_style(vp_axes* ax, const char* which,
                                 const char* color, float width,
                                 const char* linestyle) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !which || width < 0.0f || !std::isfinite(width))
        return VP_ERR_INVALID_ARG;
    bool minor = std::strcmp(which, "minor") == 0;
    bool both = std::strcmp(which, "both") == 0;
    if (std::strcmp(which, "major") != 0 && !minor && !both)
        return VP_ERR_INVALID_ARG;
    std::optional<plot::Color> parsed;
    if (color) {
        parsed = plot::Color::parse(color);
        if (!parsed) return VP_ERR_INVALID_ARG;
    }
    if (!minor || both) {
        if (parsed) {
            raw->style().xAxis.gridColor = *parsed;
            raw->style().yAxis.gridColor = *parsed;
        }
        raw->style().xAxis.gridLineWidth = width;
        raw->style().yAxis.gridLineWidth = width;
        if (linestyle) raw->style().xAxis.gridLineStyle = linestyle;
    }
    if (minor || both) {
        if (parsed) {
            raw->style().xAxis.minorGridColor = *parsed;
            raw->style().yAxis.minorGridColor = *parsed;
        }
        raw->style().xAxis.minorGridLineWidth = width;
        raw->style().yAxis.minorGridLineWidth = width;
        if (linestyle) {
            raw->style().xAxis.minorGridLineStyle = linestyle;
            raw->style().yAxis.minorGridLineStyle = linestyle;
        }
    }
    raw->touch();
    return VP_OK;
}

vp_result vp_axes_set_legend(vp_axes* ax, int on) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw) return VP_ERR_INVALID_ARG;
    raw->style().legend.visible = on != 0;
    raw->touch();
    return VP_OK;
}

vp_result vp_axes_set_legend_loc(vp_axes* ax, const char* loc) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw) return VP_ERR_INVALID_ARG;
    if (loc) raw->style().legend.location = loc;
    raw->touch();
    return VP_OK;
}

vp_result vp_set_title(vp_figure* fig, const char* text) {
    return vp_axes_set_title(fig ? figDefault(fig) : nullptr, text);
}

vp_result vp_set_xlabel(vp_figure* fig, const char* text) {
    return vp_axes_set_xlabel(fig ? figDefault(fig) : nullptr, text);
}

vp_result vp_set_ylabel(vp_figure* fig, const char* text) {
    return vp_axes_set_ylabel(fig ? figDefault(fig) : nullptr, text);
}

vp_result vp_set_grid(vp_figure* fig, int on) {
    return vp_axes_set_grid(fig ? figDefault(fig) : nullptr, 3, "major", on);
}

vp_result vp_set_legend(vp_figure* fig, int on) {
    return vp_axes_set_legend(fig ? figDefault(fig) : nullptr, on);
}

vp_result vp_set_legend_loc(vp_figure* fig, const char* loc) {
    return vp_axes_set_legend_loc(fig ? figDefault(fig) : nullptr, loc);
}

vp_result vp_axes_set_xlim(vp_axes* ax, float lo, float hi) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !std::isfinite(lo) || !std::isfinite(hi) || lo == hi)
        return VP_ERR_INVALID_ARG;
    raw->setXlim(lo, hi);
    return VP_OK;
}

vp_result vp_axes_set_ylim(vp_axes* ax, float lo, float hi) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !std::isfinite(lo) || !std::isfinite(hi) || lo == hi)
        return VP_ERR_INVALID_ARG;
    raw->setYlim(lo, hi);
    return VP_OK;
}

vp_result vp_axes_set_xlim_d(vp_axes* ax, double lo, double hi) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !std::isfinite(lo) || !std::isfinite(hi) ||
        lo == hi || float(lo) == 0.0f && lo != 0.0 || std::isinf(float(lo)) ||
        std::isinf(float(hi)))
        return VP_ERR_INVALID_ARG;
    raw->setXlim(float(lo), float(hi));
    return VP_OK;
}

vp_result vp_axes_set_ylim_d(vp_axes* ax, double lo, double hi) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !std::isfinite(lo) || !std::isfinite(hi) ||
        lo == hi || std::isinf(float(lo)) || std::isinf(float(hi)))
        return VP_ERR_INVALID_ARG;
    raw->setYlim(float(lo), float(hi));
    return VP_OK;
}

vp_result vp_axes_set_xbound(vp_axes* ax, int has_lo, double lo,
                             int has_hi, double hi) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (!has_lo && !has_hi)) return VP_ERR_INVALID_ARG;
    std::optional<float> l = has_lo ? std::optional<float>(float(lo)) : std::nullopt;
    std::optional<float> h = has_hi ? std::optional<float>(float(hi)) : std::nullopt;
    if ((l && (!std::isfinite(*l))) || (h && (!std::isfinite(*h))))
        return VP_ERR_INVALID_ARG;
    raw->setXbound(l, h);
    return VP_OK;
}

vp_result vp_axes_set_ybound(vp_axes* ax, int has_lo, double lo,
                             int has_hi, double hi) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (!has_lo && !has_hi)) return VP_ERR_INVALID_ARG;
    std::optional<float> l = has_lo ? std::optional<float>(float(lo)) : std::nullopt;
    std::optional<float> h = has_hi ? std::optional<float>(float(hi)) : std::nullopt;
    if ((l && !std::isfinite(*l)) || (h && !std::isfinite(*h)))
        return VP_ERR_INVALID_ARG;
    raw->setYbound(l, h);
    return VP_OK;
}

vp_result vp_axes_set_xscale(vp_axes* ax, const char* scale) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !scale) return VP_ERR_INVALID_ARG;
    if (std::strcmp(scale,"linear") && std::strcmp(scale,"log") &&
        std::strcmp(scale,"symlog") && std::strcmp(scale,"logit") &&
        std::strcmp(scale,"asinh") && std::strcmp(scale,"mercator"))
        return VP_ERR_INVALID_ARG;
    raw->setXscale(scale);
    return VP_OK;
}

vp_result vp_axes_set_yscale(vp_axes* ax, const char* scale) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !scale) return VP_ERR_INVALID_ARG;
    if (std::strcmp(scale,"linear") && std::strcmp(scale,"log") &&
        std::strcmp(scale,"symlog") && std::strcmp(scale,"logit") &&
        std::strcmp(scale,"asinh") && std::strcmp(scale,"mercator"))
        return VP_ERR_INVALID_ARG;
    raw->setYscale(scale);
    return VP_OK;
}

vp_result vp_axes_set_zscale(vp_axes* ax, const char* scale) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !scale) return VP_ERR_INVALID_ARG;
    if (std::strcmp(scale,"linear") && std::strcmp(scale,"log") &&
        std::strcmp(scale,"symlog") && std::strcmp(scale,"logit") &&
        std::strcmp(scale,"asinh") && std::strcmp(scale,"mercator"))
        return VP_ERR_INVALID_ARG;
    raw->setZscale(scale);
    return VP_OK;
}

vp_result vp_axes_set_logx(vp_axes* ax, int on) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw) return VP_ERR_INVALID_ARG;
    raw->setLogX(on != 0);
    return VP_OK;
}

vp_result vp_axes_set_logy(vp_axes* ax, int on) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw) return VP_ERR_INVALID_ARG;
    raw->setLogY(on != 0);
    return VP_OK;
}

vp_result vp_axes_invert_x(vp_axes* ax) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw) return VP_ERR_INVALID_ARG;
    raw->invertXAxis();
    return VP_OK;
}

vp_result vp_axes_invert_y(vp_axes* ax) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw) return VP_ERR_INVALID_ARG;
    raw->invertYAxis();
    return VP_OK;
}

vp_result vp_axes_set_margins(vp_axes* ax, float x, float y) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !std::isfinite(x) || x < 0.0f || (y >= 0.0f && !std::isfinite(y)))
        return VP_ERR_INVALID_ARG;
    raw->margins(x, y);
    return VP_OK;
}

vp_result vp_axes_set_zlim(vp_axes* ax, double lo, double hi) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !std::isfinite(lo) || !std::isfinite(hi)) return VP_ERR_INVALID_ARG;
    raw->setZlim(static_cast<float>(lo), static_cast<float>(hi));
    for (auto& p : raw->plots())
        if (auto* box = dynamic_cast<plot::Axes3DPlot*>(p.get())) {
            auto range = box->range();
            range.z = {static_cast<float>(lo), static_cast<float>(hi)};
            box->setRange(range, box->manualX(), box->manualY(), true);
        }
    return VP_OK;
}

vp_result vp_axes_set_zmargin(vp_axes* ax, float margin) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !std::isfinite(margin) || margin < 0.0f) return VP_ERR_INVALID_ARG;
    raw->setZMargin(margin);
    return VP_OK;
}

vp_result vp_axes_set_pane_color(vp_axes* ax, int axis, const char* color) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || axis < 0 || axis > 2 || !color) return VP_ERR_INVALID_ARG;
    auto parsedOpt = plot::Color::parse(color);
    if (!parsedOpt) return VP_ERR_INVALID_ARG;
    plot::Color parsed = *parsedOpt;
    for (auto& p : raw->plots())
        if (auto* box = dynamic_cast<plot::Axes3DPlot*>(p.get()))
            box->setPaneColor(axis, parsed);
    return VP_OK;
}

vp_result vp_axes_mouse_init(vp_axes* ax, int rotate) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw) return VP_ERR_INVALID_ARG;
    raw->mouseInit(rotate != 0);
    return VP_OK;
}

vp_result vp_set_xlim(vp_figure* fig, float lo, float hi) {
    return vp_axes_set_xlim(fig ? figDefault(fig) : nullptr, lo, hi);
}

vp_result vp_set_ylim(vp_figure* fig, float lo, float hi) {
    return vp_axes_set_ylim(fig ? figDefault(fig) : nullptr, lo, hi);
}

vp_result vp_axes_date(vp_axes* ax, int axis) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (axis != 0 && axis != 1)) return VP_ERR_INVALID_ARG;
    if (axis == 0) raw->xaxis_date(); else raw->yaxis_date();
    return VP_OK;
}

vp_result vp_axes_set_datetime_converter(vp_axes* ax, int axis,
                                         double epoch_offset_days) {
    (void)epoch_offset_days;
    return vp_axes_date(ax, axis);
}

vp_result vp_axes_set_date_epoch(vp_axes* ax, int axis,
                                 const char* iso8601) {
    (void)iso8601;
    return vp_axes_date(ax, axis);
}

vp_result vp_axes_set_date_formatter(vp_axes* ax, int axis,
                                     const char* fmt) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (axis != 0 && axis != 1) || !fmt || !*fmt)
        return VP_ERR_INVALID_ARG;
    auto f = std::make_shared<plot::dates::DateFormatter>(fmt);
    if (axis == 0) raw->setXFormatter(f); else raw->setYFormatter(f);
    return VP_OK;
}

vp_result vp_axes_set_auto_date_formatter(vp_axes* ax, int axis) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (axis != 0 && axis != 1)) return VP_ERR_INVALID_ARG;
    auto f = std::make_shared<plot::dates::AutoDateFormatter>();
    if (axis == 0) raw->setXFormatter(f); else raw->setYFormatter(f);
    return VP_OK;
}

vp_result vp_axes_set_concise_date_formatter(vp_axes* ax, int axis) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (axis != 0 && axis != 1)) return VP_ERR_INVALID_ARG;
    auto f = std::make_shared<plot::dates::ConciseDateFormatter>();
    if (axis == 0) raw->setXFormatter(f); else raw->setYFormatter(f);
    return VP_OK;
}

vp_result vp_axes_set_tick_formatter(vp_axes* ax, int axis, int which,
                                     vp_tick_formatter_fn fn,
                                     void* user_data) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (axis != 0 && axis != 1) || (which != 0 && which != 1) || !fn)
        return VP_ERR_INVALID_ARG;
    auto callback = [fn, user_data](float value, int position) {
        char buf[1024];
        buf[0] = '\0';
        fn(static_cast<double>(value), user_data, buf, sizeof(buf));
        buf[sizeof(buf) - 1] = '\0';
        return std::string(buf);
    };
    auto f = std::make_shared<plot::FuncFormatter>(callback);
    if (axis == 0) {
        if (which == 0) raw->setXFormatter(f); else raw->setXMinorFormatter(f);
    } else {
        if (which == 0) raw->setYFormatter(f); else raw->setYMinorFormatter(f);
    }
    raw->touch();
    return VP_OK;
}

vp_result vp_axes_clear_tick_formatter(vp_axes* ax, int axis, int which) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (axis != 0 && axis != 1) || (which != 0 && which != 1))
        return VP_ERR_INVALID_ARG;
    if (axis == 0) {
        if (which == 0) raw->setXFormatter(nullptr); else raw->setXMinorFormatter(nullptr);
    } else {
        if (which == 0) raw->setYFormatter(nullptr); else raw->setYMinorFormatter(nullptr);
    }
    raw->touch();
    return VP_OK;
}

vp_result vp_axes_set_tick_label_rotation(vp_axes* ax, int axis,
                                          float degrees,
                                          const char* halign) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (axis != 0 && axis != 1) || !std::isfinite(degrees))
        return VP_ERR_INVALID_ARG;
    auto& font = axis == 0 ? raw->style().xAxis.tickFont
                           : raw->style().yAxis.tickFont;
    font.rotation = degrees * (std::acos(-1.0f) / 180.0f);
    if (halign) {
        if (!std::strcmp(halign, "left")) font.halign = plot::HAlign::Left;
        else if (!std::strcmp(halign, "center")) font.halign = plot::HAlign::Center;
        else if (!std::strcmp(halign, "right")) font.halign = plot::HAlign::Right;
        else return VP_ERR_INVALID_ARG;
    }
    raw->touch();
    return VP_OK;
}

vp_result vp_axes_set_tick_label_format(vp_axes* ax, int axis,
                                        const char* fmt) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (axis != 0 && axis != 1) || !fmt)
        return VP_ERR_INVALID_ARG;
    auto& tc = axis == 0 ? raw->style().xAxis.ticks
                         : raw->style().yAxis.ticks;
    tc.format = fmt;
    tc.formatter = std::make_shared<plot::FormatStrFormatter>(fmt);
    raw->touch();
    return VP_OK;
}

vp_result vp_axes_set_eng_formatter(vp_axes* ax, int axis,
                                    const char* unit_suffix, int precision) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (axis != 0 && axis != 1) || precision < -1)
        return VP_ERR_INVALID_ARG;
    auto& tc = axis == 0 ? raw->style().xAxis.ticks
                         : raw->style().yAxis.ticks;
    tc.formatter = std::make_shared<plot::EngFormatter>(
        unit_suffix ? unit_suffix : "", precision, " ");
    raw->touch();
    return VP_OK;
}

vp_result vp_axes_set_ticks(vp_axes* ax, int axis,
                            const double* positions, size_t n,
                            const char** labels, int nbins) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (axis != 0 && axis != 1) || (n && !positions) ||
        (n && labels && !labels))
        return VP_ERR_INVALID_ARG;
    auto& tc = axis == 0 ? raw->style().xAxis.ticks
                         : raw->style().yAxis.ticks;
    if (n == 0) {
        tc.positions.reset();
        tc.labels.reset();
        tc.nbins = nbins > 0 ? nbins : tc.nbins;
    } else {
        std::vector<float> pos;
        std::vector<std::string> labs;
        pos.reserve(n);
        labs.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            if (!std::isfinite(positions[i]) || std::isinf(float(positions[i])))
                return VP_ERR_INVALID_ARG;
            pos.push_back(float(positions[i]));
            if (labels) labs.push_back(labels[i] ? labels[i] : "");
        }
        tc.positions = std::move(pos);
        if (labels) tc.labels = std::move(labs);
        raw->markMajorTicksSet(axis == 0);
    }
    raw->touch();
    return VP_OK;
}

vp_result vp_axes_get_ticks(vp_axes* ax, int axis,
                            double* out, size_t capacity,
                            size_t* count) {
    if (!ax || !ax->figure || !ax->figure->owner || !count)
        return VP_ERR_INVALID_ARG;
    *count = 0;
    try {
        ax->figure->fig->layout({ax->figure->owner->desc.width,
                                 ax->figure->owner->desc.height});
        plot::Axes* raw = axesRaw(ax);
        auto& tc = axis == 0 ? raw->style().xAxis.ticks
                             : raw->style().yAxis.ticks;
        auto& scale = axis == 0 ? raw->xscale() : raw->yscale();
        auto& viewport = raw->viewport();
        float lo = axis == 0 ? std::min(viewport.x.min, viewport.x.max)
                             : std::min(viewport.y.min, viewport.y.max);
        float hi = axis == 0 ? std::max(viewport.x.min, viewport.x.max)
                             : std::max(viewport.y.min, viewport.y.max);
        float len = axis == 0 ? raw->rect.width : raw->rect.height;
        auto ticks = render::axisTicks(tc, scale, lo, hi, len,
                                       (axis == 0 ? raw->style().xAxis.tickFont.size
                                                  : raw->style().yAxis.tickFont.size),
                                       ax->figure->fig->dpi(), axis != 0);
        *count = ticks.size();
        if (capacity == 0) return VP_OK;
        if (!out || capacity < ticks.size()) return VP_ERR_INVALID_ARG;
        for (size_t i = 0; i < ticks.size(); ++i) out[i] = ticks[i];
        return VP_OK;
    } catch (const std::exception& e) {
        return fail(ax->figure->owner, e.what(), VP_ERR_RENDER);
    }
}

vp_result vp_axes_locator_params(vp_axes* ax, int axis, int nbins) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (axis != 0 && axis != 1) || nbins <= 0)
        return VP_ERR_INVALID_ARG;
    raw->locatorParams(axis == 0 ? "x" : "y",
                       plot::LocatorParams{.nbins = nbins});
    return VP_OK;
}

vp_result vp_axes_minorticks(vp_axes* ax, int axis, int on) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (axis != 0 && axis != 1)) return VP_ERR_INVALID_ARG;
    if (on) raw->minorticksOnAxis(axis == 0); else raw->minorticksOffAxis(axis == 0);
    return VP_OK;
}

vp_result vp_figure_autofmt_xdate(vp_figure* fig, float rotation,
                                  const char* halign) {
    if (!fig || !fig->fig) return VP_ERR_INVALID_ARG;
    if (!std::isfinite(rotation)) return VP_ERR_INVALID_ARG;
    fig->fig->autofmtXDate(0.2f, rotation, halign ? halign : "right", "major");
    return VP_OK;
}

vp_result vp_autofmt_xdate(vp_figure* fig, float bottom, float rotation,
                           const char* halign) {
    if (!fig || !fig->fig) return VP_ERR_INVALID_ARG;
    fig->fig->autofmtXDate(bottom, rotation, halign ? halign : "right", "major");
    return VP_OK;
}

vp_result vp_axes_tick_params(vp_axes* ax, const vp_tick_params* p) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !p) return VP_ERR_INVALID_ARG;
    if (p->struct_size != sizeof(*p)) return VP_ERR_INVALID_ARG;
    if (p->axis_mask < 1 || p->axis_mask > 3) return VP_ERR_INVALID_ARG;
    const char* direction = p->direction ? p->direction : "";
    if (*direction &&
        std::strcmp(direction, "in") != 0 &&
        std::strcmp(direction, "out") != 0 &&
        std::strcmp(direction, "inout") != 0)
        return VP_ERR_INVALID_ARG;
    const char* axis = p->axis_mask == 3 ? "both"
                       : (p->axis_mask == 1 ? "x" : "y");
    raw->tickParams(axis, direction,
                    p->major_size >= 0.0f ? p->major_size : -1.0f,
                    p->minor_size >= 0.0f ? p->minor_size : -1.0f,
                    p->major_width >= 0.0f ? p->major_width : -1.0f,
                    p->minor_width >= 0.0f ? p->minor_width : -1.0f);
    auto apply = [&](bool x) {
        auto& tc = x ? raw->style().xAxis.ticks : raw->style().yAxis.ticks;
        auto& ft = x ? raw->style().xAxis.tickFont : raw->style().yAxis.tickFont;
        if (p->major_pad >= 0.0f) tc.majorPad = p->major_pad;
        if (p->minor_pad >= 0.0f) tc.minorPad = p->minor_pad;
        if (p->label_size >= 0.0f) ft.size = p->label_size;
        if (p->has_label_color) {
            if (!validRgbaColor(p->label_color)) return false;
            tc.labelColor = plot::Color{p->label_color[0],
                                        p->label_color[1],
                                        p->label_color[2],
                                        p->label_color[3]};
        }
        if (p->has_tick_color) {
            if (!validRgbaColor(p->tick_color)) return false;
            tc.labelColor = plot::Color{p->tick_color[0],
                                        p->tick_color[1],
                                        p->tick_color[2],
                                        p->tick_color[3]};
            (x ? raw->style().xAxis.tickColor
               : raw->style().yAxis.tickColor) =
                plot::Color{p->tick_color[0],
                            p->tick_color[1],
                            p->tick_color[2],
                            p->tick_color[3]};
        }
        return true;
    };
    if (p->axis_mask & 1 && !apply(true)) return VP_ERR_INVALID_ARG;
    if (p->axis_mask & 2 && !apply(false)) return VP_ERR_INVALID_ARG;
    raw->touch();
    return VP_OK;
}

vp_result vp_axes_set_xlabel_position(vp_axes* ax, const char* pos) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !pos) return VP_ERR_INVALID_ARG;
    try { raw->setXLabelPosition(pos); }
    catch (const std::exception&) { return VP_ERR_INVALID_ARG; }
    return VP_OK;
}

vp_result vp_axes_set_ylabel_position(vp_axes* ax, const char* pos) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !pos) return VP_ERR_INVALID_ARG;
    try { raw->setYLabelPosition(pos); }
    catch (const std::exception&) { return VP_ERR_INVALID_ARG; }
    return VP_OK;
}

vp_result vp_axes_set_ticks_position(vp_axes* ax, int axis,
                                     const char* pos) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || (axis != 0 && axis != 1) || !pos) return VP_ERR_INVALID_ARG;
    try {
        if (axis == 0) raw->setXTicksPosition(pos);
        else raw->setYTicksPosition(pos);
    } catch (const std::exception&) { return VP_ERR_INVALID_ARG; }
    return VP_OK;
}

vp_result vp_axes_set_spine_visible(vp_axes* ax, const char* side, int on) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !side) return VP_ERR_INVALID_ARG;
    try { raw->setSpineVisible(side, on != 0); }
    catch (const std::exception&) { return VP_ERR_INVALID_ARG; }
    return VP_OK;
}

vp_result vp_axes_set_axis_on(vp_axes* ax, int on) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw) return VP_ERR_INVALID_ARG;
    raw->setAxisOn(on != 0);
    return VP_OK;
}

vp_result vp_axes_set_frame_on(vp_axes* ax, int on) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw) return VP_ERR_INVALID_ARG;
    raw->setFrameOn(on != 0);
    return VP_OK;
}

vp_result vp_axes_set_aspect(vp_axes* ax, const char* mode) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !mode) return VP_ERR_INVALID_ARG;
    if (!std::strcmp(mode, "equal")) raw->setAspectEqual();
    else if (!std::strcmp(mode, "auto")) raw->setAspect(plot::AspectMode::Auto);
    else return VP_ERR_INVALID_ARG;
    return VP_OK;
}

vp_result vp_axes_set_box_aspect(vp_axes* ax, float ratio) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !std::isfinite(ratio) || ratio <= 0.0f)
        return VP_ERR_INVALID_ARG;
    raw->setBoxAspect(ratio);
    return VP_OK;
}

vp_result vp_axes_set_adjustable(vp_axes* ax, const char* adj) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !adj) return VP_ERR_INVALID_ARG;
    if (!std::strcmp(adj, "box")) raw->setAdjustable(plot::Adjustable::Box);
    else if (!std::strcmp(adj, "datalim")) raw->setAdjustable(plot::Adjustable::DataLim);
    else return VP_ERR_INVALID_ARG;
    return VP_OK;
}

namespace {
vp_result readTicks(vp_figure* fig, bool isX, double* out,
                    size_t capacity, size_t* countOut) {
    if (!fig || !fig->owner || !countOut) return VP_ERR_INVALID_ARG;
    *countOut = 0;
    try {
        fig->fig->layout({fig->owner->desc.width, fig->owner->desc.height});
        const auto& axis = isX ? fig->axes->style().xAxis
                               : fig->axes->style().yAxis;
        const auto& scale = isX ? fig->axes->xscale()
                                : fig->axes->yscale();
        const auto& viewport = fig->axes->viewport();
        const float lo = isX ? std::min(viewport.x.min, viewport.x.max)
                             : std::min(viewport.y.min, viewport.y.max);
        const float hi = isX ? std::max(viewport.x.min, viewport.x.max)
                             : std::max(viewport.y.min, viewport.y.max);
        const float axisLen = isX ? fig->axes->rect.width
                                  : fig->axes->rect.height;
        auto ticks = render::axisTicks(axis.ticks, scale, lo, hi, axisLen,
                                       axis.tickFont.size,
                                       fig->fig->dpi(), !isX);
        *countOut = ticks.size();
        if (capacity == 0) return VP_OK;
        if (!out || capacity < ticks.size()) return VP_ERR_INVALID_ARG;
        for (size_t i = 0; i < ticks.size(); ++i)
            out[i] = static_cast<double>(ticks[i]);
        return VP_OK;
    } catch (const std::exception& e) {
        return fail(fig->owner, e.what(), VP_ERR_RENDER);
    }
}
} // namespace

vp_result vp_get_xticks(vp_figure* fig, double* out, size_t capacity,
                        size_t* countOut) {
    return readTicks(fig, true, out, capacity, countOut);
}

vp_result vp_get_yticks(vp_figure* fig, double* out, size_t capacity,
                        size_t* countOut) {
    return readTicks(fig, false, out, capacity, countOut);
}

vp_result vp_set_xticks(vp_figure* fig, const double* positions, size_t count) {
    return vp_axes_set_ticks(fig ? figDefault(fig) : nullptr, 0,
                             positions, count, nullptr, 0);
}

vp_result vp_set_yticks(vp_figure* fig, const double* positions, size_t count) {
    return vp_axes_set_ticks(fig ? figDefault(fig) : nullptr, 1,
                             positions, count, nullptr, 0);
}

vp_result vp_savefig_png(vp_figure* fig, const char* path) {
    if (!fig || !fig->owner || !path) return VP_ERR_INVALID_ARG;
    vp_context* ctx = fig->owner;
    if (vp_result rc = renderFigure(ctx, fig); rc != VP_OK) return rc;
    try {
        auto px = ctx->backend->readbackRgba8();
        if (px.size() != size_t(ctx->desc.width) * ctx->desc.height * 4) {
            ctx->lastError = "readback size mismatch";
            return VP_ERR_RENDER;
        }
        auto enc = encode::createCpuEncoder(encode::ImageFormat::Png);
        if (!enc || !enc->encodeToFile(px, ctx->desc.width,
                                       ctx->desc.height, path)) {
            return fail(ctx, "PNG encode failed", VP_ERR_ENCODE);
        }
        return VP_OK;
    } catch (const std::exception& e) {
        return fail(ctx, e.what(), VP_ERR_ENCODE);
    }
}

vp_result vp_render_rgba(vp_figure* fig,
                         uint8_t** out, size_t out_size,
                         uint32_t* w, uint32_t* h) {
    if (!fig || !fig->owner || !out || !w || !h)
        return VP_ERR_INVALID_ARG;
    vp_context* ctx = fig->owner;
    *out = nullptr; *w = 0; *h = 0;
    if (out_size != SIZE_MAX &&
        out_size < size_t(ctx->desc.width) * ctx->desc.height * 4)
        return fail(ctx, "output buffer too small", VP_ERR_INVALID_ARG);
    if (vp_result rc = renderFigure(ctx, fig); rc != VP_OK) return rc;
    try {
        auto px = ctx->backend->readbackRgba8();
        if (px.size() != size_t(ctx->desc.width) * ctx->desc.height * 4) {
            ctx->lastError = "readback size mismatch";
            return VP_ERR_RENDER;
        }
        auto* buf = static_cast<uint8_t*>(std::malloc(px.size()));
        if (!buf) return fail(ctx, "out of memory", VP_ERR_NOMEM);
        std::memcpy(buf, px.data(), px.size());
        *out = buf;
        *w = ctx->desc.width;
        *h = ctx->desc.height;
        return VP_OK;
    } catch (const std::exception& e) {
        return fail(ctx, e.what(), VP_ERR_RENDER);
    }
}

void vp_free_buffer(uint8_t* buf) { std::free(buf); }

vp_result vp_savefig(vp_figure* fig, const char* path,
                     const vp_save_options* options) {
    if (!fig || !fig->owner || !fig->fig || !path || !*path)
        return VP_ERR_INVALID_ARG;
    vp_context* ctx = fig->owner;
    if (!ctx->renderer) return VP_ERR_INVALID_ARG;
    encode::SaveOptions opts;
    std::string error;
    try {
        if (!parseSaveOptions(options, *fig->fig, opts, error))
            return fail(ctx, error.c_str(), VP_ERR_INVALID_ARG);
        if (ctx->renderer->savefig(*fig->fig, path, opts)) return VP_OK;
        return fail(ctx, "savefig failed", VP_ERR_ENCODE);
    } catch (const std::exception& e) {
        return fail(ctx, e.what(), VP_ERR_RENDER);
    }
}

vp_result vp_savefig_variants(vp_figure* fig,
                              const vp_save_options* options,
                              const vp_save_variant* variants,
                              size_t nvariants,
                              vp_variant_result** results_out,
                              size_t* results_count_out) {
    return savefigVariantsImpl(fig, options, variants, nvariants,
                               /*toMemory=*/false, results_out,
                               results_count_out);
}

vp_result vp_savefig_variants_memory(vp_figure* fig,
                                     const vp_save_options* options,
                                     const vp_save_variant* variants,
                                     size_t nvariants,
                                     vp_variant_result** results_out,
                                     size_t* results_count_out) {
    return savefigVariantsImpl(fig, options, variants, nvariants,
                               /*toMemory=*/true, results_out,
                               results_count_out);
}

void vp_variant_results_destroy(vp_variant_result* results, size_t count) {
    releaseVariantResults(results, count);
}

/* ── Issues 39–63 plotting and style ABI ─────────────────────────── */

vp_result vp_axes_fill_betweenx(vp_axes* ax,
                                const float* y, const float* x1,
                                const float* x2, size_t n,
                                const char* color, const char* label) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !y || !x1 || n == 0 || (x2 && !finiteArray(x2, n)))
        return VP_ERR_INVALID_ARG;
    if (!finiteArray(y, n) || !finiteArray(x1, n)) return VP_ERR_INVALID_ARG;
    try {
        std::vector<float> yy(y, y+n), a(x1, x1+n);
        std::vector<float> b = x2 ? std::vector<float>(x2, x2+n)
                                  : std::vector<float>(n, 0.0f);
        auto q = std::make_shared<plot::FillBetweenPlot>(
            yy, a, b, parseColorOr(color, plot::Color::blue()));
        if (label) q->setLabel(label);
        raw->addPlot(q);
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_step(vp_axes* ax,
                       const float* xs, const float* ys, size_t n,
                       const char* where, const char* color,
                       float linewidth, const char* label) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !validPlotArgs(xs, ys, n)) return VP_ERR_INVALID_ARG;
    plot::StepWhere w = plot::StepWhere::Pre;
    if (where) {
        if (!strcmp(where, "post")) w = plot::StepWhere::Post;
        else if (!strcmp(where, "mid")) w = plot::StepWhere::Mid;
        else if (strcmp(where, "pre")) return VP_ERR_INVALID_ARG;
    }
    try {
        auto q = std::make_shared<plot::StepPlot>(
            std::vector<float>(xs, xs+n), std::vector<float>(ys, ys+n),
            w, parseColorOr(color, plot::Color::blue()),
            linewidth > 0.0f ? linewidth : 1.5f);
        if (label) q->setLabel(label);
        raw->addPlot(q);
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_stairs(vp_axes* ax,
                         const float* values, size_t nv,
                         const float* edges, size_t ne,
                         const char* color, float linewidth,
                         int fill, const char* fillcolor,
                         const char* label) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !values || nv == 0 || !edges || ne != nv + 1)
        return VP_ERR_INVALID_ARG;
    try {
        auto q = std::make_shared<plot::StairsPlot>(
            std::vector<float>(values, values+nv),
            std::vector<float>(edges, edges+ne),
            parseColorOr(color, plot::Color::blue()),
            linewidth > 0.0f ? linewidth : 1.5f, fill != 0,
            parseColorOr(fillcolor, plot::Color::fromRgba8(31,119,180,128)));
        if (label) q->setLabel(label);
        raw->addPlot(q);
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_axhline(vp_axes* ax, float y, const char* color,
                          float linewidth, const char* label) {
    if (!axesRaw(ax) || !std::isfinite(y)) return VP_ERR_INVALID_ARG;
    try {
        auto& p = axesRaw(ax)->axhline(y, parseColorOr(color, plot::Color::black()),
                                       linewidth > 0.0f ? linewidth : 1.0f);
        if (label) p.setLabel(label);
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_axvline(vp_axes* ax, float x, const char* color,
                          float linewidth, const char* label) {
    if (!axesRaw(ax) || !std::isfinite(x)) return VP_ERR_INVALID_ARG;
    try {
        auto& p = axesRaw(ax)->axvline(x, parseColorOr(color, plot::Color::black()),
                                       linewidth > 0.0f ? linewidth : 1.0f);
        if (label) p.setLabel(label);
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_axhspan(vp_axes* ax, float y1, float y2,
                          const char* color, const char* label) {
    if (!axesRaw(ax) || !std::isfinite(y1) || !std::isfinite(y2))
        return VP_ERR_INVALID_ARG;
    try {
        auto& p = axesRaw(ax)->axhspan(y1, y2,
            parseColorOr(color, plot::Color::fromRgba8(200,200,200,128)));
        if (label) p.setLabel(label);
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_axvspan(vp_axes* ax, float x1, float x2,
                          const char* color, const char* label) {
    if (!axesRaw(ax) || !std::isfinite(x1) || !std::isfinite(x2))
        return VP_ERR_INVALID_ARG;
    try {
        auto& p = axesRaw(ax)->axvspan(x1, x2,
            parseColorOr(color, plot::Color::fromRgba8(200,200,200,128)));
        if (label) p.setLabel(label);
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_eventplot(vp_axes* ax,
                            const float* const* rows,
                            const size_t* row_lengths,
                            size_t nrows, const char* orientation,
                            const char* color, float linewidth,
                            const char* label) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !rows || !row_lengths || nrows == 0) return VP_ERR_INVALID_ARG;
    try {
        std::vector<std::vector<float>> data;
        data.reserve(nrows);
        for (size_t i=0;i<nrows;++i) {
            if (!rows[i] || row_lengths[i]==0) return VP_ERR_INVALID_ARG;
            data.emplace_back(rows[i], rows[i]+row_lengths[i]);
        }
        auto& p = raw->eventplot(std::move(data));
        p.orientation = orientation ? orientation : "horizontal";
        p.color = parseColorOr(color, plot::Color::fromRgba8(31,119,180,255));
        p.lineWidth = linewidth > 0.0f ? linewidth : 1.5f;
        if (label) p.setLabel(label);
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

static plot::CoordSystem parseCoord(const char* coord) {
    if (coord && !strcmp(coord, "axes")) return plot::CoordSystem::Axes;
    if (coord && !strcmp(coord, "figure")) return plot::CoordSystem::Figure;
    if (coord && !strcmp(coord, "display")) return plot::CoordSystem::Display;
    return plot::CoordSystem::Data;
}

static plot::HAlign parseHAlign(const char* s) {
    if (s && (!strcmp(s, "center") || !strcmp(s, "centre"))) return plot::HAlign::Center;
    if (s && !strcmp(s, "right")) return plot::HAlign::Right;
    return plot::HAlign::Left;
}

static plot::VAlign parseVAlign(const char* s) {
    if (s && !strcmp(s, "center")) return plot::VAlign::Center;
    if (s && !strcmp(s, "top")) return plot::VAlign::Top;
    if (s && !strcmp(s, "bottom")) return plot::VAlign::Bottom;
    return plot::VAlign::Baseline;
}

vp_result vp_axes_text(vp_axes* ax, float x, float y,
                       const char* text, const char* coord,
                       const vp_text_style* style) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !text) return VP_ERR_INVALID_ARG;
    if (VP_STYLE_SIZE_CHECK(style, offsetof(vp_text_style, fontfamily)))
        return VP_ERR_INVALID_ARG;
    const bool v2 = VP_STYLE_V2(style);
    try {
        auto* t = raw->text(x, y, text, parseCoord(coord));
        if (style) {
            t->fontSize = style->fontsize > 0.0f ? style->fontsize : 10.0f;
            t->rotation = style->rotation;
            t->color = parseColorOr(style->color, plot::Color::black());
            t->halign = parseHAlign(style->ha);
            t->valign = parseVAlign(style->va);
            t->clipOn = style->clip_on != 0;
            if (v2) {
                if (style->fontfamily) t->font.family = style->fontfamily;
                if (style->has_bbox) {
                    t->hasBbox = true;
                    t->bboxFaceColor =
                        parseColorOr(style->bbox_facecolor,
                                     plot::Color::transparent());
                    t->bboxEdgeColor =
                        parseColorOr(style->bbox_edgecolor,
                                     plot::Color::transparent());
                    if (style->bbox_linewidth > 0.0f)
                        t->bboxEdgeWidth = style->bbox_linewidth;
                    if (style->bbox_boxstyle) {
                        std::string bs = style->bbox_boxstyle;
                        if (style->bbox_padding >= 0.0f &&
                            bs.find("pad") == std::string::npos)
                            bs += std::format(",pad={:.2f}",
                                              style->bbox_padding);
                        if (auto spec = plot::parseBoxStyle(bs))
                            t->boxStyle = *spec;
                    }
                }
            }
        }
        raw->touch();
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_annotate(vp_axes* ax,
                           float xy_x, float xy_y,
                           float text_x, float text_y,
                           const char* text, const char* coord,
                           const vp_text_style* style) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !text) return VP_ERR_INVALID_ARG;
    try {
        auto* a = raw->annotate(xy_x, xy_y, text_x, text_y, text, parseCoord(coord));
        if (style) {
            a->fontSize = style->fontsize > 0.0f ? style->fontsize : 10.0f;
            a->color = parseColorOr(style->color, plot::Color::black());
        }
        raw->touch();
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_add_polygon(vp_axes* ax,
                              const float* xs, const float* ys, size_t n,
                              const vp_patch_style* style) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !xs || !ys || n < 3) return VP_ERR_INVALID_ARG;
    if (style && style->struct_size != sizeof(vp_patch_style))
        return VP_ERR_INVALID_ARG;
    try {
        std::vector<plot::Point2D> points;
        points.reserve(n);
        for (size_t i=0;i<n;++i) points.push_back({xs[i],ys[i]});
        auto p = plot::patch::Polygon(std::move(points), true);
        if (style) {
            p.style.face = parseColorOr(style->facecolor, p.style.face);
            p.style.edge = parseColorOr(style->edgecolor, p.style.edge);
            p.style.lineWidth = style->linewidth > 0.0f ? style->linewidth : p.style.lineWidth;
            p.style.hatch = style->hatch ? style->hatch : "";
            if (style->alpha >= 0.0f && style->alpha < 1.0f) p.style.face.a *= style->alpha;
        }
        raw->addPatch(std::move(p));
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_add_rectangle(vp_axes* ax,
                                float x, float y, float w, float h,
                                const vp_patch_style* style) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || w <= 0.0f || h <= 0.0f) return VP_ERR_INVALID_ARG;
    try {
        auto p = plot::patch::Rectangle(x,y,w,h);
        if (style) {
            p.style.face = parseColorOr(style->facecolor, p.style.face);
            p.style.edge = parseColorOr(style->edgecolor, p.style.edge);
            p.style.lineWidth = style->linewidth > 0.0f ? style->linewidth : p.style.lineWidth;
            p.style.hatch = style->hatch ? style->hatch : "";
        }
        raw->addPatch(std::move(p));
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_set_legend_options(vp_axes* ax,
                                     const vp_legend_options* options) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !options) return VP_ERR_INVALID_ARG;
    if (VP_STYLE_SIZE_CHECK(options, offsetof(vp_legend_options, anchor_x)))
        return VP_ERR_INVALID_ARG;
    const bool v2 = VP_STYLE_V2(options);
    auto& l = raw->legend();
    l.visible = options->visible != 0;
    if (options->location) l.location = options->location;
    if (options->title) l.title = options->title;
    if (options->ncols > 0) l.ncols = options->ncols;
    if (options->fontsize > 0.0f) l.font.size = options->fontsize;
    if (options->framealpha >= 0.0f) l.frameAlpha = options->framealpha;
    l.frameOn = options->frameon != 0;
    l.reverse = options->reverse != 0;
    if (options->facecolor) l.faceColor = parseColorOr(options->facecolor, l.faceColor);
    if (options->edgecolor) l.edgeColor = parseColorOr(options->edgecolor, l.edgeColor);
    if (v2) {
        if (options->anchor_x >= 0.0f) l.anchorX = options->anchor_x;
        if (options->anchor_y >= 0.0f) l.anchorY = options->anchor_y;
        if (options->anchor_w >= 0.0f) l.anchorW = options->anchor_w;
        if (options->anchor_h >= 0.0f) l.anchorH = options->anchor_h;
        if (options->borderaxespad >= 0.0f) l.borderAxesPad = options->borderaxespad;
    }
    raw->touch();
    return VP_OK;
}

vp_result vp_axes_legend_handles(vp_axes* ax,
                                 vp_artist* const* handles,
                                 const char* const* labels,
                                 size_t count,
                                 const vp_legend_options* options) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw) return VP_ERR_INVALID_ARG;
    try {
        std::vector<plot::LegendHandle> hs;
        if (handles) {
            for (size_t i=0;i<count;++i) {
                if (!handles[i] || !handles[i]->plot) continue;
                auto e = handles[i]->plot->legendEntries();
                if (!e.empty()) {
                    hs.push_back(e.front());
                    if (labels && labels[i]) hs.back().label = labels[i];
                }
            }
        }
        raw->legend().explicitHandles = std::move(hs);
        if (options) vp_axes_set_legend_options(ax, options);
        else raw->legend().visible = true;
        raw->touch();
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_errorbar(vp_axes* ax,
                           const float* xs, const float* ys, size_t n,
                           const float* xerr, const float* yerr,
                           const vp_errorbar_style* style) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !validPlotArgs(xs, ys, n)) return VP_ERR_INVALID_ARG;
    if (style && style->struct_size != sizeof(vp_errorbar_style))
        return VP_ERR_INVALID_ARG;
    try {
        plot::ErrorbarConfig cfg;
        if (style) {
            cfg.color = parseColorOr(style->color, cfg.color);
            cfg.markerColor = cfg.color;
            cfg.errorbarColor = parseColorOr(style->ecolor, cfg.color);
            cfg.lineWidth = style->linewidth > 0.0f ? style->linewidth : cfg.lineWidth;
            cfg.errorbarWidth = cfg.lineWidth;
            cfg.capSize = style->capsize > 0.0f ? style->capsize : 0.0f;
            cfg.markerSize = style->marker_size > 0.0f ? style->marker_size : cfg.markerSize;
            cfg.drawLine = style->draw_line != 0;
            cfg.drawMarker = style->draw_marker != 0;
            cfg.label = style->label ? style->label : "";
        }
        if (xerr) cfg.xerr.assign(xerr, xerr+n);
        if (yerr) cfg.yerr.assign(yerr, yerr+n);
        raw->addPlot(std::make_shared<plot::ErrorbarPlot>(
            std::vector<float>(xs,xs+n), std::vector<float>(ys,ys+n), cfg));
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_bar(vp_axes* ax,
                      const float* positions, const float* heights,
                      size_t n, const vp_bar_style* style) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !positions || !heights || n==0) return VP_ERR_INVALID_ARG;
    try {
        plot::BarData d;
        d.heights.assign(heights, heights+n);
        d.width = style && style->width > 0.0f ? style->width : 0.8f;
        d.horizontal = false;
        d.labels.reserve(n);
        for (size_t i=0;i<n;++i) d.labels.push_back(std::format("{}", i));
        if (style && style->color) d.colors.assign(n, parseColorOr(style->color, plot::Color::blue()));
        raw->addPlot(std::make_shared<plot::BarPlot>(std::move(d)));
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_barh(vp_axes* ax,
                       const float* positions, const float* widths,
                       size_t n, const vp_bar_style* style) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !positions || !widths || n==0) return VP_ERR_INVALID_ARG;
    try {
        plot::BarData d;
        d.heights.assign(widths, widths+n);
        d.width = style && style->width > 0.0f ? style->width : 0.8f;
        d.horizontal = true;
        d.labels.reserve(n);
        for (size_t i=0;i<n;++i) d.labels.push_back(std::format("{}", i));
        if (style && style->color) d.colors.assign(n, parseColorOr(style->color, plot::Color::blue()));
        raw->addPlot(std::make_shared<plot::BarPlot>(std::move(d)));
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_hist(vp_axes* ax,
                       const float* samples, size_t n,
                       const vp_hist_style* style) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !samples || n==0) return VP_ERR_INVALID_ARG;
    try {
        plot::HistConfig cfg;
        if (style) {
            cfg.color = parseColorOr(style->color, cfg.color);
            cfg.label = style->label ? style->label : "";
            cfg.binCount = style->bins > 0 ? style->bins : 10;
            if (style->bins > 0) cfg.bins = plot::HistBinMethod::Fixed;
            cfg.norm = style->density && (!strcmp(style->density,"density") || !strcmp(style->density,"probability"))
                       ? plot::HistNorm::Density : plot::HistNorm::Count;
            cfg.horizontal = style->horizontal != 0;
            cfg.histtype = style->histtype && !strcmp(style->histtype,"step")
                           ? plot::HistType::Step : plot::HistType::Bar;
        }
        raw->addPlot(std::make_shared<plot::HistPlot>(
            std::vector<float>(samples,samples+n), cfg));
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_stem(vp_axes* ax,
                       const float* xs, const float* ys, size_t n,
                       const vp_stem_style* style) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || !validPlotArgs(xs, ys, n)) return VP_ERR_INVALID_ARG;
    try {
        plot::StemConfig cfg;
        if (style) {
            cfg.lineColor = parseColorOr(style->linecolor, cfg.lineColor);
            cfg.markerColor = parseColorOr(style->markercolor, cfg.markerColor);
            cfg.baselineColor = parseColorOr(style->baselinecolor, cfg.baselineColor);
            cfg.lineWidth = style->linewidth > 0.0f ? style->linewidth : cfg.lineWidth;
            cfg.markerSize = style->marker_size > 0.0f ? style->marker_size : cfg.markerSize;
            cfg.baseline = style->baseline;
            cfg.markers = style->draw_markers != 0;
            cfg.showBaseline = style->draw_baseline != 0;
            cfg.label = style->label ? style->label : "";
        }
        raw->addPlot(std::make_shared<plot::StemPlot>(
            std::vector<float>(xs,xs+n), std::vector<float>(ys,ys+n), cfg));
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_table(vp_axes* ax,
                        const char* const* cells, size_t rows, size_t cols,
                        const vp_table_style* style) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw || rows==0 || cols==0 || !cells) return VP_ERR_INVALID_ARG;
    if (style && style->struct_size != sizeof(vp_table_style))
        return VP_ERR_INVALID_ARG;
    try {
        std::vector<std::vector<std::string>> text(rows,
                                                   std::vector<std::string>(cols));
        for (size_t r=0;r<rows;++r)
            for (size_t c=0;c<cols;++c)
                text[r][c] = cells[r*cols+c] ? cells[r*cols+c] : "";
        auto& p = raw->table(std::move(text), style && style->loc ? style->loc : "bottom");
        if (style) {
            p.textColor = parseColorOr(style->textcolor, p.textColor);
            p.edgeColor = parseColorOr(style->edgecolor, p.edgeColor);
            p.cellFontScale = style->fontsize_scale > 0.0f ? style->fontsize_scale : p.cellFontScale;
            p.scaleX = style->scale_x > 0.0f ? style->scale_x : 1.0f;
            p.scaleY = style->scale_y > 0.0f ? style->scale_y : 1.0f;
        }
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_axes_colorbar(vp_axes* ax,
                           const vp_colorbar_style* style) {
    plot::Axes* raw = axesRaw(ax);
    if (!raw) return VP_ERR_INVALID_ARG;
    if (style && style->struct_size != sizeof(vp_colorbar_style))
        return VP_ERR_INVALID_ARG;
    auto& cb = raw->style().colorbar;
    cb.visible = true;
    if (style) {
        if (style->colormap) cb.colormap = style->colormap;
        if (style->orientation) cb.orientation = style->orientation;
        if (style->label) cb.label = style->label;
        if (style->fraction > 0.0f) cb.fraction = style->fraction;
        if (style->pad >= 0.0f) cb.pad = style->pad;
        if (style->shrink > 0.0f) cb.shrink = style->shrink;
        if (style->extend) cb.extend = style->extend;
    }
    raw->touch();
    return VP_OK;
}

vp_result vp_colormap_register(const char* name,
                               const float* rgba, size_t stops,
                               int32_t discrete,
                               int32_t override_builtin) {
    if (!name || !rgba || stops==0) return VP_ERR_INVALID_ARG;
    try {
        std::vector<plot::Color> colors;
        colors.reserve(stops);
        for (size_t i=0;i<stops;++i) {
            size_t j=i*4;
            if (!std::isfinite(rgba[j]) || !std::isfinite(rgba[j+1]) ||
                !std::isfinite(rgba[j+2]) || !std::isfinite(rgba[j+3]))
                return VP_ERR_INVALID_ARG;
            colors.push_back({rgba[j],rgba[j+1],rgba[j+2],rgba[j+3]});
        }
        plot::Colormap::registerCmap(
            plot::Colormap::listed(name, std::move(colors), discrete!=0),
            override_builtin!=0);
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

vp_result vp_colormap_names(char** out, size_t capacity, size_t* count) {
    if (!count) return VP_ERR_INVALID_ARG;
    try {
        auto names = plot::Colormap::availableNames();
        *count = names.size();
        if (!out) return VP_OK;
        if (capacity < names.size()) return VP_ERR_INVALID_ARG;
        for (size_t i=0;i<names.size();++i) {
            out[i] = static_cast<char*>(std::malloc(names[i].size()+1));
            if (!out[i]) return VP_ERR_NOMEM;
            std::memcpy(out[i], names[i].c_str(), names[i].size()+1);
        }
        return VP_OK;
    } catch (...) { return VP_ERR_NOMEM; }
}

void vp_colormap_names_free(char** names, size_t count) {
    if (!names) return;
    for (size_t i=0;i<count;++i) std::free(names[i]);
}

vp_result vp_colormap_sample(const char* name, float t, float rgba_out[4]) {
    if (!name || !rgba_out) return VP_ERR_INVALID_ARG;
    try {
        auto c = plot::Colormap::byName(name).sample(t);
        rgba_out[0]=c.r; rgba_out[1]=c.g; rgba_out[2]=c.b; rgba_out[3]=c.a;
        return VP_OK;
    } catch (...) { return VP_ERR_INVALID_ARG; }
}

vp_result vp_axes_set_facecolor(vp_axes* ax, const char* color) {
    plot::Axes* raw=axesRaw(ax);
    if (!raw || !color) return VP_ERR_INVALID_ARG;
    auto c=plot::Color::parse(color); if(!c) return VP_ERR_INVALID_ARG;
    raw->style().axesFaceColor=*c; raw->touch(); return VP_OK;
}

vp_result vp_axes_set_edgecolor(vp_axes* ax, const char* color) {
    plot::Axes* raw=axesRaw(ax);
    if (!raw || !color) return VP_ERR_INVALID_ARG;
    auto c=plot::Color::parse(color); if(!c) return VP_ERR_INVALID_ARG;
    raw->style().edgeColor=*c; raw->touch(); return VP_OK;
}

vp_result vp_figure_set_facecolor(vp_figure* fig, const char* color) {
    if (!fig || !color) return VP_ERR_INVALID_ARG;
    auto c=plot::Color::parse(color); if(!c) return VP_ERR_INVALID_ARG;
    fig->fig->style().faceColor=*c; fig->fig->markStale(); return VP_OK;
}

vp_result vp_figure_set_edgecolor(vp_figure* fig, const char* color) {
    if (!fig || !color) return VP_ERR_INVALID_ARG;
    auto c=plot::Color::parse(color); if(!c) return VP_ERR_INVALID_ARG;
    fig->fig->style().edgeColor=*c; fig->fig->markStale(); return VP_OK;
}

vp_result vp_figure_set_size(vp_figure* fig, float width_inches,
                             float height_inches, float dpi) {
    if (!fig || width_inches<=0.0f || height_inches<=0.0f ||
        !std::isfinite(width_inches) || !std::isfinite(height_inches))
        return VP_ERR_INVALID_ARG;
    if (dpi > 0.0f) fig->fig->style().dpi=dpi;
    fig->fig->markStale();
    return VP_OK;
}

vp_result vp_figure_set_dpi(vp_figure* fig, float dpi) {
    if (!fig || dpi<=0.0f || !std::isfinite(dpi)) return VP_ERR_INVALID_ARG;
    fig->fig->style().dpi=dpi; fig->fig->markStale(); return VP_OK;
}

vp_result vp_figure_subplots_adjust(vp_figure* fig,
                                    float left, float right,
                                    float bottom, float top,
                                    float wspace, float hspace) {
    if (!fig) return VP_ERR_INVALID_ARG;
    fig->fig->subplotsAdjust(
        left >= 0.0f ? left : 0.125f,
        bottom >= 0.0f ? bottom : 0.11f,
        right >= 0.0f ? right : 0.9f,
        top >= 0.0f ? top : 0.88f,
        wspace >= 0.0f ? wspace : 0.2f,
        hspace >= 0.0f ? hspace : 0.2f);
    return VP_OK;
}

vp_result vp_figure_set_tight_layout(vp_figure* fig, int on) {
    if (!fig) return VP_ERR_INVALID_ARG;
    fig->fig->setTightLayout(on!=0); return VP_OK;
}

vp_result vp_figure_set_constrained_layout(vp_figure* fig, int on) {
    if (!fig) return VP_ERR_INVALID_ARG;
    fig->fig->setConstrainedLayout(on!=0); return VP_OK;
}

vp_result vp_figure_suptitle(vp_figure* fig, const char* text,
                             float fontsize, const char* color) {
    if (!fig) return VP_ERR_INVALID_ARG;
    fig->fig->suptitle(text ? text : "");
    return VP_OK;
}

vp_result vp_figure_supxlabel(vp_figure* fig, const char* text) {
    if (!fig) return VP_ERR_INVALID_ARG;
    fig->fig->supxlabel(text ? text : ""); return VP_OK;
}

vp_result vp_figure_supylabel(vp_figure* fig, const char* text) {
    if (!fig) return VP_ERR_INVALID_ARG;
    fig->fig->supylabel(text ? text : ""); return VP_OK;
}

vp_result vp_axes_set_projection(vp_axes* ax, const char* projection) {
    plot::Axes* raw=axesRaw(ax);
    if (!raw || !projection) return VP_ERR_INVALID_ARG;
    raw->setProjection(projection); return VP_OK;
}

vp_result vp_axes_set_polar(vp_axes* ax) {
    plot::Axes* raw=axesRaw(ax); if(!raw) return VP_ERR_INVALID_ARG;
    raw->setProjection("polar"); return VP_OK;
}

vp_result vp_axes_set_geographic(vp_axes* ax) {
    plot::Axes* raw=axesRaw(ax); if(!raw) return VP_ERR_INVALID_ARG;
    raw->setProjection("geo"); return VP_OK;
}

vp_result vp_axes_set_rgrids(vp_axes* ax, const float* radii, size_t n) {
    plot::Axes* raw=axesRaw(ax); if(!raw || (!radii && n)) return VP_ERR_INVALID_ARG;
    raw->setRgrids(radii ? std::vector<float>(radii,radii+n)
                         : std::vector<float>{}); return VP_OK;
}

vp_result vp_axes_set_thetagrids(vp_axes* ax, const float* degrees, size_t n) {
    plot::Axes* raw=axesRaw(ax); if(!raw || (!degrees && n)) return VP_ERR_INVALID_ARG;
    raw->setThetagrids(degrees ? std::vector<float>(degrees,degrees+n)
                               : std::vector<float>{}); return VP_OK;
}

vp_result vp_axes_set_categories(vp_axes* ax, int axis,
                                 const char* const* labels, size_t n) {
    plot::Axes* raw=axesRaw(ax); if(!raw || (n && !labels)) return VP_ERR_INVALID_ARG;
    std::vector<std::string> cats;
    for(size_t i=0;i<n;++i) cats.emplace_back(labels[i]?labels[i]:"");
    if(axis==0) raw->setXCategories(std::move(cats));
    else if(axis==1) raw->setYCategories(std::move(cats));
    else return VP_ERR_INVALID_ARG;
    return VP_OK;
}

vp_result vp_style_use(vp_axes* ax, const char* preset) {
    plot::Axes* raw=axesRaw(ax); if(!raw || !preset) return VP_ERR_INVALID_ARG;
    auto s=raw->style();
    if(!strcmp(preset,"dark") || !strcmp(preset,"dark_background")) {
        s.faceColor=plot::Color::fromRgba8(8,8,8,255);
        s.axesFaceColor=plot::Color::fromRgba8(34,34,34,255);
    } else if(!strcmp(preset,"ggplot")) {
        s.axesFaceColor=plot::Color::fromRgba8(229,229,229,255);
    } else if(!strcmp(preset,"bmh")) {
        s.axesFaceColor=plot::Color::fromRgba8(240,240,240,255);
    } else if(!strcmp(preset,"seaborn") || !strcmp(preset,"seaborn-whitegrid")) {
        s.axesFaceColor=plot::Color::white();
    } else if(!strcmp(preset,"default")) {
        s=plot::FigureStyle{};
    } else {
        return VP_ERR_INVALID_ARG;
    }
    raw->setStyle(std::move(s)); return VP_OK;
}

vp_result vp_axes_set_prop_cycle(vp_axes* ax,
                                 const char* const* colors, size_t n) {
    plot::Axes* raw=axesRaw(ax); if(!raw || !colors || n==0) return VP_ERR_INVALID_ARG;
    std::vector<plot::Color> cs;
    for(size_t i=0;i<n;++i) {
        auto c=plot::Color::parse(colors[i]?colors[i]:"");
        if(!c) return VP_ERR_INVALID_ARG;
        cs.push_back(*c);
    }
    raw->setPropCycle(plot::Cycler::ofColors(cs)); raw->resetPropCycle();
    return VP_OK;
}

vp_result vp_axes_reset_prop_cycle(vp_axes* ax) {
    plot::Axes* raw=axesRaw(ax); if(!raw) return VP_ERR_INVALID_ARG;
    raw->resetPropCycle(); return VP_OK;
}

void vp_artist_destroy(vp_artist* artist) { std::free(artist); }

vp_result vp_struct_validate(size_t supplied_size, size_t type_id) {
    // Versioned style structs (10–13) accept any size from the v1 layout
    // (offsetof of the first v2 field) up to the current sizeof.
    auto inRange = [&](size_t lo, size_t hi) {
        return supplied_size >= lo && supplied_size <= hi;
    };
    switch(type_id) {
        case 1: return supplied_size==sizeof(vp_tick_params) ? VP_OK : VP_ERR_INVALID_ARG;
        case 2: return supplied_size==sizeof(vp_save_options) ? VP_OK : VP_ERR_INVALID_ARG;
        case 3: return supplied_size==sizeof(vp_save_variant) ? VP_OK : VP_ERR_INVALID_ARG;
        case 10: return inRange(offsetof(vp_line_style, markersize),
                                sizeof(vp_line_style)) ? VP_OK : VP_ERR_INVALID_ARG;
        case 11: return inRange(offsetof(vp_scatter_style, point_colors),
                                sizeof(vp_scatter_style)) ? VP_OK : VP_ERR_INVALID_ARG;
        case 12: return inRange(offsetof(vp_legend_options, anchor_x),
                                sizeof(vp_legend_options)) ? VP_OK : VP_ERR_INVALID_ARG;
        case 13: return inRange(offsetof(vp_text_style, fontfamily),
                                sizeof(vp_text_style)) ? VP_OK : VP_ERR_INVALID_ARG;
        case 14: return supplied_size==sizeof(vp_patch_style) ? VP_OK : VP_ERR_INVALID_ARG;
        case 15: return supplied_size==sizeof(vp_errorbar_style) ? VP_OK : VP_ERR_INVALID_ARG;
        case 16: return supplied_size==sizeof(vp_bar_style) ? VP_OK : VP_ERR_INVALID_ARG;
        case 17: return supplied_size==sizeof(vp_hist_style) ? VP_OK : VP_ERR_INVALID_ARG;
        case 18: return supplied_size==sizeof(vp_stem_style) ? VP_OK : VP_ERR_INVALID_ARG;
        case 19: return supplied_size==sizeof(vp_table_style) ? VP_OK : VP_ERR_INVALID_ARG;
        case 20: return supplied_size==sizeof(vp_colorbar_style) ? VP_OK : VP_ERR_INVALID_ARG;
        default: return VP_ERR_INVALID_ARG;
    }
}

// ── Compute kernels ────────────────────────────────────────────────

vp_result vp_compute_available(vp_context* ctx, int* out) {
    if (!ctx || !out) return VP_ERR_INVALID_ARG;
    auto* c = compCtx(ctx);
    *out = (c && c->valid() &&
            c->backend() != compute::Backend::Cpu) ? 1 : 0;
    return VP_OK;
}

vp_result vp_compute_set_backend(vp_context* ctx, int backend, int* prev) {
    if (!ctx || backend < 0 || backend > 2) return VP_ERR_INVALID_ARG;
    auto* c = compCtx(ctx);
    if (!c) return fail(ctx, "no Vulkan device", VP_ERR_BACKEND);
    if (prev) *prev = static_cast<int>(c->backend());
    c->setBackend(static_cast<compute::Backend>(backend));
    return VP_OK;
}

vp_result vp_compute_backend(vp_context* ctx, int* out) {
    if (!ctx || !out) return VP_ERR_INVALID_ARG;
    auto* c = compCtx(ctx);
    *out = c ? static_cast<int>(c->backend()) : 2;  // Cpu
    return VP_OK;
}

vp_result vp_cbuf_create(vp_context* ctx, size_t bytes, int device_local,
                         vp_cbuf** out) {
    if (!ctx || !out || bytes == 0) return VP_ERR_INVALID_ARG;
    *out = nullptr;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    try {
        auto* b = new vp_cbuf;
        b->owner = ctx;
        b->buf = c->makeBuffer(bytes, core::BufferUsage::Storage,
                               /*hostVisible=*/!device_local,
                               /*hostCached=*/false);
        *out = b;
        return VP_OK;
    } catch (...) {
        return fail(ctx, "buffer allocation failed", VP_ERR_NOMEM);
    }
}

vp_result vp_cbuf_write(vp_context* ctx, vp_cbuf* buf, size_t offset,
                        const void* src, size_t bytes) {
    if (!ctx || !buf || !src || bytes == 0 || offset > buf->buf.size() ||
        bytes > buf->buf.size() - offset)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    try {
        core::Buffer tmp = c->makeBuffer(bytes,
                                         core::BufferUsage::Storage,
                                         /*hostVisible=*/true);
        if (!compute::upload(*c, tmp,
                std::span<const std::byte>(
                    static_cast<const std::byte*>(src), bytes)))
            return fail(ctx, "buffer upload failed", VP_ERR_BACKEND);
        core::OneTimeCommands cmd(c->device(), c->pool(), c->queue());
        vk::BufferCopy region{0, offset, bytes};
        cmd.handle().copyBuffer(tmp.handle(), buf->buf.handle(), region);
    } catch (const std::exception& e) {
        return fail(ctx, e.what(), VP_ERR_BACKEND);
    }
    return VP_OK;
}

vp_result vp_cbuf_read(vp_context* ctx, vp_cbuf* buf, size_t offset,
                       void* dst, size_t bytes) {
    if (!ctx || !buf || !dst || bytes == 0 || offset > buf->buf.size() ||
        bytes > buf->buf.size() - offset)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    try {
        core::Buffer tmp = c->makeBuffer(bytes,
                                         core::BufferUsage::Storage,
                                         /*hostVisible=*/true,
                                         /*hostCached=*/true);
        {
            core::OneTimeCommands cmd(c->device(), c->pool(),
                                      c->queue());
            vk::BufferCopy region{offset, 0, bytes};
            cmd.handle().copyBuffer(buf->buf.handle(), tmp.handle(),
                                    region);
        }
        tmp.invalidate();
        if (!tmp.mappedData())
            return fail(ctx, "readback mapping failed",
                        VP_ERR_BACKEND);
        std::memcpy(dst, tmp.mappedData(), bytes);
    } catch (const std::exception& e) {
        return fail(ctx, e.what(), VP_ERR_BACKEND);
    }
    return VP_OK;
}

void vp_cbuf_destroy(vp_context* ctx, vp_cbuf* buf) {
    (void)ctx;
    delete buf;   // core::Buffer frees its VMA allocation
}

// ── Span ops ───────────────────────────────────────────────────────

vp_result vp_compute_median5(vp_context* ctx,
                             const float* in, float* out, size_t n) {
    if (!ctx || !in || !out || n == 0 || n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    std::span<const float> i(in, n);
    std::span<float> o(out, n);
    return runSpan(ctx,
        [&](compute::Context& c) { return compute::median5(c, i, o); },
        [&] { compute::cpu::median5(i, o); });
}

vp_result vp_compute_range(vp_context* ctx,
                           const float* in, float* out, size_t n,
                           float lo, float hi, int mode) {
    if (!ctx || !in || !out || n == 0 || n > UINT32_MAX ||
        mode < 0 || mode > 1)
        return VP_ERR_INVALID_ARG;
    std::span<const float> i(in, n);
    std::span<float> o(out, n);
    auto rm = mode == 0 ? compute::RangeMode::Blank
                        : compute::RangeMode::Clamp;
    return runSpan(ctx,
        [&](compute::Context& c) {
            return compute::rangeOp(c, i, o, lo, hi, rm); },
        [&] { compute::cpu::rangeOp(i, o, lo, hi, rm); });
}

vp_result vp_compute_reduce_f32(vp_context* ctx, const float* in,
                                size_t n, double* count, double* sum,
                                double* min, double* max) {
    if (!ctx || (n && !in) || !count || !sum || !min || !max ||
        n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    std::span<const float> i(in, n);
    compute::ReduceResult r{};
    vp_result rc = runSpan(ctx,
        [&](compute::Context& c) { return compute::reduce(c, i, r); },
        [&] { r = compute::cpu::reduce(i); });
    if (rc != VP_OK) return rc;
    *count = r.count; *sum = r.sum; *min = r.min; *max = r.max;
    return VP_OK;
}

vp_result vp_compute_reduce_f64(vp_context* ctx, const double* in,
                                size_t n, double* count, double* sum,
                                double* min, double* max) {
    if (!ctx || (n && !in) || !count || !sum || !min || !max ||
        n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    std::span<const double> i(in, n);
    compute::ReduceResult r{};
    vp_result rc = runSpan(ctx,
        [&](compute::Context& c) { return compute::reduce(c, i, r); },
        [&] { r = compute::cpu::reduce(i); });
    if (rc != VP_OK) return rc;
    *count = r.count; *sum = r.sum; *min = r.min; *max = r.max;
    return VP_OK;
}

vp_result vp_compute_scan_u32(vp_context* ctx, const uint32_t* in,
                              uint32_t* out, size_t n) {
    if (!ctx || !in || !out || n == 0 || n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    std::span<const uint32_t> i(in, n);
    std::span<uint32_t> o(out, n);
    return runSpan(ctx,
        [&](compute::Context& c) { return compute::scanU32(c, i, o); },
        [&] { compute::cpu::scanU32(i, o); });
}

vp_result vp_compute_scan_f64(vp_context* ctx, const double* in,
                              double* out, size_t n) {
    if (!ctx || !in || !out || n == 0 || n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    std::span<const double> i(in, n);
    std::span<double> o(out, n);
    return runSpan(ctx,
        [&](compute::Context& c) { return compute::scanF64(c, i, o); },
        [&] { compute::cpu::scanF64(i, o); });
}

vp_result vp_compute_compact_f32(vp_context* ctx, const uint32_t* mask,
                                 size_t n, size_t ncols,
                                 const float* const* cols_in,
                                 float* const* cols_out, size_t* kept) {
    return compactImpl<float>(ctx, mask, n, ncols, cols_in, cols_out, kept);
}

vp_result vp_compute_compact_f64(vp_context* ctx, const uint32_t* mask,
                                 size_t n, size_t ncols,
                                 const double* const* cols_in,
                                 double* const* cols_out, size_t* kept) {
    return compactImpl<double>(ctx, mask, n, ncols, cols_in, cols_out,
                               kept);
}

vp_result vp_compute_searchsorted_f64(vp_context* ctx,
                                      const double* xs, size_t n,
                                      const double* qs, size_t m,
                                      int side, int32_t* out_idx) {
    if (!ctx || !out_idx || (n && !xs) || (m && !qs) ||
        side < 0 || side > 1 || n > UINT32_MAX || m > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    if (m == 0) return VP_OK;
    std::span<const double> x(xs, n), q(qs, m);
    std::span<int32_t> o(out_idx, m);
    uint32_t s = side == 0 ? 0u : 1u;
    return runSpan(ctx,
        [&](compute::Context& c) {
            return compute::searchSorted(c, x, q, s, o); },
        [&] { compute::cpu::searchSorted(x, q, s, o); });
}

vp_result vp_compute_nearest_f64(vp_context* ctx,
                                 const double* xs, size_t n,
                                 const double* qs, size_t m,
                                 int32_t* out_idx) {
    if (!ctx || !out_idx || (n && !xs) || (m && !qs) ||
        n > UINT32_MAX || m > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    if (m == 0) return VP_OK;
    std::span<const double> x(xs, n), q(qs, m);
    std::span<int32_t> o(out_idx, m);
    return runSpan(ctx,
        [&](compute::Context& c) {
            return compute::nearest(c, x, q, o); },
        [&] { compute::cpu::nearest(x, q, o); });
}

uint64_t vp_crc64(const void* data, size_t bytes) {
    if (!data && bytes) return 0;
    return compute::crc64(
        std::span<const std::byte>(
            static_cast<const std::byte*>(data), bytes));
}

// ── Device-buffer ops ──────────────────────────────────────────────

vp_result vp_cop_median5(vp_context* ctx, vp_cbuf* src, vp_cbuf* dst,
                         size_t n) {
    if (!ctx || !src || !dst || n == 0 || n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    return compute::median5F32(*c, src->buf, dst->buf, uint32_t(n))
               ? VP_OK
               : fail(ctx, "median5 kernel failed", VP_ERR_BACKEND);
}

vp_result vp_cop_range(vp_context* ctx, vp_cbuf* src, vp_cbuf* dst,
                       size_t n, float lo, float hi, int mode) {
    if (!ctx || !src || !dst || n == 0 || n > UINT32_MAX ||
        mode < 0 || mode > 1)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    auto rm = mode == 0 ? compute::RangeMode::Blank
                        : compute::RangeMode::Clamp;
    return compute::rangeOpF32(*c, src->buf, dst->buf, uint32_t(n),
                              lo, hi, rm)
               ? VP_OK
               : fail(ctx, "range kernel failed", VP_ERR_BACKEND);
}

vp_result vp_cop_reduce_f32(vp_context* ctx, vp_cbuf* src, size_t n,
                            double* count, double* sum,
                            double* min, double* max) {
    if (!ctx || !src || !count || !sum || !min || !max ||
        n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    compute::ReduceResult r{};
    if (!compute::reduceF32(*c, src->buf, uint32_t(n), r))
        return fail(ctx, "reduce kernel failed", VP_ERR_BACKEND);
    *count = r.count; *sum = r.sum; *min = r.min; *max = r.max;
    return VP_OK;
}

vp_result vp_cop_reduce_f64(vp_context* ctx, vp_cbuf* src, size_t n,
                            double* count, double* sum,
                            double* min, double* max) {
    if (!ctx || !src || !count || !sum || !min || !max ||
        n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    compute::ReduceResult r{};
    if (!compute::reduceF64(*c, src->buf, uint32_t(n), r))
        return fail(ctx, "reduce kernel failed (fp64 unsupported?)",
                    VP_ERR_BACKEND);
    *count = r.count; *sum = r.sum; *min = r.min; *max = r.max;
    return VP_OK;
}

vp_result vp_cop_scan_u32(vp_context* ctx, vp_cbuf* src, vp_cbuf* dst,
                          size_t n) {
    if (!ctx || !src || !dst || n == 0 || n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    return compute::scanU32(*c, src->buf, dst->buf, uint32_t(n))
               ? VP_OK
               : fail(ctx, "scan kernel failed", VP_ERR_BACKEND);
}

vp_result vp_cop_scan_f64(vp_context* ctx, vp_cbuf* src, vp_cbuf* dst,
                          size_t n) {
    if (!ctx || !src || !dst || n == 0 || n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    return compute::scanF64(*c, src->buf, dst->buf, uint32_t(n))
               ? VP_OK
               : fail(ctx, "scan kernel failed (fp64 unsupported?)",
                      VP_ERR_BACKEND);
}

vp_result vp_cop_compact_offsets(vp_context* ctx, vp_cbuf* mask,
                                 size_t n, vp_cbuf** offsets_out) {
    if (!ctx || !mask || !offsets_out || n == 0 || n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    *offsets_out = nullptr;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    try {
        auto* b = new vp_cbuf;
        b->owner = ctx;
        // Empty buffer — compactOffsets allocates (n+1)*4 on device.
        if (!compute::compactOffsets(*c, mask->buf, uint32_t(n), b->buf))
            { delete b; return fail(ctx, "compact offsets kernel failed",
                                    VP_ERR_BACKEND); }
        *offsets_out = b;
        return VP_OK;
    } catch (...) {
        return fail(ctx, "allocation failed", VP_ERR_NOMEM);
    }
}

vp_result vp_cop_compact_apply_f32(vp_context* ctx, vp_cbuf* src,
                                   vp_cbuf* dst, vp_cbuf* mask,
                                   vp_cbuf* offsets, size_t n) {
    if (!ctx || !src || !dst || !mask || !offsets || n == 0 ||
        n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    return compute::compactApplyF32(*c, src->buf, dst->buf, mask->buf,
                                    offsets->buf, uint32_t(n))
               ? VP_OK
               : fail(ctx, "compact apply kernel failed",
                      VP_ERR_BACKEND);
}

vp_result vp_cop_compact_apply_f64(vp_context* ctx, vp_cbuf* src,
                                   vp_cbuf* dst, vp_cbuf* mask,
                                   vp_cbuf* offsets, size_t n) {
    if (!ctx || !src || !dst || !mask || !offsets || n == 0 ||
        n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    return compute::compactApplyF64(*c, src->buf, dst->buf, mask->buf,
                                    offsets->buf, uint32_t(n))
               ? VP_OK
               : fail(ctx, "compact apply kernel failed (fp64 "
                           "unsupported?)", VP_ERR_BACKEND);
}

vp_result vp_cop_searchsorted_f64(vp_context* ctx, vp_cbuf* xs,
                                  size_t n, vp_cbuf* qs, size_t m,
                                  int side, vp_cbuf* out_idx) {
    if (!ctx || !xs || !qs || !out_idx || side < 0 || side > 1 ||
        n > UINT32_MAX || m == 0 || m > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    uint32_t s = side == 0 ? 0u : 1u;
    return compute::searchSortedF64(*c, xs->buf, uint32_t(n), qs->buf,
                                    uint32_t(m), s, out_idx->buf)
               ? VP_OK
               : fail(ctx, "searchsorted kernel failed (fp64 "
                           "unsupported?)", VP_ERR_BACKEND);
}

vp_result vp_cop_nearest_f64(vp_context* ctx, vp_cbuf* xs, size_t n,
                             vp_cbuf* qs, size_t m, vp_cbuf* out_idx) {
    if (!ctx || !xs || !qs || !out_idx || m == 0 ||
        n > UINT32_MAX || m > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    return compute::nearestF64(*c, xs->buf, uint32_t(n), qs->buf,
                               uint32_t(m), out_idx->buf)
               ? VP_OK
               : fail(ctx, "nearest kernel failed (fp64 unsupported?)",
                      VP_ERR_BACKEND);
}

vp_result vp_cop_radix_sort_f64(vp_context* ctx, vp_cbuf* keys,
                                vp_cbuf* payloads, size_t n) {
    if (!ctx || !keys || !payloads || n == 0 || n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    return compute::radixSortF64(*c, keys->buf, payloads->buf,
                                 uint32_t(n))
               ? VP_OK
               : fail(ctx, "radix sort failed (fp64 unsupported?)",
                      VP_ERR_BACKEND);
}

vp_result vp_cop_dedup_keep_last(vp_context* ctx, vp_cbuf* keys,
                                 vp_cbuf* payloads, size_t n,
                                 vp_cbuf* keep_mask) {
    if (!ctx || !keys || !payloads || !keep_mask || n == 0 ||
        n > UINT32_MAX)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    return compute::dedupKeepLastF64(*c, keys->buf, payloads->buf,
                                     uint32_t(n), keep_mask->buf)
               ? VP_OK
               : fail(ctx, "dedup kernel failed (fp64 unsupported?)",
                      VP_ERR_BACKEND);
}

// ── Batched LM fit + bucket stats ─────────────────────────────────

vp_result vp_compute_lm_fit(vp_context* ctx,
                            const double* xs, size_t npts,
                            const double* ys, const double* ws,
                            const uint32_t* pt_off, size_t nc,
                            const uint32_t* model,
                            const double* p0, const double* lo,
                            const double* hi, uint32_t max_iter,
                            double* params_out, double* cost_out) {
    if (!ctx || !params_out || !cost_out || nc == 0 || npts == 0 ||
        npts > UINT32_MAX || nc > UINT32_MAX ||
        !xs || !ys || !ws || !pt_off || !model ||
        !p0 || !lo || !hi)
        return VP_ERR_INVALID_ARG;
    compute::LmFitInput in{
        {xs, npts}, {ys, npts}, {ws, npts},
        {pt_off, nc + 1}, {model, nc},
        {p0, nc * 5}, {lo, nc * 5}, {hi, nc * 5}, max_iter};
    std::span<double> po(params_out, nc * 5);
    std::span<double> co(cost_out, nc);
    auto* c = compCtx(ctx);
    bool ok = c && c->valid() &&
              c->backend() != compute::Backend::Cpu &&
              compute::lmFit(*c, in, po, co);
    if (!ok) {
        if (c && c->backend() == compute::Backend::Gpu)
            return fail(ctx, "lm_fit GPU path failed (fp64?)",
                        VP_ERR_BACKEND);
        compute::cpu::lmFit(in, po, co);
    }
    return VP_OK;
}

vp_result vp_cop_lm_fit(vp_context* ctx,
                        vp_cbuf* xs, size_t npts, vp_cbuf* ys,
                        vp_cbuf* ws, vp_cbuf* pt_off, vp_cbuf* model,
                        vp_cbuf* p0, vp_cbuf* lo, vp_cbuf* hi,
                        size_t nc, uint32_t max_iter,
                        vp_cbuf* params_out, vp_cbuf* cost_out) {
    if (!ctx || !xs || !ys || !ws || !pt_off || !model || !p0 || !lo ||
        !hi || !params_out || !cost_out || nc == 0 || npts == 0 ||
        npts > UINT32_MAX || nc > UINT32_MAX ||
        params_out->buf.size() < nc * 5 * 8 ||
        cost_out->buf.size() < nc * 8)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    return compute::lmFitBuffers(*c, xs->buf, uint32_t(npts), ys->buf,
                                 ws->buf, pt_off->buf, uint32_t(nc),
                                 model->buf, p0->buf, lo->buf, hi->buf,
                                 max_iter, params_out->buf,
                                 cost_out->buf)
               ? VP_OK
               : fail(ctx, "lm_fit kernel failed (fp64 unsupported?)",
                      VP_ERR_BACKEND);
}

vp_result vp_compute_bucket_stats_f64(vp_context* ctx,
                                      const double* xs, size_t n,
                                      const double* vals,
                                      const double* edges, size_t m,
                                      double* stats_out) {
    if (!ctx || !stats_out || m == 0 || m > UINT32_MAX ||
        (n && (!xs || !vals)) || !edges)
        return VP_ERR_INVALID_ARG;
    std::span<const double> x(xs, n), v(vals, n);
    std::span<const double> e(edges, m + 1);
    // BucketStats is 4 consecutive doubles — the ABI layout.
    static_assert(sizeof(compute::BucketStats) == 4 * sizeof(double));
    std::span<compute::BucketStats> st(
        reinterpret_cast<compute::BucketStats*>(stats_out), m);
    auto* c = compCtx(ctx);
    bool ok = c && compute::bucketStats(*c, x, v, e, st);
    if (!ok) {
        if (c && c->backend() == compute::Backend::Gpu)
            return fail(ctx, "bucket_stats GPU path failed "
                             "(fp64 atomics unsupported?)",
                        VP_ERR_BACKEND);
        compute::cpu::bucketStats(x, v, e, st);
    }
    return VP_OK;
}

vp_result vp_cop_bucket_stats_f64(vp_context* ctx, vp_cbuf* xs,
                                  size_t n, vp_cbuf* vals,
                                  vp_cbuf* edges, size_t m,
                                  vp_cbuf* stats_out) {
    if (!ctx || !xs || !vals || !edges || !stats_out || m == 0 ||
        m > UINT32_MAX || n > UINT32_MAX ||
        stats_out->buf.size() < m * 4 * 8)
        return VP_ERR_INVALID_ARG;
    compute::Context* c = nullptr;
    if (vp_result rc = needGpu(ctx, c); rc != VP_OK) return rc;
    return compute::bucketStatsF64(*c, xs->buf, uint32_t(n), vals->buf,
                                   edges->buf, uint32_t(m),
                                   stats_out->buf)
               ? VP_OK
               : fail(ctx, "bucket_stats kernel failed (fp64 atomics "
                           "unsupported?)", VP_ERR_BACKEND);
}

} // extern "C"

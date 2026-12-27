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
#include <volcano/encode/ImageEncoder.hpp>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

using namespace volcano;

// The opaque typedefs in capi.h are completed here.
struct vp_context {
    backend::BackendDesc desc;
    std::unique_ptr<backend::IBackend> backend;
    std::unique_ptr<render::Renderer> renderer;
    std::shared_ptr<compute::Context> comp;  // lazily created
    std::string lastError;
};

struct vp_figure {
    std::unique_ptr<plot::Figure> fig;
    plot::Axes* axes = nullptr;
    vp_context* owner = nullptr;   // set by vp_figure_create
};

struct vp_cbuf {
    vp_context* owner = nullptr;
    core::Buffer buf;
};

namespace {

vp_result fail(vp_context* ctx, const char* msg, vp_result rc) {
    if (ctx) ctx->lastError = msg;
    return rc;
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
        // Share the process-wide GPU context so the compute layer and
        // the renderer use one device.
        ctx->backend = backend::createHeadlessBackend(
            ctx->desc, backend::sharedGpuContext());
        if (!ctx->backend) return fail(ctx.get(),
            "no Vulkan device available", VP_ERR_BACKEND);
        ctx->renderer = std::make_unique<render::Renderer>(*ctx->backend);
    } catch (const std::exception& e) {
        return fail(ctx.get(), e.what(), VP_ERR_BACKEND);
    }
    *out = ctx.release();
    return VP_OK;
}

void vp_context_destroy(vp_context* ctx) {
    // Renderer must die before the backend it references.
    if (ctx) {
        if (ctx->renderer) ctx->renderer.reset();
        delete ctx;
    }
}

const char* vp_last_error(const vp_context* ctx) {
    return ctx ? ctx->lastError.c_str() : "null context";
}

vp_figure* vp_figure_create(vp_context* ctx) {
    if (!ctx) return nullptr;
    auto* f = new (std::nothrow) vp_figure();
    if (!f) return nullptr;
    f->fig = std::make_unique<plot::Figure>(1, 1);
    f->axes = f->fig->addAxes();
    if (!f->axes) { delete f; return nullptr; }
    f->owner = ctx;
    return f;
}

void vp_figure_destroy(vp_context* ctx, vp_figure* fig) {
    (void)ctx;
    delete fig;
}

vp_result vp_plot_line(vp_figure* fig,
                       const float* xs, const float* ys, size_t n,
                       const char* color) {
    if (!fig || !fig->axes || !validPlotArgs(xs, ys, n))
        return VP_ERR_INVALID_ARG;
    try {
        auto s = makeSeries(xs, ys, n, color, 0.0f);
        s.marker = plot::MarkerStyle::None;
        fig->axes->addPlot(std::make_unique<plot::LinePlot>(std::move(s)));
        return VP_OK;
    } catch (const std::exception&) { return VP_ERR_NOMEM; }
}

vp_result vp_plot_line_d(vp_figure* fig,
                         const double* xs, const double* ys, size_t n,
                         const char* color, const char* label,
                         double x0) {
    if (!fig || !fig->axes || !xs || !ys || n == 0)
        return VP_ERR_INVALID_ARG;
    try {
        auto s = makeSeriesD(xs, ys, n, color, label, x0);
        s.marker = plot::MarkerStyle::None;
        fig->axes->addPlot(std::make_unique<plot::LinePlot>(std::move(s)));
        return VP_OK;
    } catch (const std::exception&) { return VP_ERR_NOMEM; }
}

vp_result vp_plot_scatter(vp_figure* fig,
                          const float* xs, const float* ys, size_t n,
                          const char* color, float size) {
    if (!fig || !fig->axes || !validPlotArgs(xs, ys, n))
        return VP_ERR_INVALID_ARG;
    try {
        auto s = makeSeries(xs, ys, n, color, size);
        s.marker = plot::MarkerStyle::Circle;
        fig->axes->addPlot(std::make_unique<plot::ScatterPlot>(std::move(s)));
        return VP_OK;
    } catch (const std::exception&) { return VP_ERR_NOMEM; }
}

vp_result vp_set_title(vp_figure* fig, const char* text) {
    if (!fig || !fig->axes) return VP_ERR_INVALID_ARG;
    fig->axes->setTitle(text ? text : "");
    return VP_OK;
}

vp_result vp_set_xlabel(vp_figure* fig, const char* text) {
    if (!fig || !fig->axes) return VP_ERR_INVALID_ARG;
    fig->axes->style().xAxis.label = text ? text : "";
    return VP_OK;
}

vp_result vp_set_ylabel(vp_figure* fig, const char* text) {
    if (!fig || !fig->axes) return VP_ERR_INVALID_ARG;
    fig->axes->style().yAxis.label = text ? text : "";
    return VP_OK;
}

vp_result vp_set_grid(vp_figure* fig, int on) {
    if (!fig || !fig->axes) return VP_ERR_INVALID_ARG;
    fig->axes->style().xAxis.grid = on != 0;
    fig->axes->style().yAxis.grid = on != 0;
    return VP_OK;
}

vp_result vp_set_legend(vp_figure* fig, int on) {
    if (!fig || !fig->axes) return VP_ERR_INVALID_ARG;
    fig->axes->style().legend.visible = on != 0;
    return VP_OK;
}

vp_result vp_set_legend_loc(vp_figure* fig, const char* loc) {
    if (!fig || !fig->axes) return VP_ERR_INVALID_ARG;
    if (loc) fig->axes->style().legend.location = loc;
    return VP_OK;
}

vp_result vp_set_xlim(vp_figure* fig, float lo, float hi) {
    if (!fig || !fig->axes) return VP_ERR_INVALID_ARG;
    fig->axes->setXlim(lo, hi);
    return VP_OK;
}

vp_result vp_set_ylim(vp_figure* fig, float lo, float hi) {
    if (!fig || !fig->axes) return VP_ERR_INVALID_ARG;
    fig->axes->setYlim(lo, hi);
    return VP_OK;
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

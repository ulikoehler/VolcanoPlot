// src/capi/Capi.cpp — stable C ABI over the VolcanoPlot C++ API.
// See include/volcano/capi.h for the contract and threading rules.
#include <volcano/capi.h>

#include <volcano/backend/Backend.hpp>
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
#include <string>
#include <vector>

using namespace volcano;

// The opaque typedefs in capi.h are completed here.
struct vp_context {
    backend::BackendDesc desc;
    std::unique_ptr<backend::IBackend> backend;
    std::unique_ptr<render::Renderer> renderer;
    std::string lastError;
};

struct vp_figure {
    std::unique_ptr<plot::Figure> fig;
    plot::Axes* axes = nullptr;
    vp_context* owner = nullptr;   // set by vp_figure_create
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

bool validPlotArgs(const float* xs, const float* ys, size_t n) {
    return xs && ys && n > 0;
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
        ctx->backend = backend::createHeadlessBackend(ctx->desc);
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

} // extern "C"

// volcano/plot/plots/FillBetweenPlot.cpp
#include "volcano/plot/plots/FillBetweenPlot.hpp"
#include "volcano/render/Offload.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "../VectorEmitHelpers.hpp"
#include "volcano/render/primitives/ReduceRenderer.hpp"
#include "volcano/render/primitives/SpineRenderer.hpp"
#include "volcano/backend/Backend.hpp"
#include "FillBetweenPlotInternal.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace volcano::plot {

void FillBetweenPlot::setData(std::vector<float> x, std::vector<float> y1,
                              std::vector<float> y2) {
    const size_t n = std::min({x.size(), y1.size(), y2.size()});
    x_ = std::move(x);
    y1_ = std::move(y1);
    y2_ = std::move(y2);
    x_.resize(n);
    y1_.resize(n);
    y2_.resize(n);
    where_.clear();
    mask_.clear();
    meshBuilt_ = false;
    dataDirty_ = true;
    prepared_ = false;  // re-upload the GPU point buffer / rebuild the mesh
    touch();
}

void FillBetweenPlot::prepare(render::Renderer& r) {
    // Plain bands (no where/interpolate, bounded size) go through the
    // GPU envelope: upload {x, ymin, ymax} and let the vertex shader
    // expand the quads. No CPU triangle mesh is built.
    bool canGpuEnvelope =
        where_.empty() && !interpolate_ && x_.size() >= 2 &&
        x_.size() <= kMaxGpuEnvelopePoints &&
        render::OffloadConfig::allowGpu(
            render::OffloadConfig::global().fillbetween);
    if (canGpuEnvelope) {
        for (size_t i = 0; i < x_.size(); ++i) {
            if (!std::isfinite(x_[i]) || !std::isfinite(y1_[i]) ||
                !std::isfinite(y2_[i])) {
                canGpuEnvelope = false;
                break;
            }
        }
    }
    if (!envelope_) envelope_ = r.gpu().createEnvelopeRenderer();
    gpuEnvelope_ = canGpuEnvelope && envelope_ != nullptr;
    if (gpuEnvelope_) {
        if (dataDirty_ || envelopeData_.size() != x_.size() * 4) {
            envelopeData_.resize(x_.size() * 4);
            for (size_t i = 0; i < x_.size(); ++i) {
                envelopeData_[4 * i + 0] = x_[i];
                envelopeData_[4 * i + 1] = y2_[i];  // lower bound
                envelopeData_[4 * i + 2] = y1_[i];  // upper bound
                envelopeData_[4 * i + 3] = 0.0f;
            }
            envelopeDirty_ = true;
            dataDirty_ = false;
        }
        prepared_ = true;
        return;
    }

    if (!renderer_) renderer_ = r.gpu().createFillRenderer();

    // Store the unique data points for GPU autoscale (the triangle vertices
    // include duplicates, so we build a separate list of unique points).
    uploadedPoints_.clear();
    uploadedPoints_.reserve(x_.size() * 2);  // upper + lower
    for (size_t i = 0; i < x_.size(); ++i) {
        uploadedPoints_.push_back({x_[i], y1_[i]});
        uploadedPoints_.push_back({x_[i], y2_[i]});
    }

    gpuTess_ = r.gpu().supportsFillBetweenTess() &&
               render::OffloadConfig::allowGpu(
                   render::OffloadConfig::global().fillbetween);

    // Huge inputs defer the per-segment mesh (O(n) verts) — draw()
    // emits a per-pixel-column envelope quads path instead, or lazily
    // builds the mesh if that path does not apply.
    if (!gpuTess_ && x_.size() < (size_t{1} << 18)) {
        std::vector<Point2D> positions;
        std::vector<Color> colors;
        buildFillBetweenTriangles(x_, y1_, y2_, where_, interpolate_,
                                  positions, colors, color_);
        renderer_->upload(std::span{positions.data(), positions.size()},
                         std::span{colors.data(), colors.size()});
        meshBuilt_ = true;
    }
    prepared_ = true;
}

void FillBetweenPlot::preDraw(render::Cmd& cmd, render::Renderer&,
                              const Axes&, Rect2D) {
    if (gpuEnvelope_ && envelope_ && envelopeDirty_) {
        envelope_->update(cmd, envelopeData_);
        envelopeDirty_ = false;
    }
}

void FillBetweenPlot::draw(render::Cmd& cmd, render::Renderer& r,
                           const Axes& axes, Rect2D rect) {
    if (!prepared_) return;
    // mpl clip_on=False → clip to the whole canvas, not the axes rect.
    auto eff = clipRect(rect, r.gpu().extent());
    Rect2D vrect{eff.x, eff.y, eff.width, eff.height};

    if (!transform && pathEffects.empty()) {
        // GPU envelope: the vertex shader expands one quad per segment
        // straight from the uploaded {x, ymin, ymax} records.
        if (gpuEnvelope_ && envelope_ && envelope_->pointCount() >= 2 &&
            axes.projection().kind == ProjectionKind::Rectilinear &&
            axes.xscale().kind == ScaleKind::Linear &&
            axes.yscale().kind == ScaleKind::Linear) {
            envelope_->draw(cmd, vrect, axes.transform(), color_);
            return;
        }
        // Huge x-monotonic band on linear scales: one vertical quad per
        // pixel column covering the band's min/max envelope — raster-
        // equivalent to the per-segment mesh at ~6 verts per column
        // instead of 6 per input point.
        const float W = float(r.gpu().extent().width);
        const size_t n = x_.size();
        if (n > size_t(std::max(8192.0f, W * 4.0f)) && where_.empty() &&
            axes.projection().kind == ProjectionKind::Rectilinear &&
            axes.xscale().kind == ScaleKind::Linear &&
            axes.yscale().kind == ScaleKind::Linear &&
            std::is_sorted(x_.begin(), x_.end())) {
            const auto& vp = axes.viewport();
            float fx0 = axes.xscale().forward(vp.x.min);
            float fx1 = axes.xscale().forward(vp.x.max);
            float kx = (fx1 != fx0) ? float(rect.width) / (fx1 - fx0)
                                    : 0.0f;
            float fy0 = axes.yscale().forward(vp.y.min);
            float fy1 = axes.yscale().forward(vp.y.max);
            float ky = (fy1 != fy0) ? 1.0f / (fy1 - fy0) : 0.0f;
            const float rh = float(rect.height);
            const float inf = std::numeric_limits<float>::infinity();
            std::vector<float> mn(size_t(W), inf), mx(size_t(W), -inf);
            for (size_t i = 0; i < n; ++i) {
                float xv = x_[i], a = y1_[i], b = y2_[i];
                if (!std::isfinite(xv) || !std::isfinite(a) ||
                    !std::isfinite(b))
                    continue;
                int c = int(std::floor(float(rect.x) + (xv - fx0) * kx));
                if (c < 0 || c >= int(W)) continue;
                mn[c] = std::min(mn[c], std::min(a, b));
                mx[c] = std::max(mx[c], std::max(a, b));
            }
            std::vector<Point2D> verts;
            verts.reserve(size_t(W) * 6);
            for (int c = 0; c < int(W); ++c) {
                if (!std::isfinite(mn[c])) continue;
                float yLo = float(rect.y) + (1.0f - (mn[c] - fy0) * ky) * rh;
                float yHi = float(rect.y) + (1.0f - (mx[c] - fy0) * ky) * rh;
                float xl = float(c), xr = float(c + 1);
                verts.insert(verts.end(),
                             {{xl, yHi}, {xr, yHi}, {xl, yLo},
                              {xr, yHi}, {xr, yLo}, {xl, yLo}});
            }
            r.gpu().spine().drawTriangles(
                cmd, vrect, r.gpu().extent(), verts, color_);
            return;
        }
        // GPU band tessellation: the device emits the same trapezoids
        // and boundary triangles the CPU mesh builder produces, so the
        // per-segment mesh never crosses the boundary.
        if (gpuTess_ && axes.projection().kind == ProjectionKind::Rectilinear &&
            axes.xscale().kind == ScaleKind::Linear &&
            axes.yscale().kind == ScaleKind::Linear) {
            const auto& vp = axes.viewport();
            const float kx = vp.x.span() > 0.0f
                ? float(rect.width) / vp.x.span() : 0.0f;
            const float ky = vp.y.span() > 0.0f
                ? float(rect.height) / vp.y.span() : 0.0f;
            if (kx != 0.0f && ky != 0.0f && x_.size() >= 2) {
                if (mask_.empty()) {
                    const auto m = fillMask(x_, y1_, y2_, where_);
                    mask_.resize(m.size());
                    for (size_t i = 0; i < m.size(); ++i)
                        mask_[i] = m[i] ? 1u : 0u;
                }
                if (r.gpu().fillBetweenTess(
                        x_, y1_, y2_, mask_, interpolate_,
                        float(rect.x) - vp.x.min * kx, kx,
                        float(rect.y) + float(rect.height) +
                            vp.y.min * ky, -ky, color_,
                        gpuSoup_, gpuCount_)) {
                    r.gpu().spine().drawTrianglesGpuIndirect(
                        cmd, vrect, r.gpu().extent(), gpuSoup_, 0,
                        gpuCount_);
                    return;
                }
                gpuTess_ = false;
            }
        }
        // CPU fallback: non-linear axes, oversized bands, or a backend
        // without the envelope renderer.
        if (!renderer_) renderer_ = r.gpu().createFillRenderer();
        if (!meshBuilt_) {
            std::vector<Point2D> positions;
            std::vector<Color> colors;
            buildFillBetweenTriangles(x_, y1_, y2_, where_, interpolate_,
                                      positions, colors, color_);
            renderer_->upload(std::span{positions.data(), positions.size()},
                             std::span{colors.data(), colors.size()});
            meshBuilt_ = true;
        }
        renderer_->draw(cmd, vrect, axes.transform());
        return;
    }

    // transform=/patheffects need pixel-space geometry (the GPU path
    // bakes data coords into the vertex buffer).
    const float dpi = axes.dpi();
    auto baseMap = pxMapper(axes, rect);
    auto toPx = [&](Point2D p) {
        return transform ? transform->apply(p) : baseMap(p);
    };
    auto& spine = r.gpu().spine();
    Extent2D res = r.gpu().extent();
    auto polys = fillPolygons(x_, y1_, y2_, where_, interpolate_);

    auto fillPass = [&](Color c, Point2D off) {
        for (const auto& poly : polys) {
            std::vector<Point2D> px;
            px.reserve(poly.size());
            for (auto p : poly)
                px.push_back({toPx(p).x + off.x, toPx(p).y + off.y});
            auto tris = earClip(px);
            if (!tris.empty())
                spine.drawTriangles(cmd, vrect, res, tris, c);
        }
    };
    auto edgePass = [&](Color c, float w, Point2D off) {
        for (const auto& poly : polys) {
            std::vector<Point2D> px;
            px.reserve(poly.size() + 1);
            for (auto p : poly)
                px.push_back({toPx(p).x + off.x, toPx(p).y + off.y});
            if (px.size() >= 3) {
                px.push_back(px.front());
                spine.drawLineStrip(cmd, vrect, res, px, c, w);
            }
        }
    };

    if (pathEffects.empty()) {
        fillPass(color_, {});
        return;
    }
    for (const auto& fx : pathEffects) {
        Point2D off = fx.offsetPx(dpi);
        switch (fx.kind) {
        case PathEffect::Kind::Normal:
            fillPass(color_, {});
            break;
        case PathEffect::Kind::Stroke: {
            // mpl Stroke on a patch: fill keeps its color, the stroke
            // gets foreground/linewidth gc overrides.
            fillPass(color_, off);
            edgePass(fx.foreground.value_or(color_),
                     fx.strokeWidthPx(1.0f, dpi), off);
            break;
        }
        case PathEffect::Kind::LineShadow:
        case PathEffect::Kind::PatchShadow:
            // mpl SimplePatchShadow: filled copy, lw=0, shadow color.
            fillPass(fx.shadowFor(color_), off);
            break;
        }
        if (fx.thenNormal) fillPass(color_, {});
    }
}

void FillBetweenPlot::emitVector(render::VectorCanvas& c, const Axes& axes,
                                 Rect2D rect) {
    const float dpi = axes.dpi();
    auto baseMap = pxMapper(axes, rect);
    auto toPx = [&](Point2D p) {
        return transform ? transform->apply(p) : baseMap(p);
    };
    auto polys = fillPolygons(x_, y1_, y2_, where_, interpolate_);
    if (polys.empty()) return;

    auto pxPolys = [&](Point2D off) {
        std::vector<std::vector<Point2D>> out;
        out.reserve(polys.size());
        for (const auto& poly : polys) {
            std::vector<Point2D> px;
            px.reserve(poly.size());
            for (auto p : poly)
                px.push_back({toPx(p).x + off.x, toPx(p).y + off.y});
            out.push_back(std::move(px));
        }
        return out;
    };
    auto fillPass = [&](Color col, Point2D off) {
        for (const auto& px : pxPolys(off)) c.polygon(px, col);
    };
    auto edgePass = [&](Color col, float w, Point2D off) {
        render::VectorCanvas::Pen pen;
        pen.color = col; pen.width = w;
        for (auto px : pxPolys(off)) {
            px.push_back(px.front());
            c.polyline(px, pen);
        }
    };
    if (pathEffects.empty()) {
        fillPass(color_, {});
        return;
    }
    for (const auto& fx : pathEffects) {
        Point2D off = fx.offsetPx(dpi);
        switch (fx.kind) {
        case PathEffect::Kind::Normal:
            fillPass(color_, {});
            break;
        case PathEffect::Kind::Stroke:
            fillPass(color_, off);
            edgePass(fx.foreground.value_or(color_),
                     fx.strokeWidthPx(1.0f, dpi), off);
            break;
        case PathEffect::Kind::LineShadow:
        case PathEffect::Kind::PatchShadow:
            fillPass(fx.shadowFor(color_), off);
            break;
        }
        if (fx.thenNormal) fillPass(color_, {});
    }
}

void FillBetweenPlot::contributeToAutoscale(Viewport& v) const {
    const size_t n = std::min({x_.size(), y1_.size(), y2_.size()});
    // mpl datalim: only the where-selected (finite) points count.
    auto mask = fillMask(x_, y1_, y2_, where_);
    for (size_t i = 0; i < n; ++i) {
        if (!mask[i]) continue;
        v.x.min = std::min(v.x.min, x_[i]);
        v.x.max = std::max(v.x.max, x_[i]);
        v.y.min = std::min(v.y.min, y1_[i]);
        v.y.max = std::max(v.y.max, y1_[i]);
        v.y.min = std::min(v.y.min, y2_[i]);
        v.y.max = std::max(v.y.max, y2_[i]);
    }
}

void FillBetweenPlot::contributeToAutoscaleGpu(
    render::primitives::ReduceRenderer& reducer, Viewport& v) const {
    if (!renderer_ || gpuEnvelope_) { contributeToAutoscale(v); return; }
    // Use the FillRenderer's point buffer (which contains triangle vertices,
    // but min/max over those is the same as min/max over the data points).
    auto r = reducer.reduceMinMax2D(renderer_->pointBuffer(),
                                    renderer_->pointCount());
    if (!r) { contributeToAutoscale(v); return; }
    v.x.min = std::min(v.x.min, r->minX);
    v.x.max = std::max(v.x.max, r->maxX);
    v.y.min = std::min(v.y.min, r->minY);
    v.y.max = std::max(v.y.max, r->maxY);
}

} // namespace volcano::plot

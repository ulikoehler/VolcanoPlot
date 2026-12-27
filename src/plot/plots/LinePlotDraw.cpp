// volcano/plot/plots/LinePlotDraw.cpp
#include "volcano/plot/plots/LinePlot.hpp"
#include "volcano/render/Offload.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "volcano/render/primitives/ReduceRenderer.hpp"
#include "volcano/render/primitives/SpineRenderer.hpp"
#include "volcano/backend/Backend.hpp"
#include "volcano/plot/Stroke.hpp"
#include "volcano/text/MathText.hpp"
#include "../MarkerDraw.hpp"
#include "../VectorEmitHelpers.hpp"
#include "LinePlotInternal.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
namespace volcano::plot {
void LinePlot::preDraw(render::Cmd& cmd, render::Renderer& r,
                       const Axes& axes, Rect2D rect) {
    if (!prepared_ || series_.points.size() < 2 ||
        series_.lineStyle == LineStyle::None ||
        axes.style().sketchScale > 0.0f)
        return;
    // Sketch lines stay on the CPU stroker (they jitter per vertex).
    // Dashes now ride the GPU path too: the pattern is expanded on the
    // device from per-point cumulative arc lengths, so a dashed line no
    // longer costs a host-side stroke expansion every frame. The
    // `dashes` offload switch pins them back to the CPU when wanted.
    const float kPtPx = axes.dpi() / 72.0f;
    StrokeParams sp;
    sp.width = series_.lineWidth * kPtPx;
    sp.dashes = series_.dashes.empty()
                    ? dashPattern(series_.lineStyle, sp.width)
                    : [&] {
                          auto d = series_.dashes;
                          for (auto& v : d) v *= kPtPx;
                          return d;
                      }();
    if (!sp.dashes.empty() &&
        (render::OffloadConfig::forceCpu(
             render::OffloadConfig::global().dashes) ||
         !r.gpu().gpuLine().supportsDashes())) return;
    sp.dashOffset = series_.dashOffset * kPtPx;
    sp.join = series_.joinStyle;
    sp.cap = series_.capStyle;
    auto& gpu = r.gpu().gpuLine();
    if (!gpu.inited()) return;
    const float W = float(r.gpu().extent().width);
    const size_t huge =
        size_t(std::max(8192.0f, W * 4.0f));
    // Massively oversampled x-monotonic polylines on linear scales:
    // decimate the *data* points into a per-pixel-column envelope before
    // any data→pixel mapping — O(n) scalar pass instead of transforming
    // all n points. Only ~2 envelope verts per column get mapped.
    if (!transform && series_.points.size() > huge &&
        series_.drawStyle == DrawStyle::Default &&
        axes.projection().kind == ProjectionKind::Rectilinear &&
        axes.xscale().kind == ScaleKind::Linear &&
        axes.yscale().kind == ScaleKind::Linear) {
        const auto& vp = axes.viewport();
        float fx0 = axes.xscale().forward(vp.x.min);
        float fx1 = axes.xscale().forward(vp.x.max);
        float kx = (fx1 != fx0) ? float(rect.width) / (fx1 - fx0) : 0.0f;
        float fy0 = axes.yscale().forward(vp.y.min);
        float fy1 = axes.yscale().forward(vp.y.max);
        float ky = (fy1 != fy0) ? 1.0f / (fy1 - fy0) : 0.0f;
        float pyA = float(rect.y) + float(rect.height);
        float pyB = float(rect.height) * ky;
        // GPU envelope: the uploaded point buffer is reduced on-device by
        // a compute shader into per-pixel-column min/max — works for
        // unsorted x too (atomics), and skips the O(n) host scan.
        // Falls back to the CPU pass on failure.
        std::vector<float> mn, mx;
        // Column affine: pixel col = ax + kx * dataX  →  ax folds in the
        // viewport offset so fx0 lands at rect.x.
        const float ax = float(rect.x) - fx0 * kx;
        bool gpuOk = gpu.envelopeColumns(renderer_->pointBuffer(), renderer_->pointCount(),
            ax, kx, 0, int(W) - 1, mn, mx);
        std::vector<Point2D> px;
        bool usedGpu = gpuOk && !mn.empty();
        if (!usedGpu &&
            !std::is_sorted(series_.points.begin(), series_.points.end(),
                            [](const Point2D& a, const Point2D& b) {
                                return a.x < b.x;
                            }))
            goto noDecimate; // CPU path still needs sorted x
        for (auto& run : usedGpu
                 ? plot::envelopeRuns(mn, mx, 0)
                 : plot::envelopeDecimateData(
                       series_.points, ax, kx, 0, int(W) - 1)) {
            if (!px.empty()) px.push_back(
                {std::numeric_limits<float>::quiet_NaN(),
                 std::numeric_limits<float>::quiet_NaN()});
            for (auto p : run)
                px.push_back({p.x, pyA - (p.y - fy0) * pyB});
        }
        gpuMeshes_ = gpu.tessellate(cmd, px, sp, series_.resolvedColor());
        gpuMeshSeq_ = r.frameSeq();
        return;
    }
    // Device-side data→pixel mapping (`xform` offload switch): the data
    // points are already resident, so the closed-form scales and the
    // log/logit domain masking run in one compute pass and the stroker
    // consumes the result directly — the host never touches the points.
    // Custom mpl transforms, sketch/steps styles and non-rectilinear
    // projections stay on the CPU pass.
    if (!transform && series_.drawStyle == DrawStyle::Default &&
        series_.points.size() > huge &&
        renderer_->pointCount() == series_.points.size() &&
        axes.projection().kind == ProjectionKind::Rectilinear &&
        axes.xscale().shaderSupported() && axes.yscale().shaderSupported()) {
        render::GpuBuf pxBuf = 0;
        if (gpu.transformPoints(cmd, renderer_->pointBuffer(),
                                renderer_->pointCount(), axes.transform(),
                                rect, pxBuf)) {
            gpuMeshes_ = gpu.tessellateDevice(cmd, pxBuf,
                                              renderer_->pointCount(), sp,
                                              series_.resolvedColor());
            gpuMeshSeq_ = r.frameSeq();
            return;
        }
    }
noDecimate:
    auto px = pixelPoints(series_, axes, rect, transform.get());
    // Same envelope trick post-transform for the general case (custom
    // mpl transforms, nonlinear scales, steps draw styles).
    if (px.size() > huge &&
        std::is_sorted(px.begin(), px.end(),
                       [](const Point2D& a, const Point2D& b) {
                           return a.x < b.x;
                       })) {
        std::vector<Point2D> env;
        for (auto& run : plot::columnDecimate(px, 0, int(W) - 1)) {
            if (!env.empty()) env.push_back(
                {std::numeric_limits<float>::quiet_NaN(),
                 std::numeric_limits<float>::quiet_NaN()});
            env.insert(env.end(), run.begin(), run.end());
        }
        px = std::move(env);
    }
    gpuMeshes_ = gpu.tessellate(cmd, px, sp, series_.resolvedColor());
    gpuMeshSeq_ = r.frameSeq();
}

void LinePlot::draw(render::Cmd& cmd, render::Renderer& r,
                    const Axes& axes, Rect2D rect) {
    if (!prepared_ || series_.points.empty()) return;
    const float dpi = axes.dpi();
    if (series_.points.size() < 2 ||
        series_.lineStyle == LineStyle::None) {
        // Marker-only (linestyle 'None') still draws markers.
        if (pathEffects.empty()) {
            drawMarkersAtPoints(cmd, r, axes, rect);
            return;
        }
        for (const auto& fx : pathEffects) {
            MarkerFx mfx;
            Point2D off = fx.offsetPx(dpi);
            mfx.offset = off;
            switch (fx.kind) {
            case PathEffect::Kind::Stroke:
                mfx.edge = fx.foreground.value_or(series_.resolvedColor());
                mfx.edgeWidth = fx.strokeWidthPx(
                    std::max(series_.markerEdgeWidth * dpi / 72.0f, 0.5f), dpi);
                break;
            case PathEffect::Kind::LineShadow:
            case PathEffect::Kind::PatchShadow: {
                Color sc = fx.shadowFor(series_.resolvedColor());
                mfx.face = sc; mfx.edge = sc;
                break;
            }
            case PathEffect::Kind::Normal:
                drawMarkersAtPoints(cmd, r, axes, rect);
                break;
            }
            if (fx.kind != PathEffect::Kind::Normal)
                drawMarkersAtPoints(cmd, r, axes, rect, &mfx);
            if (fx.thenNormal)
                drawMarkersAtPoints(cmd, r, axes, rect);
        }
        return;
    }

    // Lazily mapped pixel points — massively oversampled lines drawn
    // from the GPU-tessellated envelope mesh skip the n-point map.
    std::optional<std::vector<Point2D>> pxHold;
    auto px = [&]() -> std::vector<Point2D>& {
        if (!pxHold) {
            pxHold = pixelPoints(series_, axes, rect, transform.get());
            // xkcd-style sketch wobble (path.sketch).
            if (axes.style().sketchScale > 0.0f)
                *pxHold = sketchPolyline(*pxHold,
                                         axes.style().sketchScale * 2.0f,
                                         axes.style().sketchLength);
        }
        return *pxHold;
    };

    const float kPtPx = dpi / 72.0f;
    StrokeParams sp;
    sp.width = series_.lineWidth * kPtPx;
    sp.dashes = series_.dashes.empty()
                    ? dashPattern(series_.lineStyle, sp.width)
                    : [&] {
                          auto d = series_.dashes;
                          for (auto& v : d) v *= kPtPx;
                          return d;
                      }();
    sp.dashOffset = series_.dashOffset * kPtPx;
    sp.join = series_.joinStyle;
    sp.cap = series_.capStyle;

    // mpl clip_on=False → clip to the whole canvas, not the axes rect.
    auto eff = clipRect(rect, r.gpu().extent());
    Rect2D clip{eff.x, eff.y, eff.width, eff.height};
    Extent2D res = r.gpu().extent();
    auto& spine = r.gpu().spine();

    // Solid lines were tessellated on the GPU in preDraw; dashes and
    // patheffects passes fall back to the CPU stroker.
    auto linePass = [&](const StrokeParams& ps, Color color,
                        Point2D off) {
        std::vector<Point2D> pts;
        std::span<const Point2D> src = px();
        if (off.x != 0.0f || off.y != 0.0f) {
            pts.reserve(px().size());
            for (auto p : px()) pts.push_back({p.x + off.x, p.y + off.y});
            src = pts;
        }
        auto mesh = strokePolyline(src, ps);
        spine.drawTriangles(cmd, clip, res, mesh.verts, color);
    };
    auto normalLine = [&] {
        // gapcolor: solid underlay first, dashed line on top.
        if (series_.gapColor.a > 0.0f && !sp.dashes.empty()) {
            StrokeParams solid = sp;
            solid.dashes.clear();
            linePass(solid, series_.gapColor, {});
        }
        if (gpuMeshSeq_ == r.frameSeq() && !gpuMeshes_.empty()) {
            for (auto& m : gpuMeshes_)
                spine.drawTrianglesGpu(cmd, clip, res, m.buffer,
                                       m.firstVertex * 6 * sizeof(float),
                                       m.vertexCount);
        } else {
            linePass(sp, series_.resolvedColor(), {});
        }
    };

    if (pathEffects.empty()) {
        normalLine();
        // Markers at each vertex (matplotlib plot marker=...).
        drawMarkersAtPoints(cmd, r, axes, rect);
        return;
    }

    // mpl patheffects: each entry produces its under-pass in list order;
    // Normal / thenNormal run the plain draw at that position.
    for (const auto& fx : pathEffects) {
        Point2D off = fx.offsetPx(dpi);
        MarkerFx mfx;
        mfx.offset = off;
        bool markerPass = true;
        switch (fx.kind) {
        case PathEffect::Kind::Normal:
            normalLine();
            drawMarkersAtPoints(cmd, r, axes, rect);
            markerPass = false;
            break;
        case PathEffect::Kind::Stroke: {
            // mpl Stroke: same path, gc overrides (linewidth/foreground).
            StrokeParams s2 = sp;
            s2.width = fx.strokeWidthPx(series_.lineWidth * dpi / 72.0f, dpi);
            Color fc = fx.foreground.value_or(series_.resolvedColor());
            if (fx.alpha) fc.a = *fx.alpha;
            linePass(s2, fc, off);
            mfx.edge = fc;
            mfx.edgeWidth = fx.strokeWidthPx(
                std::max(series_.markerEdgeWidth * dpi / 72.0f, 0.5f), dpi);
            break;
        }
        case PathEffect::Kind::LineShadow:
        case PathEffect::Kind::PatchShadow: {
            // mpl shadows: same geometry offset, flat shadow color.
            Color sc = fx.shadowFor(series_.resolvedColor());
            linePass(sp, sc, off);
            mfx.face = sc;
            mfx.edge = sc;
            break;
        }
        }
        if (markerPass)
            drawMarkersAtPoints(cmd, r, axes, rect, &mfx);
        if (fx.thenNormal) {
            normalLine();
            drawMarkersAtPoints(cmd, r, axes, rect);
        }
    }
}
} // namespace volcano::plot

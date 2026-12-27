// volcano/plot/plots/ScatterPlot.cpp
#include "volcano/plot/plots/ScatterPlot.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "volcano/render/primitives/ReduceRenderer.hpp"
#include "volcano/backend/Backend.hpp"
#include "volcano/text/MathText.hpp"
#include "../MarkerDraw.hpp"
#include "../VectorEmitHelpers.hpp"

#include <algorithm>
#include <limits>

namespace volcano::plot {
void ScatterPlot::draw(render::Cmd& cmd, render::Renderer& r,
                       const Axes& axes, Rect2D rect) {
    if (!prepared_) return;
    // Datashader-style density splatting: points accumulate into a
    // per-pixel density grid on the device and the grid is drawn through
    // the colormap — no marker geometry at all.
    if (splat_ && !transform && pathEffects.empty() &&
        !series_.markerPath && series_.markerTex.empty() &&
        !axes.xscale().clipsDomain() && !axes.yscale().clipsDomain() &&
        axes.projection().kind == ProjectionKind::Rectilinear &&
        axes.xscale().kind == ScaleKind::Linear &&
        axes.yscale().kind == ScaleKind::Linear) {
        const uint32_t W = uint32_t(std::max(1.0f, std::ceil(float(rect.width))));
        const uint32_t H = uint32_t(std::max(1.0f, std::ceil(float(rect.height))));
        const auto& vp = axes.viewport();
        const float kx = vp.x.span() > 0.0f
            ? float(rect.width) / vp.x.span() : 0.0f;
        const float ky = vp.y.span() > 0.0f
            ? float(rect.height) / vp.y.span() : 0.0f;
        if (kx != 0.0f && ky != 0.0f && !series_.points.empty()) {
            splatXY_.clear();
            splatXY_.reserve(series_.points.size() * 2);
            for (const auto& p : series_.points) {
                splatXY_.push_back(p.x);
                splatXY_.push_back(p.y);
            }
            render::GpuTex dens = 0, cmapTex = 0;
            const Colormap& cm = cmap_ ? *cmap_ : colormaps::viridis();
            if (r.gpu().scatterSplat(splatXY_, W, H,
                                     -vp.x.min * kx, kx,
                                     float(H) + vp.y.min * ky, -ky,
                                     splatRadius_, splatMaxDensity_, cm,
                                     dens, cmapTex)) {
                const float params[8] = {0.0f, 0.0f, 1.0f, 0.0f,
                                         splatMaxDensity_, 0.0f, 0.0f,
                                         float(W)};
                const Transform2D ident = axes.transform();
                if (r.gpu().drawImageTex(cmd, rect, &ident, dens, cmapTex,
                                         params)) return;
            }
            splat_ = false;   // fall back to markers for good
        }
    }
    // mpl clip_on=False → clip to the whole canvas, not the axes rect.
    auto eff = clipRect(rect, r.gpu().extent());
    Rect2D vrect{eff.x, eff.y, eff.width, eff.height};

    // Custom Path / TeX markers, domain-limited scales (log/logit
    // masks out-of-domain points), artist transforms (mpl transform=),
    // explicit marker edge colors (mpl edgecolors=), and path effects
    // bypass the SDF point pipeline and draw markers CPU-side so
    // invalid points can be dropped, edges stroked, and passes
    // recolored.
    bool clip = axes.xscale().clipsDomain() || axes.yscale().clipsDomain();
    bool hasEdge = series_.markerEdgeColor &&
                   series_.markerEdgeColor->a > 0.0f;
    if (series_.markerPath || !series_.markerTex.empty() || clip ||
        transform || !pathEffects.empty() || hasEdge) {
        const float dpi = axes.dpi();
        std::vector<Point2D> px;
        std::vector<size_t> kept;  // source index per kept point
        px.reserve(series_.points.size());
        for (size_t i = 0; i < series_.points.size(); ++i) {
            const auto& p = series_.points[i];
            if (!transform &&
                (!pointInDomain(p, axes.xscale(), axes.yscale()) ||
                 !std::isfinite(p.x) || !std::isfinite(p.y)))
                continue;
            Point2D q = transform ? transform->apply(p)
                : [&] {
                      auto f = axes.dataToFraction(p);
                      return Point2D{
                          rect.x + f.x * float(rect.width),
                          rect.y + (1.0f - f.y) * float(rect.height)};
                  }();
            px.push_back(q);
            kept.push_back(i);
        }
        // Per-point c=/s= arrays, filtered to the kept points.
        pcCache_.clear();
        psCache_.clear();
        if (!array_.empty() || !colors_.empty() || !sizes_.empty()) {
            auto allC = pointColors();
            auto allS = pointSizes();
            pcCache_.reserve(kept.size());
            psCache_.reserve(kept.size());
            for (size_t i : kept) {
                if (!allC.empty()) pcCache_.push_back(allC[i]);
                psCache_.push_back(allS[i]);
            }
        }
        const float mew = std::max(series_.markerEdgeWidth * dpi / 72.0f, 0.5f);
        // series_.size is in points (mpl markersize) — convert at the
        // effective render dpi.
        const float sizePx = series_.size * dpi / 72.0f;
        auto normalPass = [&](Point2D off) {
            if (off.x || off.y)
                for (auto& p : px) { p.x += off.x; p.y += off.y; }
            if (series_.markerPath)
                drawMarkersPx(r, cmd, vrect, px,
                              markerGeom(*series_.markerPath), sizePx,
                              series_.resolvedColor(), mew,
                              series_.applyAlpha(series_.markerFaceColor),
                              series_.applyAlpha(series_.markerEdgeColor),
                              pcCache_, psCache_);
            else if (!series_.markerTex.empty())
                drawTexMarkersPx(r, cmd, vrect, px, series_.markerTex,
                                 series_.resolvedColor(), sizePx);
            else {
                auto g = markerGeom(series_.marker, series_.markerNumsides,
                                    series_.markerAngle);
                if (series_.markerFill == MarkerFill::None ||
                    (series_.applyAlpha(series_.markerFaceColor) && series_.applyAlpha(series_.markerFaceColor)->a == 0))
                    g.filled = false;
                std::optional<render::primitives::MarkerParams> sdf;
                if (g.filled && series_.markerFill == MarkerFill::Full)
                    sdf = render::primitives::MarkerParams{
                        static_cast<float>(series_.marker),
                        static_cast<float>(series_.markerFill),
                        static_cast<float>(series_.markerNumsides),
                        series_.markerAngle};
                drawMarkersPx(r, cmd, vrect, px, g, sizePx,
                              series_.resolvedColor(), mew,
                              series_.applyAlpha(series_.markerFaceColor),
                              series_.applyAlpha(series_.markerEdgeColor),
                              pcCache_, psCache_, sdf);
            }
        };
        if (pathEffects.empty()) {
            normalPass({});
            return;
        }
        for (const auto& fx : pathEffects) {
            Point2D off = fx.offsetPx(dpi);
            std::optional<Color> faceOv, edgeOv;
            float ew = mew;
            switch (fx.kind) {
            case PathEffect::Kind::Normal:
                normalPass({});
                continue;
            case PathEffect::Kind::Stroke:
                edgeOv = fx.foreground.value_or(series_.resolvedColor());
                ew = fx.strokeWidthPx(mew, dpi);
                break;
            case PathEffect::Kind::LineShadow:
            case PathEffect::Kind::PatchShadow: {
                Color sc = fx.shadowFor(series_.resolvedColor());
                faceOv = sc;
                edgeOv = sc;
                break;
            }
            }
            // Offset marker pass with overridden colors.
            std::vector<Point2D> opx = px;
            for (auto& p : opx) { p.x += off.x; p.y += off.y; }
            if (series_.markerPath) {
                drawMarkersPx(r, cmd, vrect, opx,
                              markerGeom(*series_.markerPath), sizePx,
                              series_.resolvedColor(), ew,
                              faceOv ? faceOv : series_.applyAlpha(series_.markerFaceColor),
                              edgeOv ? edgeOv : series_.applyAlpha(series_.markerEdgeColor),
                              {}, psCache_);
            } else if (!series_.markerTex.empty()) {
                drawTexMarkersPx(r, cmd, vrect, opx, series_.markerTex,
                                 faceOv.value_or(series_.resolvedColor()),
                                 sizePx);
            } else {
                auto g = markerGeom(series_.marker, series_.markerNumsides,
                                    series_.markerAngle);
                if (series_.markerFill == MarkerFill::None ||
                    (series_.applyAlpha(series_.markerFaceColor) && series_.applyAlpha(series_.markerFaceColor)->a == 0))
                    g.filled = false;
                std::optional<render::primitives::MarkerParams> sdf;
                if (g.filled && !faceOv &&
                    series_.markerFill == MarkerFill::Full)
                    sdf = render::primitives::MarkerParams{
                        static_cast<float>(series_.marker),
                        static_cast<float>(series_.markerFill),
                        static_cast<float>(series_.markerNumsides),
                        series_.markerAngle};
                drawMarkersPx(r, cmd, vrect, opx, g, sizePx,
                              series_.resolvedColor(), ew,
                              faceOv ? faceOv : series_.applyAlpha(series_.markerFaceColor),
                              edgeOv ? edgeOv : series_.applyAlpha(series_.markerEdgeColor),
                              {}, psCache_, sdf);
            }
            if (fx.thenNormal) normalPass({});
        }
        return;
    }

    Transform2D t = axes.transform();
    render::primitives::MarkerParams mp{
        .code = static_cast<float>(static_cast<int>(series_.marker)),
        .fill = static_cast<float>(static_cast<int>(series_.markerFill)),
        .numsides = static_cast<float>(series_.markerNumsides),
        .angle = series_.markerAngle,
    };
    renderer_->draw(cmd, vrect, t,
                   static_cast<uint32_t>(series_.points.size()), mp);
}
} // namespace volcano::plot

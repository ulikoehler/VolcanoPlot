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
void ScatterPlot::emitVector(render::VectorCanvas& c, const Axes& axes,
                             Rect2D rect) {
    const float dpi = axes.dpi();
    auto baseMapper = pxMapper(axes, rect);
    auto toPx = [&](Point2D p) -> Point2D {
        return transform ? transform->apply(p) : baseMapper(p);
    };
    // Mask out-of-domain data (log/logit); NaN points are skipped by
    // emitMarkerAt. Custom transforms bypass the data scales.
    std::vector<Point2D> masked;
    std::span<const Point2D> src = series_.points;
    std::vector<size_t> kept;  // source index per kept point
    if (!transform &&
        (axes.xscale().clipsDomain() || axes.yscale().clipsDomain())) {
        for (size_t i = 0; i < src.size(); ++i)
            if (pointInDomain(src[i], axes.xscale(), axes.yscale())) {
                masked.push_back(src[i]);
                kept.push_back(i);
            }
        src = masked;
    }
    // Per-point c=/s= arrays aligned to the (masked) emitted points.
    pcCache_.clear();
    psCache_.clear();
    if (!array_.empty() || !colors_.empty() || !sizes_.empty()) {
        auto allC = pointColors();
        auto allS = pointSizes();
        pcCache_.reserve(src.size());
        psCache_.reserve(src.size());
        if (kept.empty()) {
            pcCache_ = allC;
            psCache_ = allS;
        } else {
            for (size_t i : kept) {
                if (!allC.empty()) pcCache_.push_back(allC[i]);
                psCache_.push_back(allS[i]);
            }
        }
    }
    // TeX marker: emit the Unicode-flattened glyph string centered per
    // point (approximate centering — writers lack font metrics).
    const float kPtPxV = dpi / 72.0f;
    const float sizePxV = series_.size * kPtPxV;
    if (!series_.markerTex.empty()) {
        auto uni = text::mathTextToUnicode(series_.markerTex);
        const float halfW = sizePxV * 0.3f * float(uni.size());
        for (const auto& dp : src) {
            auto p = toPx(dp);
            if (!std::isfinite(p.x) || !std::isfinite(p.y)) continue;
            c.text({p.x - halfW, p.y + sizePxV * 0.35f},
                   uni, sizePxV, series_.resolvedColor());
        }
        return;
    }
    auto g = series_.markerPath
        ? markerGeom(*series_.markerPath)
        : markerGeom(series_.marker, series_.markerNumsides,
                     series_.markerAngle);
    bool fill = series_.markerFill != MarkerFill::None;
    Color baseC = fill ? series_.resolvedColor() : Color::transparent();
    float mew = std::max(1.0f, sizePxV * 0.1f);
    // Per-point colors feed the marker face unless an explicit
    // markerfacecolor overrides (mpl scatter c= maps the face).
    std::optional<Color> faceOv = series_.applyAlpha(series_.markerFaceColor);
    auto pass = [&](Point2D off, Color fc, std::optional<Color> edge,
                    float ew) {
        auto offPx = [&](Point2D p) {
            auto q = toPx(p);
            return Point2D{q.x + off.x, q.y + off.y};
        };
        emitMarkerAt(c, offPx, src, g, sizePxV, fc, ew,
                     std::nullopt, edge, {}, psCache_);
    };
    auto passColored = [&](Point2D off, std::optional<Color> edge,
                           float ew) {
        auto offPx = [&](Point2D p) {
            auto q = toPx(p);
            return Point2D{q.x + off.x, q.y + off.y};
        };
        emitMarkerAt(c, offPx, src, g, sizePxV, baseC, ew,
                     faceOv, edge, pcCache_, psCache_);
    };
    if (pathEffects.empty()) {
        // mpl: explicit edgecolors= strokes each marker at linewidths.
        if (series_.markerEdgeColor &&
            series_.markerEdgeColor->a > 0.0f)
            passColored({}, series_.applyAlpha(series_.markerEdgeColor),
                        std::max(series_.markerEdgeWidth * dpi / 72.0f, 0.5f));
        else
            passColored({}, std::nullopt, mew);
        return;
    }
    for (const auto& fx : pathEffects) {
        Point2D off = fx.offsetPx(dpi);
        switch (fx.kind) {
        case PathEffect::Kind::Normal:
            passColored({}, std::nullopt, mew);
            break;
        case PathEffect::Kind::Stroke:
            pass(off, baseC,
                 fx.foreground.value_or(series_.resolvedColor()),
                 fx.strokeWidthPx(mew, dpi));
            break;
        case PathEffect::Kind::LineShadow:
        case PathEffect::Kind::PatchShadow: {
            Color sc = fx.shadowFor(series_.resolvedColor());
            pass(off, sc, sc, mew);
            break;
        }
        }
        if (fx.thenNormal) passColored({}, std::nullopt, mew);
    }
}
} // namespace volcano::plot

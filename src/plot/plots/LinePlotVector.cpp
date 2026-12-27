// volcano/plot/plots/LinePlotVector.cpp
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
void LinePlot::emitVector(render::VectorCanvas& c, const Axes& axes,
                          Rect2D rect) {
    if (series_.points.empty()) return;
    const float dpi = axes.dpi();
    auto toPx = [&](Point2D p) {
        if (transform) return transform->apply(p);
        auto f = axes.dataToFraction(p);
        return Point2D{rect.x + f.x * float(rect.width),
                       rect.y + (1.0f - f.y) * float(rect.height)};
    };
    // Mask out-of-domain data (log/logit) — NaN points split polylines
    // and are skipped by emitMarkerAt. A custom transform bypasses the
    // data scales (mpl transform=).
    std::vector<Point2D> masked;
    std::span<const Point2D> src = series_.points;
    if (!transform &&
        (axes.xscale().clipsDomain() || axes.yscale().clipsDomain())) {
        masked = maskPointsForScales(src, axes.xscale(), axes.yscale());
        src = masked;
    }

    auto shifted = [](std::span<const Point2D> pts, Point2D off) {
        std::vector<Point2D> out;
        out.reserve(pts.size());
        for (auto p : pts) out.push_back({p.x + off.x, p.y + off.y});
        return out;
    };
    const float kPtPx = dpi / 72.0f;
    render::VectorCanvas::Pen pen;
    pen.color = series_.resolvedColor();
    pen.width = series_.lineWidth * kPtPx;
    pen.dashes = series_.dashes.empty()
        ? dashPattern(series_.lineStyle, pen.width)
        : [&] {
              auto d = series_.dashes;
              for (auto& v : d) v *= kPtPx;
              return d;
          }();
    pen.dashOffset = series_.dashOffset * kPtPx;
    pen.join = series_.joinStyle;
    pen.cap = series_.capStyle;

    // Marker geometry shared by all passes.
    MarkerGeom mg{};
    bool drawMarkers = series_.size > 0;
    const float mew = std::max(series_.markerEdgeWidth * kPtPx, 0.5f);
    if (drawMarkers) {
        if (series_.markerPath) mg = markerGeom(*series_.markerPath);
        else if (series_.marker != MarkerStyle::None)
            mg = markerGeom(series_.marker, series_.markerNumsides,
                            series_.markerAngle);
        else drawMarkers = false;
    }
    bool markerFilled = series_.markerFill != MarkerFill::None;
    auto faceOv = series_.applyAlpha(series_.markerFaceColor);
    auto edgeOv = series_.applyAlpha(series_.markerEdgeColor);
    if (faceOv && faceOv->a == 0) markerFilled = false;

    auto markerPositions = [&]() -> std::vector<Point2D> {
        std::vector<Point2D> mpx;
        mpx.reserve(src.size());
        for (const auto& dp : src) {
            auto p = toPx(dp);
            if (std::isfinite(p.x) && std::isfinite(p.y))
                mpx.push_back(p);
        }
        return mpx;
    };
    auto markerPass = [&](const std::vector<Point2D>& mpx, Point2D off,
                          std::optional<Color> face,
                          std::optional<Color> edge, float ew) {
        MarkerGeom g = mg;
        if (!markerFilled && !face) g.filled = false;
        for (auto p : mpx)
            emitMarkerPx(c, {p.x + off.x, p.y + off.y}, g,
                         series_.size * kPtPx,
                         pen.color, ew,
                         face ? face : faceOv,
                         edge ? edge : edgeOv);
    };
    // mpl `markevery` subsamples the marker positions.
    std::vector<Point2D> mpx;
    if (drawMarkers) {
        mpx = markerPositions();
        if (series_.markevery) {
            auto idx = markerIndices(series_, mpx,
                std::hypot(float(rect.width), float(rect.height)));
            std::vector<Point2D> sub;
            for (size_t i : idx) sub.push_back(mpx[i]);
            mpx = std::move(sub);
        }
    }

    const bool hasLine = series_.lineStyle != LineStyle::None &&
                         series_.points.size() >= 2;
    std::vector<Point2D> px;
    if (hasLine) {
        auto pts = applyDrawStyle(src, series_.drawStyle);
        px.reserve(pts.size());
        for (const auto& p : pts) px.push_back(toPx(p));
        if (axes.style().sketchScale > 0.0f)
            px = sketchPolyline(px, axes.style().sketchScale * 2.0f,
                                axes.style().sketchLength);
    }
    auto normalLine = [&] {
        if (!hasLine) return;
        if (series_.gapColor.a > 0.0f && !pen.dashes.empty()) {
            auto solid = pen; solid.color = series_.gapColor;
            solid.dashes.clear();
            c.polyline(px, solid);
        }
        c.polyline(px, pen);
    };
    auto normalMarkers = [&] {
        if (drawMarkers)
            markerPass(mpx, {}, std::nullopt, std::nullopt, mew);
    };
    auto normalAll = [&] { normalLine(); normalMarkers(); };

    if (pathEffects.empty()) {
        // markerTex markers keep their text path.
        if (drawMarkers && !series_.markerTex.empty()) {
            normalLine();
            auto uni = text::mathTextToUnicode(series_.markerTex);
            const float texSz = series_.size * kPtPx;
            const float halfW = texSz * 0.3f * float(uni.size());
            for (auto p : mpx)
                c.text({p.x - halfW, p.y + texSz * 0.35f},
                       uni, texSz, pen.color);
            return;
        }
        normalAll();
        return;
    }

    // mpl patheffects: under-passes in list order.
    for (const auto& fx : pathEffects) {
        Point2D off = fx.offsetPx(dpi);
        switch (fx.kind) {
        case PathEffect::Kind::Normal:
            normalAll();
            break;
        case PathEffect::Kind::Stroke: {
            Color fc = fx.foreground.value_or(pen.color);
            if (hasLine) {
                auto s2 = pen;
                s2.width = fx.strokeWidthPx(series_.lineWidth * dpi / 72.0f, dpi);
                s2.color = fc;
                c.polyline(shifted(px, off), s2);
            }
            if (drawMarkers)
                markerPass(mpx, off, faceOv, fc,
                           fx.strokeWidthPx(mew, dpi));
            break;
        }
        case PathEffect::Kind::LineShadow:
        case PathEffect::Kind::PatchShadow: {
            Color sc = fx.shadowFor(pen.color);
            if (hasLine) {
                auto s2 = pen; s2.color = sc;
                c.polyline(shifted(px, off), s2);
            }
            if (drawMarkers)
                markerPass(mpx, off, sc, sc, mew);
            break;
        }
        }
        if (fx.thenNormal) normalAll();
    }
}
} // namespace volcano::plot

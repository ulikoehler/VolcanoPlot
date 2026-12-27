// volcano/plot/plots/LinePlotMarkers.cpp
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
void LinePlot::drawMarkersAtPoints(render::Cmd& cmd,
                                   render::Renderer& r,
                                   const Axes& axes, Rect2D rect,
                                   const MarkerFx* fx) {
    if (series_.size <= 0 || series_.marker == MarkerStyle::None) return;
    // series_.size is in points (mpl markersize) — convert at the
    // effective render dpi.
    const float sizePx = series_.size * axes.dpi() / 72.0f;
    auto eff = clipRect(rect, r.gpu().extent());
    Rect2D clip{eff.x, eff.y, eff.width, eff.height};
    Point2D off = fx ? fx->offset : Point2D{0.0f, 0.0f};
    std::vector<Point2D> px;
    px.reserve(series_.points.size());
    for (const auto& p : series_.points) {
        // Drop out-of-domain points (log/logit scales mask them).
        if (!transform &&
            (!pointInDomain(p, axes.xscale(), axes.yscale()) ||
             !std::isfinite(p.x) || !std::isfinite(p.y)))
            continue;
        Point2D q = transform ? transform->apply(p)
            : [&] {
                  auto f = axes.dataToFraction(p);
                  return Point2D{rect.x + f.x * float(rect.width),
                                 rect.y + (1.0f - f.y) * float(rect.height)};
              }();
        px.push_back({q.x + off.x, q.y + off.y});
    }
    if (series_.markevery) {
        auto idx = markerIndices(series_, px,
                                 std::hypot(float(rect.width),
                                            float(rect.height)));
        std::vector<Point2D> sub;
        sub.reserve(idx.size());
        for (size_t i : idx) sub.push_back(px[i]);
        px = std::move(sub);
    }
    const float mew = fx && fx->edgeWidth >= 0.0f
        ? fx->edgeWidth
        : std::max(series_.markerEdgeWidth * axes.dpi() / 72.0f, 0.5f);
    Color lineC = series_.resolvedColor();
    auto face = series_.applyAlpha(series_.markerFaceColor);
    auto edge = series_.applyAlpha(series_.markerEdgeColor);
    if (fx && fx->face) face = *fx->face;
    if (fx && fx->edge) edge = *fx->edge;
    if (series_.markerPath) {
        drawMarkersPx(r, cmd, clip, px, markerGeom(*series_.markerPath),
                      sizePx, lineC, mew, face, edge);
    } else if (!series_.markerTex.empty()) {
        drawTexMarkersPx(r, cmd, clip, px, series_.markerTex,
                         fx && fx->face ? *fx->face : lineC, sizePx);
    } else if (series_.marker != MarkerStyle::None) {
        auto g = markerGeom(series_.marker, series_.markerNumsides,
                            series_.markerAngle);
        // MarkerFill::None → mpl fillstyle='none' (unfilled marker).
        bool filled = series_.markerFill != MarkerFill::None;
        if (face && face->a == 0)
            filled = false;
        if (!filled) g.filled = false;
        std::optional<render::primitives::MarkerParams> sdf;
        if (g.filled && series_.markerFill == MarkerFill::Full)
            sdf = render::primitives::MarkerParams{
                static_cast<float>(series_.marker),
                static_cast<float>(series_.markerFill),
                static_cast<float>(series_.markerNumsides),
                series_.markerAngle};
        drawMarkersPx(r, cmd, clip, px, g, sizePx, lineC,
                      mew, face, edge, {}, {}, sdf);
    }
}
} // namespace volcano::plot

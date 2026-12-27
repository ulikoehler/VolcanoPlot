// Split from VectorRenderer.cpp — see VectorRenderer.cpp for the pass order.
#include "volcano/render/VectorRenderer.hpp"
#include "volcano/plot/Annotation.hpp"
#include "volcano/plot/Colormap.hpp"
#include "volcano/plot/Normalize.hpp"
#include "volcano/plot/Stroke.hpp"
#include "TickLayout.hpp"
#include "RotatedText.hpp"
#include "VectorRendererInternal.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

namespace volcano::render {

// ─── annotations ────────────────────────────────────────────────────────────

void VectorRenderer::emitAnnotations(const plot::Axes& axes, Rect2D rect,
                                     VectorCanvas& c) {
    const float figDpi = axes.figure()
        ? axes.figure()->dpi() : axes.style().dpi;
    plot::Extent2D figExtent = extent_;
    float dpi = figDpi;
    auto clipped = [&](const auto& fn, bool clipOn) {
        if (clipOn) c.pushClip(rect);
        fn();
        if (clipOn) c.popClip();
    };

    for (const auto& t : axes.texts()) {
        if (!t.visible || t.detached || t.text.empty()) continue;
        // mpl transform= overrides the coord system entirely.
        auto pos = t.transform
            ? t.transform->apply({t.x, t.y})
            : plot::toDisplay(t.x, t.y, t.coords, rect, figExtent, axes,
                              dpi, t.xyOffsetX, t.xyOffsetY);
        auto m = measure(t.text, t.fontSize * dpi / (72.0f * 16.0f));
        {
            auto al = plot::alignText(pos, t.halign, t.valign,
                                      m.width, m.height, m.ascent);
            t.drawBox = {int32_t(al.x), int32_t(al.y - m.ascent),
                         uint32_t(m.width), uint32_t(m.height)};
        }
        clipped([&] {
            if (t.hasBbox || t.bboxFaceColor.a > 0.0f) {
                auto al = plot::alignText(pos, t.halign, t.valign,
                                          m.width, m.height, m.ascent);
                emitTextBbox(c, al.x, al.y - m.ascent,
                             m.width, m.height, t.bboxPadding,
                             t.bboxFaceColor, t.bboxEdgeColor,
                             t.bboxEdgeWidth, t.boxStyle,
                             t.fontSize * dpi / 72.0f);
            }
            auto dp = plot::alignText(pos, t.halign, t.valign,
                                      m.width, m.height, m.ascent);
            richTextFx(c, t.pathEffects, t.text, dp.x, dp.y, t.color,
                       t.fontSize * dpi / (72.0f * 16.0f), t.rotation,
                       t.halign, dpi);
        }, t.clipOn);
    }

    for (const auto& a : axes.annotations()) {
        if (a.detached) continue;
        auto dataPos = plot::toDisplay(a.xy[0], a.xy[1], a.xyCoords,
                                       rect, figExtent, axes, dpi);
        auto textPos = plot::toDisplay(a.xyText[0], a.xyText[1],
                                       a.xyTextCoords, rect, figExtent, axes,
                                       dpi, a.textOffsetX, a.textOffsetY);
        textPos.x += a.dragOffset.x;
        textPos.y += a.dragOffset.y;
        clipped([&] {
            if (a.arrowStyle != plot::ArrowStyle::None) {
                auto path = plot::connectionPath(textPos, dataPos,
                                                 a.connection,
                                                 a.shrinkA, a.shrinkB);
                if (path.size() >= 2 && a.arrowSpec) {
                    auto spec = *a.arrowSpec;
                    spec.mutationSize *= dpi / 72.0f;
                    auto geo = plot::buildArrowGeometry(
                        path, spec, a.arrowWidth);
                    // Optional artist clip path (data coords → px ring).
                    std::vector<plot::Point2D> ring;
                    if (a.clipPath) {
                        auto subs = a.clipPath->toPolylines();
                        const plot::Path::Subpath* best = nullptr;
                        for (auto& sp : subs)
                            if (!best ||
                                sp.points.size() > best->points.size())
                                best = &sp;
                        if (best && best->points.size() >= 3)
                            for (auto p : best->points) {
                                auto f2 = axes.dataToFraction(p);
                                ring.push_back(
                                    {rect.x + f2.x * float(rect.width),
                                     rect.y + (1.0f - f2.y) *
                                                  float(rect.height)});
                            }
                    }
                    Pen p = penOf(a.arrowColor, a.arrowWidth);
                    for (auto& s : geo.strokes) {
                        if (ring.empty()) {
                            c.polyline(s, p);
                        } else {
                            for (auto& piece :
                                 plot::clipPolylineToPolygon(
                                     std::span<const plot::Point2D>{s},
                                     ring))
                                c.polyline(piece, p);
                        }
                    }
                    for (auto& f : geo.fills) {
                        if (ring.empty()) {
                            c.polygon(f, a.arrowColor);
                        } else {
                            auto tris = plot::clipTrianglesToPolygon(
                                plot::earClip(f), ring);
                            for (size_t i = 0; i + 2 < tris.size(); i += 3) {
                                plot::Point2D t[3] = {tris[i], tris[i+1],
                                                      tris[i+2]};
                                c.polygon(t, a.arrowColor);
                            }
                        }
                    }
                } else if (path.size() >= 2) {
                    Pen p = penOf(a.arrowColor, a.arrowWidth);
                    c.polyline(path, p);
                    size_t n = path.size();
                    float ux = path[n-1].x - path[n-2].x;
                    float uy = path[n-1].y - path[n-2].y;
                    float tl = std::hypot(ux, uy);
                    if (tl > 1e-4f) {
                        ux /= tl; uy /= tl;
                        float ex = path[n-1].x, ey = path[n-1].y;
                        float hl = a.arrowHeadSize;
                        float ha = a.arrowHeadAngle * float(M_PI) / 180.0f;
                        float ca = std::cos(ha), sa = std::sin(ha);
                        line(c, {ex, ey},
                             {ex - (ux*ca - uy*sa) * hl,
                              ey - (ux*sa + uy*ca) * hl}, p);
                        line(c, {ex, ey},
                             {ex - (ux*ca + uy*sa) * hl,
                              ey - (-ux*sa + uy*ca) * hl}, p);
                    }
                }
            }
            if (!a.text.empty()) {
                auto m = measure(a.text,
                                 a.fontSize * dpi / (72.0f * 16.0f));
                {
                    auto al = plot::alignText(textPos, a.halign, a.valign,
                                              m.width, m.height, m.ascent);
                    a.drawBox = {int32_t(al.x), int32_t(al.y - m.ascent),
                                 uint32_t(m.width), uint32_t(m.height)};
                }
                if (a.hasBbox || a.bboxFaceColor.a > 0.0f) {
                    auto al = plot::alignText(textPos, a.halign, a.valign,
                                              m.width, m.height, m.ascent);
                    emitTextBbox(c, al.x, al.y - m.ascent,
                                 m.width, m.height, a.bboxPadding,
                                 a.bboxFaceColor, a.bboxEdgeColor,
                                 a.bboxEdgeWidth, a.boxStyle,
                                 a.fontSize * dpi / 72.0f);
                }
                auto dp = plot::alignText(textPos, a.halign, a.valign,
                                          m.width, m.height, m.ascent);
                richTextFx(c, a.pathEffects, a.text, dp.x, dp.y, a.color,
                           a.fontSize * dpi / (72.0f * 16.0f), 0.0f,
                           a.halign, dpi);
            }
        }, a.clipOn);
    }
}


void VectorRenderer::emitSizeBars(const plot::Axes& axes, Rect2D rect,
                                  VectorCanvas& c) {
    const float figDpi = axes.figure()
        ? axes.figure()->dpi() : axes.style().dpi;
    if (axes.sizeBars().empty()) return;
    const float dpi = figDpi;
    auto measureFn = [this, dpi](std::string_view t, float pt) {
        auto m = measure(t, pt * dpi / (72.0f * 16.0f));
        return plot::SizeBarTextMeasure{m.width, m.height, m.ascent};
    };
    for (const auto& sb : axes.sizeBars()) {
        if (sb.detached) continue;
        auto L = plot::layoutSizeBar(sb, axes, rect, extent_, dpi,
                                     measureFn);
        if (!L.valid) continue;
        auto toI = [](plot::Rect2Df r) {
            return Rect2D{int32_t(std::lround(r.x)),
                          int32_t(std::lround(r.y)),
                          uint32_t(std::lround(r.w)),
                          uint32_t(std::lround(r.h))};
        };
        if (sb.frameon) {
            fillRect(c, toI(L.box), sb.frameFaceColor);
            strokeRect(c, toI(L.box), penOf(sb.frameEdgeColor, 1.0f));
        }
        if (L.fill)
            fillRect(c, toI(L.bar), sb.color);
        else
            strokeRect(c, toI(L.bar), penOf(sb.color, 1.0f));
        if (!sb.label.empty())
            richText(c, sb.label, L.labelBaseline.x, L.labelBaseline.y,
                     sb.color, sb.fontSize * dpi / (72.0f * 16.0f));
    }
}


void VectorRenderer::emitInsetIndicators(const plot::Axes& axes,
                                         Rect2D rect, VectorCanvas& c) {
    if (axes.insetIndicators().empty()) return;
    for (const auto& ind : axes.insetIndicators()) {
        auto L = plot::layoutInsetIndicator(ind, axes, rect, extent_);
        if (!L.valid) continue;
        auto edge = ind.edgeColor;
        edge.a *= ind.alpha;
        auto face = ind.faceColor;
        face.a *= ind.alpha;
        Point2D q[5] = {{L.rect.x, L.rect.y},
                        {L.rect.x + L.rect.w, L.rect.y},
                        {L.rect.x + L.rect.w, L.rect.y + L.rect.h},
                        {L.rect.x, L.rect.y + L.rect.h},
                        {L.rect.x, L.rect.y}};
        if (face.a > 0.0f)
            c.polygon(std::span{q, 4}, face);
        c.polyline(std::span{q, 5},
                   penOf(edge, ind.lineWidth * axes.dpi() / 72.0f));
        for (int i = 0; i < 4; ++i) {
            if (!L.connVisible[i]) continue;
            Point2D seg[2] = {L.connectors[i].first,
                              L.connectors[i].second};
            c.polyline(std::span{seg},
                       penOf(edge, ind.lineWidth * axes.dpi() / 72.0f));
        }
    }
}


void VectorRenderer::emitAnchoredTexts(const plot::Axes& axes, Rect2D rect,
                                       VectorCanvas& c) {
    const float figDpi = axes.figure()
        ? axes.figure()->dpi() : axes.style().dpi;
    if (axes.anchoredTexts().empty()) return;
    const float dpi = figDpi;
    auto measureFn = [this, dpi](std::string_view t, float pt) {
        auto m = measure(t, pt * dpi / (72.0f * 16.0f));
        return plot::SizeBarTextMeasure{m.width, m.height, m.ascent};
    };
    for (const auto& at : axes.anchoredTexts()) {
        if (at.detached) continue;
        auto L = plot::layoutAnchoredText(at, axes, rect, dpi, measureFn);
        if (!L.valid) continue;
        if (at.frameon) {
            Rect2D box{int32_t(std::lround(L.box.x)),
                       int32_t(std::lround(L.box.y)),
                       uint32_t(std::lround(L.box.w)),
                       uint32_t(std::lround(L.box.h))};
            fillRect(c, box, at.frameFaceColor);
            strokeRect(c, box, penOf(at.frameEdgeColor, 1.0f));
        }
        size_t i = 0, start = 0;
        while (true) {
            size_t nl = at.text.find('\n', start);
            auto line = std::string_view(at.text).substr(
                start, nl == std::string_view::npos
                           ? std::string_view::npos : nl - start);
            richText(c, line, L.lineBaselines[i].x,
                     L.lineBaselines[i].y, at.color,
                     at.fontSize * dpi / (72.0f * 16.0f));
            ++i;
            if (nl == std::string_view::npos) break;
            start = nl + 1;
        }
    }
}

} // namespace volcano::render

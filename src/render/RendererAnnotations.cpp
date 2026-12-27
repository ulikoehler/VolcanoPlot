#include "RendererInternal.hpp"
// volcano/render/Renderer.cpp
#include "volcano/render/Renderer.hpp"
#ifndef VOLCANO_WEB
#include "VulkanGpuServices.hpp"
#endif
#include "volcano/render/VectorRenderer.hpp"
#include "volcano/render/VectorWriters.hpp"
#ifndef VOLCANO_WEB
#include <volcano/encode/GpuPngEncoder.hpp>
#endif
#if !defined(VOLCANO_WEB) && defined(VOLCANO_GPU_ENCODE)
#include <volcano/encode/GpuVariantEncoder.hpp>
#endif
#include <volcano/encode/MovieWriter.hpp>
#include <volcano/plot/Animation.hpp>
#include <volcano/plot/Colormap.hpp>
#include <volcano/plot/Annotation.hpp>
#include <volcano/plot/Interaction.hpp>
#include <volcano/plot/Stroke.hpp>
#include <volcano/plot/Ticks.hpp>
#include <volcano/plot/Widgets.hpp>
#include <volcano/text/MathText.hpp>
#include "TickLayout.hpp"
#include "RotatedText.hpp"

#include <algorithm>
#include <cmath>
#include <future>
#include <limits>
#include <format>
#include <cstdlib>
#include <string>

namespace volcano::render {

void Renderer::drawAnnotations(render::Cmd& cmd, const plot::Axes& axes,
                                plot::Rect2D rect) {
    const auto& vp = axes.viewport();
    const float figDpi = axes.figure()
        ? axes.figure()->dpi() : axes.style().dpi;
    auto ext = backend_.extent();
    plot::Rect2D fullRect{0, 0, ext.width, ext.height};
    plot::Extent2D figExtent{ext.width, ext.height};
    float dpi = figDpi;
    float baseFontSize = 16.0f;

    // --- Text annotations (ax.text) ---
    for (const auto& t : axes.texts()) {
        if (!t.visible || t.detached || t.text.empty()) continue;
        // mpl transform= overrides the coord system entirely.
        auto pos = t.transform
            ? t.transform->apply({t.x, t.y})
            : plot::toDisplay(t.x, t.y, t.coords, rect, figExtent, axes,
                              dpi, t.xyOffsetX, t.xyOffsetY);
        pos.x += t.dragOffset.x;
        pos.y += t.dragOffset.y;
        float scale = t.fontSize * dpi / (72.0f * 16.0f);
        auto m = measureRichText(t.text, scale);
        {
            auto al = plot::alignText(pos, t.halign, t.valign,
                                      m.width, m.height, m.ascent, m.lastBaseline);
            t.drawBox = {int32_t(al.x), int32_t(al.y - m.ascent),
                         uint32_t(m.width), uint32_t(m.height)};
        }
        // clipOn restricts the scissor to the axes rect.
        plot::Rect2D clipRect = t.clipOn
            ? plot::Rect2D{rect.x, rect.y, rect.width, rect.height}
            : fullRect;

        // Draw background box if requested (mpl FancyBboxPatch).
        if (t.hasBbox || t.bboxFaceColor.a > 0.0f) {
            auto aligned = plot::alignText(pos, t.halign, t.valign,
                                           m.width, m.height, m.ascent, m.lastBaseline);
            drawTextBbox(cmd, clipRect, backend_.extent(), gpu().spine(),
                         aligned.x, aligned.y - m.ascent,
                         m.width, m.height, t.bboxPadding,
                         t.bboxFaceColor, t.bboxEdgeColor,
                         t.bboxEdgeWidth, t.boxStyle,
                         t.fontSize * dpi / 72.0f);
        }

        auto drawPos = plot::alignText(pos, t.halign, t.valign,
                                       m.width, m.height, m.ascent, m.lastBaseline);
        drawRichTextFx(cmd, clipRect, t.pathEffects, t.text,
                       drawPos.x, drawPos.y, t.color, scale, t.rotation,
                       t.halign, dpi, &t.font);
    }

    // --- Arrow annotations (ax.annotate) ---
    for (const auto& a : axes.annotations()) {
        if (a.detached) continue;
        // Compute pixel positions for the data point and the text.
        auto dataPos = plot::toDisplay(a.xy[0], a.xy[1], a.xyCoords,
                                       rect, figExtent, axes, dpi);
        auto textPos = plot::toDisplay(a.xyText[0], a.xyText[1], a.xyTextCoords,
                                       rect, figExtent, axes, dpi,
                                       a.textOffsetX, a.textOffsetY);
        textPos.x += a.dragOffset.x;
        textPos.y += a.dragOffset.y;
        plot::Rect2D clipRect = a.clipOn
            ? plot::Rect2D{rect.x, rect.y, rect.width, rect.height}
            : fullRect;

        // Draw arrow if requested.
        if (a.arrowStyle != plot::ArrowStyle::None) {
            // Sample the connection path (arc3/angle/arc/bar).
            auto path = plot::connectionPath(textPos, dataPos, a.connection,
                                             a.shrinkA, a.shrinkB);
            if (path.size() >= 2 && a.arrowSpec) {
                // mpl arrowstyle spec → strokes + filled marks.
                // mutationSize is in points; mpl scales by dpi/72.
                auto spec = *a.arrowSpec;
                spec.mutationSize *= dpi / 72.0f;
                auto geo = plot::buildArrowGeometry(path, spec,
                                                    a.arrowWidth);
                // Optional artist clip path (data coords → px ring).
                std::vector<plot::Point2D> ring;
                if (a.clipPath) {
                    auto subs = a.clipPath->toPolylines();
                    const plot::Path::Subpath* best = nullptr;
                    for (auto& sp : subs)
                        if (!best || sp.points.size() > best->points.size())
                            best = &sp;
                    if (best && best->points.size() >= 3)
                        for (auto p : best->points) {
                            auto f2 = axes.dataToFraction(p);
                            ring.push_back(
                                {rect.x + f2.x * float(rect.width),
                                 rect.y + (1.0f - f2.y) * float(rect.height)});
                        }
                }
                plot::Extent2D res{backend_.extent().width,
                                 backend_.extent().height};
                for (auto& s : geo.strokes) {
                    if (ring.empty()) {
                        gpu().spine().drawLineStrip(cmd, clipRect,
                            backend_.extent(), std::span{s},
                            a.arrowColor, a.arrowWidth);
                    } else {
                        for (auto& piece : plot::clipPolylineToPolygon(
                                 std::span<const plot::Point2D>{s}, ring))
                            gpu().spine().drawLineStrip(cmd, clipRect,
                                backend_.extent(),
                                std::span<const plot::Point2D>{piece},
                                a.arrowColor, a.arrowWidth);
                    }
                }
                for (auto& f : geo.fills) {
                    auto tris = plot::earClip(f);
                    if (!ring.empty())
                        tris = plot::clipTrianglesToPolygon(tris, ring);
                    if (!tris.empty())
                        gpu().spine().drawTriangles(cmd, clipRect, res,
                            std::span{tris}, a.arrowColor);
                }
            } else if (path.size() >= 2) {
                gpu().spine().drawLineStrip(cmd, clipRect, backend_.extent(),
                    std::span{path}, a.arrowColor, a.arrowWidth);

                // Arrowhead along the final segment's tangent.
                size_t n = path.size();
                float ux = path[n-1].x - path[n-2].x;
                float uy = path[n-1].y - path[n-2].y;
                float tl = std::hypot(ux, uy);
                if (tl > 1e-4f) {
                    ux /= tl; uy /= tl;
                    float endX = path[n-1].x, endY = path[n-1].y;
                    float headLen = a.arrowHeadSize;
                    float headAngle = a.arrowHeadAngle * static_cast<float>(M_PI) / 180.0f;
                    float cosA = std::cos(headAngle);
                    float sinA = std::sin(headAngle);
                    float leftX = ux * cosA - uy * sinA;
                    float leftY = ux * sinA + uy * cosA;
                    float rightX = ux * cosA + uy * sinA;
                    float rightY = -ux * sinA + uy * cosA;
                    plot::Point2D head1[2] = {
                        {endX, endY},
                        {endX - leftX * headLen, endY - leftY * headLen}
                    };
                    plot::Point2D head2[2] = {
                        {endX, endY},
                        {endX - rightX * headLen, endY - rightY * headLen}
                    };
                    gpu().spine().drawLineStrip(cmd, clipRect,
                        backend_.extent(),
                        std::span{head1, 2}, a.arrowColor, a.arrowWidth);
                    gpu().spine().drawLineStrip(cmd, clipRect,
                        backend_.extent(),
                        std::span{head2, 2}, a.arrowColor, a.arrowWidth);
                }
            }
        }

        // Draw the text label.
        if (!a.text.empty()) {
            float scale = a.fontSize * dpi / (72.0f * 16.0f);
            auto m = measureRichText(a.text, scale);
            {
                auto al = plot::alignText(textPos, a.halign, a.valign,
                                          m.width, m.height, m.ascent, m.lastBaseline);
                a.drawBox = {int32_t(al.x), int32_t(al.y - m.ascent),
                             uint32_t(m.width), uint32_t(m.height)};
            }

            // Draw background box if requested (mpl FancyBboxPatch).
            if (a.hasBbox || a.bboxFaceColor.a > 0.0f) {
                auto aligned = plot::alignText(textPos, a.halign, a.valign,
                                               m.width, m.height, m.ascent, m.lastBaseline);
                drawTextBbox(cmd, clipRect, backend_.extent(),
                             gpu().spine(),
                             aligned.x, aligned.y - m.ascent,
                             m.width, m.height, a.bboxPadding,
                             a.bboxFaceColor, a.bboxEdgeColor,
                             a.bboxEdgeWidth, a.boxStyle,
                             a.fontSize * dpi / 72.0f);
            }

            auto drawPos = plot::alignText(textPos, a.halign, a.valign,
                                           m.width, m.height, m.ascent, m.lastBaseline);
            drawRichTextFx(cmd, clipRect, a.pathEffects, a.text,
                           drawPos.x, drawPos.y, a.color, scale, 0.0f,
                           a.halign, dpi, &a.font);
        }
    }
}

void Renderer::drawSizeBars(render::Cmd& cmd, const plot::Axes& axes,
                            plot::Rect2D rect) {
    const float figDpi = axes.figure()
        ? axes.figure()->dpi() : axes.style().dpi;
    if (axes.sizeBars().empty()) return;
    auto ext = backend_.extent();
    plot::Rect2D fullRect{0, 0, ext.width, ext.height};
    const float dpi = figDpi;
    auto measureFn = [&](std::string_view t, float pt) {
        auto m = measureRichText(t, pt * dpi / (72.0f * 16.0f));
        return plot::SizeBarTextMeasure{m.width, m.height, m.ascent};
    };
    auto toI = [](plot::Rect2Df r) {
        return plot::Rect2D{int32_t(std::lround(r.x)),
                            int32_t(std::lround(r.y)),
                            uint32_t(std::lround(r.w)),
                            uint32_t(std::lround(r.h))};
    };
    for (const auto& sb : axes.sizeBars()) {
        if (sb.detached) continue;
        auto L = plot::layoutSizeBar(sb, axes, rect, {ext.width, ext.height},
                                     dpi, measureFn);
        if (!L.valid) continue;
        if (sb.frameon) {
            gpu().spine().drawFilledRect(cmd, fullRect, ext, toI(L.box),
                                          sb.frameFaceColor);
            gpu().spine().drawRect(cmd, fullRect, ext, toI(L.box),
                                    sb.frameEdgeColor, 1.0f);
        }
        if (L.fill)
            gpu().spine().drawFilledRect(cmd, fullRect, ext, toI(L.bar),
                                          sb.color);
        else
            gpu().spine().drawRect(cmd, fullRect, ext, toI(L.bar),
                                    sb.color, 1.0f);
        if (!sb.label.empty())
            drawRichText(cmd, fullRect, sb.label, L.labelBaseline.x,
                         L.labelBaseline.y, sb.color,
                         sb.fontSize * dpi / (72.0f * 16.0f));
    }
}

void Renderer::drawInsetIndicators(render::Cmd& cmd,
                                   const plot::Axes& axes,
                                   plot::Rect2D rect) {
    if (axes.insetIndicators().empty()) return;
    auto ext = backend_.extent();
    plot::Rect2D fullRect{0, 0, ext.width, ext.height};
    plot::Extent2D figExtent{ext.width, ext.height};
    for (const auto& ind : axes.insetIndicators()) {
        auto L = plot::layoutInsetIndicator(ind, axes, rect, figExtent);
        if (!L.valid) continue;
        auto edge = ind.edgeColor;
        edge.a *= ind.alpha;
        auto face = ind.faceColor;
        face.a *= ind.alpha;
        if (face.a > 0.0f)
            gpu().spine().drawFilledRect(cmd, fullRect, ext,
                {int32_t(std::lround(L.rect.x)), int32_t(std::lround(L.rect.y)),
                 uint32_t(std::lround(L.rect.w)),
                 uint32_t(std::lround(L.rect.h))}, face);
        gpu().spine().drawRect(cmd, fullRect, ext,
            {int32_t(std::lround(L.rect.x)), int32_t(std::lround(L.rect.y)),
             uint32_t(std::lround(L.rect.w)),
             uint32_t(std::lround(L.rect.h))}, edge,
            ind.lineWidth * axes.dpi() / 72.0f);
        for (int i = 0; i < 4; ++i) {
            if (!L.connVisible[i]) continue;
            plot::Point2D seg[2] = {L.connectors[i].first,
                                    L.connectors[i].second};
            gpu().spine().drawLineStrip(cmd, fullRect, ext,
                std::span{seg}, edge, ind.lineWidth * axes.dpi() / 72.0f);
        }
    }
}

void Renderer::drawAnchoredTexts(render::Cmd& cmd,
                                 const plot::Axes& axes,
                                 plot::Rect2D rect) {
    const float figDpi = axes.figure()
        ? axes.figure()->dpi() : axes.style().dpi;
    if (axes.anchoredTexts().empty()) return;
    auto ext = backend_.extent();
    plot::Rect2D fullRect{0, 0, ext.width, ext.height};
    const float dpi = figDpi;
    auto measureFn = [&](std::string_view t, float pt) {
        auto m = measureRichText(t, pt * dpi / (72.0f * 16.0f));
        return plot::SizeBarTextMeasure{m.width, m.height, m.ascent};
    };
    for (const auto& at : axes.anchoredTexts()) {
        if (at.detached) continue;
        auto L = plot::layoutAnchoredText(at, axes, rect, dpi, measureFn);
        if (!L.valid) continue;
        if (at.frameon) {
            plot::Rect2D box{int32_t(std::lround(L.box.x)),
                             int32_t(std::lround(L.box.y)),
                             uint32_t(std::lround(L.box.w)),
                             uint32_t(std::lround(L.box.h))};
            gpu().spine().drawFilledRect(cmd, fullRect, ext, box,
                                          at.frameFaceColor);
            gpu().spine().drawRect(cmd, fullRect, ext, box,
                                    at.frameEdgeColor, 1.0f);
        }
        size_t i = 0;
        size_t start = 0;
        while (true) {
            size_t nl = at.text.find('\n', start);
            auto line = std::string_view(at.text).substr(
                start, nl == std::string_view::npos
                           ? std::string_view::npos : nl - start);
            drawRichText(cmd, fullRect, line, L.lineBaselines[i].x,
                         L.lineBaselines[i].y, at.color,
                         at.fontSize * dpi / (72.0f * 16.0f),
                         0.0f, plot::HAlign::Left, &at.font);
            ++i;
            if (nl == std::string_view::npos) break;
            start = nl + 1;
        }
    }
}

} // namespace volcano::render

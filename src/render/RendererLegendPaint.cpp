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

/// Paint a measured legend box whose (bx,by) box-fraction corner sits at
/// `anchor` (canvas px). Returns the box rect.
plot::Rect2D Renderer::paintLegendBox(
    render::Cmd& cmd, const std::vector<LegendEntry>& entries,
    const plot::LegendStyle& lg, const LegendLayout& L,
    plot::Color textColor, plot::Point2D anchor, float bx, float by,
    float forceW) {
    auto ext = backend_.extent();
    plot::Rect2D fullRect{0, 0, ext.width, ext.height};
    const float fontPx = L.fontPx;
    const float handleW = L.handleW, textGap = L.textGap;
    const float rowSep = L.rowSep;
    const float pad = L.pad, scale = L.scale;

    // mpl mode="expand" / 4-tuple bbox_to_anchor: widen the box; each
    // column expands by an equal share (mpl HPacker expand semantics).
    float boxW = L.boxW;
    float extraW = 0.0f;
    if (forceW > boxW) { extraW = forceW - boxW; boxW = forceW; }
    const float colGap = L.colGap;
    std::vector<float> colW = L.colW;
    for (auto& w : colW) w += extraW / std::max(1, L.cols);

    const float boxX = anchor.x - bx * boxW;
    const float boxY = anchor.y - (1.0f - by) * L.boxH;
    auto pxRect = [](float x, float y, float w, float h) {
        return plot::Rect2D{int32_t(std::lround(x)),
                            int32_t(std::lround(y)),
                            uint32_t(std::lround(w)),
                            uint32_t(std::lround(h))};
    };
    const plot::Rect2D boxRect = pxRect(boxX, boxY, boxW, L.boxH);

    // Drop shadow behind the box.
    if (lg.shadow) {
        const float so = fontPx * 0.25f;
        gpu().spine().drawFilledRect(cmd, fullRect, ext,
            pxRect(boxX + so, boxY + so, boxW, L.boxH),
            plot::Color::fromRgba8(0, 0, 0, 100));
    }

    if (lg.frameOn) {
        // Semi-transparent background.
        auto bg = lg.faceColor;
        bg.a *= lg.frameAlpha;
        gpu().spine().drawFilledRect(cmd, fullRect, ext, boxRect, bg);
        // mpl legend frame: patch.linewidth (0.8pt) → px.
        gpu().spine().drawRect(cmd, fullRect, ext, boxRect, lg.edgeColor,
                               0.8f * L.dpi / 72.0f);
    }

    // mpl alignment: the entry block + title align left/center/right
    // within the box's inner width.
    const float innerW = boxW - 2.0f * pad;
    const float alignF = lg.alignment == "left" ? 0.0f
                       : lg.alignment == "right" ? 1.0f : 0.5f;
    float contentW = 0.0f;
    for (float w : colW) contentW += w;
    contentW += colGap * (L.cols - 1);
    const float blockShift = std::max(0.0f, innerW - contentW) * alignF;

    // Title row; the handle box always follows a labelspacing sep below
    // the title area — but only when a title is actually present (mpl's
    // empty TextArea drops out of the VPacker, taking the sep with it).
    float contentTop = boxY + pad;
    if (L.titleH > 0.0f) {
        auto m = measureRichText(lg.title, L.titleScale);
        drawRichText(cmd, fullRect, lg.title,
                     boxX + pad + std::max(0.0f, innerW - m.width) * alignF,
                     contentTop + L.titleAscent, textColor, L.titleScale,
                     0.0f, plot::HAlign::Left, &lg.titleFont);
    }
    contentTop += L.titleH + (L.titleH > 0.0f ? rowSep : 0.0f);

    const auto labelColor = lg.labelColor.value_or(textColor);
    const float markerSize = fontPx * lg.markerScale;

    // Markers drawn on the handle (mpl numpoints/scatterpoints).
    auto handlePoints = [&](const LegendEntry& e) {
        if (e.points >= 0) return e.points;
        if (e.points == -2) return lg.numpoints;
        return e.marker == plot::LegendMarker::Circle ? lg.scatterpoints : 0;
    };
    auto disc = [&](float cx, float cy, float r, plot::Color col) {
        std::vector<plot::Point2D> fan;
        fan.reserve(3 * 8);
        for (int k = 0; k < 8; ++k) {
            const float a0 = k * 0.78539816f, a1 = (k + 1) * 0.78539816f;
            fan.push_back({cx, cy});
            fan.push_back({cx + r * std::cos(a0), cy + r * std::sin(a0)});
            fan.push_back({cx + r * std::cos(a1), cy + r * std::sin(a1)});
        }
        gpu().spine().drawTriangles(cmd, fullRect, ext, fan, col);
    };
    // mpl marker shapes for legend handles (screen coords, y-down):
    // filled polygonal shapes as triangle fans, stroked shapes as line
    // strips. Marker vertices follow matplotlib.markers' unit-circle
    // paths, scaled by r.
    auto shape = [&](float cx, float cy, float r, plot::MarkerStyle ms,
                     plot::Color col) {
        constexpr float pi = 3.14159265358979f;
        // Regular n-gon fan with first vertex at angle a0 (radians,
        // y-down positive-clockwise).
        auto poly = [&](int n, float a0) {
            std::vector<plot::Point2D> fan;
            fan.reserve(3 * n);
            for (int k = 0; k < n; ++k) {
                const float t0 = a0 + k * 2.0f * pi / n;
                const float t1 = a0 + (k + 1) * 2.0f * pi / n;
                fan.push_back({cx, cy});
                fan.push_back({cx + r * std::cos(t0), cy + r * std::sin(t0)});
                fan.push_back({cx + r * std::cos(t1), cy + r * std::sin(t1)});
            }
            gpu().spine().drawTriangles(cmd, fullRect, ext, fan, col);
        };
        // Cross/asterisk strokes: m arms through the center.
        auto strokes = [&](int arms, float a0) {
            const float lw = std::max(1.0f, r * 0.4f);
            for (int k = 0; k < arms; ++k) {
                const float t = a0 + k * pi / arms;
                plot::Point2D pts[] = {
                    {cx - r * std::cos(t), cy - r * std::sin(t)},
                    {cx + r * std::cos(t), cy + r * std::sin(t)}};
                gpu().spine().drawLineStrip(cmd, fullRect, ext, pts, col, lw);
            }
        };
        using MS = plot::MarkerStyle;
        switch (ms) {
        case MS::Triangle:    poly(3, -pi / 2.0f); break;
        case MS::TriDown:     poly(3, pi / 2.0f); break;
        case MS::TriLeft:     poly(3, pi); break;
        case MS::TriRight:    poly(3, 0.0f); break;
        case MS::Square:      poly(4, pi / 4.0f - pi / 2.0f); break;
        case MS::Diamond:     poly(4, -pi / 2.0f); break;
        case MS::ThinDiamond: {
            std::vector<plot::Point2D> fan;
            const plot::Point2D v[4] = {{cx, cy - r}, {cx + r * 0.6f, cy},
                                        {cx, cy + r}, {cx - r * 0.6f, cy}};
            for (int k = 0; k < 4; ++k) {
                fan.push_back({cx, cy});
                fan.push_back(v[k]);
                fan.push_back(v[(k + 1) % 4]);
            }
            gpu().spine().drawTriangles(cmd, fullRect, ext, fan, col);
            break;
        }
        case MS::Pentagon:    poly(5, -pi / 2.0f); break;
        case MS::Hexagon1:    poly(6, 0.0f); break;
        case MS::Hexagon2:    poly(6, pi / 6.0f); break;
        case MS::Octagon:     poly(8, pi / 8.0f); break;
        case MS::Star: {
            // mpl '*': 5-point star, inner radius = 1/phi² of outer.
            std::vector<plot::Point2D> fan;
            fan.reserve(3 * 10);
            const float ri = r * 0.381966f;
            for (int k = 0; k < 10; ++k) {
                const float ro0 = (k % 2 == 0) ? r : ri;
                const float ro1 = ((k + 1) % 2 == 0) ? r : ri;
                const float t0 = -pi / 2.0f + k * pi / 5.0f;
                const float t1 = -pi / 2.0f + (k + 1) * pi / 5.0f;
                fan.push_back({cx, cy});
                fan.push_back({cx + ro0 * std::cos(t0), cy + ro0 * std::sin(t0)});
                fan.push_back({cx + ro1 * std::cos(t1), cy + ro1 * std::sin(t1)});
            }
            gpu().spine().drawTriangles(cmd, fullRect, ext, fan, col);
            break;
        }
        case MS::Plus:        case MS::PlusFilled: strokes(2, 0.0f); break;
        case MS::X:           case MS::XFilled:    strokes(2, pi / 4.0f); break;
        case MS::Tri1:        strokes(3, -pi / 2.0f); break;
        case MS::Tri2:        strokes(3, pi / 2.0f); break;
        case MS::Tri3:        strokes(3, pi); break;
        case MS::Tri4:        strokes(3, 0.0f); break;
        case MS::Point: case MS::Pixel: case MS::Circle:
        default:              disc(cx, cy, r, col); break;
        }
    };

    // Draw each entry: handle (line/marker) + text label. Each column
    // packs its own items top-down with labelspacing between them.
    for (int c = 0; c < L.cols; ++c) {
        float colX = boxX + pad + blockShift;
        for (int j = 0; j < c; ++j) colX += colW[j] + colGap;
        float baseline = contentTop + L.firstAbove;
        int prev = -1;
        for (int r = 0; r < L.colCount[c]; ++r) {
            const int i = L.colStart[c] + r;
            if (prev >= 0)
                baseline += L.itemBelow[prev] + rowSep + L.itemAbove[i];
            prev = i;
            // Handle box: hAbove above the baseline, hBelow below.
            const float midY = baseline - L.hAbove + L.hBoxH * 0.5f;
            const auto& e = entries[i];
            const int npts = handlePoints(e);

            // mpl markerfirst: [handle, text]; else [text, handle].
            const float hX = lg.markerFirst
                ? colX
                : colX + L.itemW[i] + textGap;
            const float tX = lg.markerFirst
                ? colX + handleW + textGap
                : colX;

            const float entryMarkerSize = e.markerSizePt > 0.0f
                ? e.markerSizePt * L.dpi / 72.0f * lg.markerScale
                : markerSize;
            if (!e.ops.empty()) {
                // Custom handle ops (mpl HandlerBase artists): coords
                // are normalized to the handle cell — x across handleW,
                // y across the handle box height, y-down.
                const float cX = hX, cY = midY - L.hBoxH * 0.5f;
                const float cW = handleW, cH = L.hBoxH;
                const auto opCol = [&](const plot::LegendHandleOp& o) {
                    return o.color.a > 0.0f ? o.color : e.color;
                };
                const auto opW = [&](const plot::LegendHandleOp& o) {
                    if (o.widthPt > 0.0f) return o.widthPt * L.dpi / 72.0f;
                    if (e.lineWidthPt > 0.0f)
                        return e.lineWidthPt * L.dpi / 72.0f;
                    return 2.0f;
                };
                for (const auto& o : e.ops) {
                    const float ax = cX + o.x0 * cW, ay = cY + o.y0 * cH;
                    const float bx = cX + o.x1 * cW, by = cY + o.y1 * cH;
                    switch (o.kind) {
                    case plot::LegendOpKind::LineSeg: {
                        plot::Point2D p[] = {{ax, ay}, {bx, by}};
                        gpu().spine().drawLineStrip(cmd, fullRect, ext, p,
                            opCol(o), opW(o));
                        break;
                    }
                    case plot::LegendOpKind::FilledRect:
                        gpu().spine().drawFilledRect(cmd, fullRect, ext,
                            pxRect(std::min(ax, bx), std::min(ay, by),
                                   std::abs(bx - ax), std::abs(by - ay)),
                            opCol(o));
                        break;
                    case plot::LegendOpKind::Disc:
                        disc(ax, ay, o.size * cH, opCol(o));
                        break;
                    case plot::LegendOpKind::Marker:
                        shape(ax, ay, o.size * cH, o.shape, opCol(o));
                        break;
                    }
                }
            } else if (e.marker == plot::LegendMarker::Line) {
                if (e.line) {
                    plot::Point2D pts[] = {{hX, midY}, {hX + handleW, midY}};
                    // mpl: the handle inherits the artist's linewidth (pt→px).
                    const float hwPx = e.lineWidthPt > 0.0f
                        ? e.lineWidthPt * L.dpi / 72.0f : 2.0f;
                    gpu().spine().drawLineStrip(cmd, fullRect, ext, pts, e.color, hwPx);
                }
                // mpl numpoints: markers evenly spaced on the segment.
                const float rad = e.markerShape != plot::MarkerStyle::None
                    ? entryMarkerSize * 0.5f : entryMarkerSize * 0.3f;
                for (int p = 0; p < npts; ++p) {
                    const float fx = npts == 1 ? 0.5f
                        : float(p) / float(npts - 1);
                    shape(hX + fx * handleW, midY, rad, e.markerShape,
                          e.color);
                }
            } else if (e.marker == plot::LegendMarker::Circle) {
                // mpl scatterpoints: discs spread across the handle.
                const float rad = entryMarkerSize * (npts > 1 ? 0.35f : 0.5f);
                // mpl: handle markers carry the collection's edgecolor/
                // linewidth — stroke straddles the path edge.
                const float edgePx = e.edgeColor.a > 0.0f
                    ? (e.lineWidthPt > 0.0f ? e.lineWidthPt * L.dpi / 72.0f
                                          : 2.0f) * 0.5f
                    : 0.0f;
                for (int p = 0; p < npts; ++p) {
                    const float fx = npts == 1 ? 0.5f
                        : float(p) / float(npts - 1);
                    const float cx = hX + handleW * 0.15f + fx * handleW * 0.7f;
                    if (edgePx > 0.0f)
                        disc(cx, midY, rad + edgePx, e.edgeColor);
                    shape(cx, midY, rad - edgePx, e.markerShape, e.color);
                }
            } else {
                // Filled square centered in the handle area.
                const float sx = hX + (handleW - markerSize) / 2.0f;
                gpu().spine().drawFilledRect(cmd, fullRect, ext,
                    {int32_t(sx), int32_t(midY - markerSize / 2.0f),
                     uint32_t(markerSize), uint32_t(markerSize)},
                    e.color);
            }

            // Label text: baseline at the item's shared baseline.
            drawRichText(cmd, fullRect, e.label, tX, baseline,
                         labelColor, scale, 0.0f, plot::HAlign::Left,
                         &lg.font);
        }
    }
    return boxRect;
}

} // namespace volcano::render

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

// ─── colorbar ───────────────────────────────────────────────────────────────

void VectorRenderer::emitColorbar(const plot::Axes& axes, Rect2D rect,
                                  VectorCanvas& c) {
    const auto& style = axes.style();
    if (!style.colorbar.visible) return;
    const float cbDpi =
        axes.figure() ? axes.figure()->dpi() : style.dpi;
    const float cbTextPx = style.fontSize * cbDpi / 72.0f;
    // Match the raster path: the mappable's valueRange (or the first
    // colormapped plot), then the z viewport as the 3D fallback.
    const auto& cbs = style.colorbar;
    float valueMin = 0.0f, valueMax = 1.0f;
    bool hasRange = false;
    if (cbs.mappable) {
        if (auto vr = cbs.mappable->valueRange(); vr && vr->valid()) {
            valueMin = vr->min; valueMax = vr->max; hasRange = true;
        }
    }
    if (!hasRange && cbs.explicitRange && cbs.explicitRange->valid()) {
        valueMin = cbs.explicitRange->min;
        valueMax = cbs.explicitRange->max;
        hasRange = true;
    }
    if (!hasRange)
        for (const auto& p : axes.plots())
            if (auto vr = p->valueRange(); vr && vr->valid()) {
                valueMin = vr->min; valueMax = vr->max;
                hasRange = true; break;
            }
    if (!hasRange) {
        const auto& vp = axes.viewport();
        if (vp.z.span() <= 0) return;
        valueMin = vp.z.min; valueMax = vp.z.max;
    }
    // Same geometry as the raster drawColorbar: strip sits in the right
    // `fraction` region of the pre-shrink parent box (or pad-fraction
    // outside unshrunk axes), narrowed to height/aspect.
    // mpl cax: the axes' own rect IS the colorbar region.
    plot::Rect2D region = cbs.caxMode ? rect : axes.colorbarRegion();
    float regionX, regionW;
    if (region.width > 0) {
        regionX = float(region.x);
        regionW = float(region.width);
    } else {
        regionX = float(rect.x) + float(rect.width) +
                  cbs.pad * float(rect.width);
        regionW = cbs.fraction * float(rect.width);
    }
    float stripX = cbs.padding > 0.0f
        ? float(rect.x) + float(rect.width) + cbs.padding
        : regionX;
    float stripH = float(rect.height) * cbs.shrink;
    float stripY = float(rect.y) + (float(rect.height) - stripH) * 0.5f;
    float stripW = cbs.width > 0.0f
        ? cbs.width
        : std::min(regionW, stripH / cbs.aspect);
    bool extMin = (cbs.extend == "min" || cbs.extend == "both");
    bool extMax = (cbs.extend == "max" || cbs.extend == "both");
    float extH = stripW * 0.6f;
    float bodyY0 = stripY + (extMax ? extH : 0.0f);
    float bodyY1 = stripY + stripH - (extMin ? extH : 0.0f);
    float bodyH = bodyY1 - bodyY0;

    // mpl: the mappable's cmap/norm win over the style's explicit
    // norm/colormap name.
    auto mappableNorm = cbs.mappable ? cbs.mappable->norm() : nullptr;
    const auto& cmap =
        cbs.cmapPtr ? *cbs.cmapPtr
        : (cbs.mappable && cbs.mappable->cmap() ? *cbs.mappable->cmap()
           : plot::Colormap::byName(cbs.colormap));
    const plot::Normalize* effNorm =
        cbs.norm ? cbs.norm.get() : mappableNorm.get();
    auto sampleAt = [&](float t) {
        plot::Color c = effNorm
            ? cmap.sample((*effNorm)(valueMin + t * (valueMax - valueMin)))
            : cmap.sample(t);
        c.a *= cbs.alpha; // mpl fig.colorbar(alpha=)
        return c;
    };

    constexpr uint32_t kSegs = 64;
    if (cbs.orientation == "horizontal") {
        float regionY = region.height > 0 ? float(region.y)
            : float(rect.y) + float(rect.height) +
                  cbs.pad * float(rect.height);
        float regionH = region.height > 0 ? float(region.height)
            : cbs.fraction * float(rect.height);
        float stripW = float(rect.width) * cbs.shrink;
        float stripX = float(rect.x) + (float(rect.width) - stripW) * 0.5f;
        float stripH = cbs.width > 0.0f
            ? cbs.width : std::min(regionH, stripW / cbs.aspect);
        float stripY = cbs.padding > 0.0f
            ? float(rect.y) + float(rect.height) + cbs.padding
            : regionY;
        float extW = stripH * 0.6f;
        float bodyX0 = stripX + (extMin ? extW : 0.0f);
        float bodyX1 = stripX + stripW - (extMax ? extW : 0.0f);
        float bodyW = bodyX1 - bodyX0;

        float segW = bodyW / kSegs;
        for (uint32_t i = 0; i < kSegs; ++i) {
            float t = float(i) / float(kSegs - 1);
            fillRect(c, {int32_t(bodyX0 + i * segW - 1), int32_t(stripY),
                         uint32_t(segW) + 2, uint32_t(stripH)},
                     sampleAt(t));
        }
        if (extMin) {
            Point2D tri[3] = {{bodyX0, stripY}, {bodyX0, stripY + stripH},
                              {bodyX0 - extW, stripY + stripH / 2.0f}};
            c.polygon(tri, sampleAt(0.0f));
        }
        if (extMax) {
            Point2D tri[3] = {{bodyX1, stripY}, {bodyX1, stripY + stripH},
                              {bodyX1 + extW, stripY + stripH / 2.0f}};
            c.polygon(tri, sampleAt(1.0f));
        }
        strokeRect(c, {int32_t(bodyX0), int32_t(stripY),
                       uint32_t(bodyW), uint32_t(stripH)},
                   penOf(cbs.edgeColor, 1.0f));

        auto cbt = colorbarTicks(cbs.ticks, cbs.tickLabels,
                                 cbs.minorTicksOn, effNorm,
                                 valueMin, valueMax, cbs.format);
        auto hToFrac = [&](float v) {
            return effNorm ? (*effNorm)(v)
                           : (v - valueMin) / (valueMax - valueMin);
        };
        auto tickPen = penOf(cbs.edgeColor, 1.0f);
        for (size_t ti = 0; ti < cbt.majors.size(); ++ti) {
            float t = hToFrac(cbt.majors[ti]);
            if (t < 0.0f || t > 1.0f) continue;   // mpl clips to the bar
            float x = bodyX0 + t * bodyW;
            plot::Point2D tickPts[2] = {
                {x, stripY + stripH}, {x, stripY + stripH + 4.0f}};
            c.polyline(std::span{tickPts, 2}, tickPen);
            richText(c, cbt.labels[ti],
                     bodyX0 + t * bodyW - 8.0f, stripY + stripH + 18.0f,
                     cbs.labelColor, cbTextPx / 16.0f);
        }
        for (float mv : cbt.minors) {
            float t = hToFrac(mv);
            if (t <= 0.0f || t >= 1.0f) continue;
            float x = bodyX0 + t * bodyW;
            plot::Point2D mTick[2] = {
                {x, stripY + stripH}, {x, stripY + stripH + 2.0f}};
            c.polyline(std::span{mTick, 2}, tickPen);
        }
        return;
    }

    float segH = bodyH / kSegs;
    for (uint32_t i = 0; i < kSegs; ++i) {
        float t = float(i) / float(kSegs - 1);
        // t=0 (valueMin) at the bottom (larger y).
        fillRect(c, {int32_t(stripX), int32_t(bodyY1 - (i + 1) * segH - 1),
                     uint32_t(stripW), uint32_t(segH) + 2}, sampleAt(t));
    }
    if (extMin) {
        Point2D tri[3] = {{stripX, bodyY1}, {stripX + stripW, bodyY1},
                          {stripX + stripW / 2.0f, bodyY1 + extH}};
        c.polygon(tri, sampleAt(0.0f));
    }
    if (extMax) {
        Point2D tri[3] = {{stripX, bodyY0}, {stripX + stripW, bodyY0},
                          {stripX + stripW / 2.0f, bodyY0 - extH}};
        c.polygon(tri, sampleAt(1.0f));
    }
    // Edge outline.
    strokeRect(c, {int32_t(stripX), int32_t(stripY),
                   uint32_t(stripW), uint32_t(stripH)},
               penOf(cbs.edgeColor, 1.0f));

    // Tick labels to the right of the strip; locator-appropriate ticks
    // for log/symlog norms (colorbarTicks), mpl clip-to-bar behavior.
    auto cbt = colorbarTicks(cbs.ticks, cbs.tickLabels, cbs.minorTicksOn,
                             effNorm, valueMin, valueMax, cbs.format);
    auto toFrac = [&](float v) {
        return effNorm ? (*effNorm)(v)
                       : (v - valueMin) / (valueMax - valueMin);
    };
    auto tickPen = penOf(cbs.edgeColor, 1.0f);
    for (size_t ti = 0; ti < cbt.majors.size(); ++ti) {
        float t = toFrac(cbt.majors[ti]);
        if (t < 0.0f || t > 1.0f) continue;
        float y = bodyY1 - t * bodyH;
        plot::Point2D tickPts[2] = {
            {stripX + stripW, y}, {stripX + stripW + 4.0f, y}};
        c.polyline(std::span{tickPts, 2}, tickPen);
        richText(c, cbt.labels[ti], stripX + stripW + 8.0f, y + 6.0f,
                 cbs.labelColor, cbTextPx / 16.0f);
    }
    for (float mv : cbt.minors) {
        float t = toFrac(mv);
        if (t <= 0.0f || t >= 1.0f) continue;
        float y = bodyY1 - t * bodyH;
        plot::Point2D mTick[2] = {
            {stripX + stripW, y}, {stripX + stripW + 2.0f, y}};
        c.polyline(std::span{mTick, 2}, tickPen);
    }
}

} // namespace volcano::render

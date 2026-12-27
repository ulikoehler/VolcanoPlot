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

void Renderer::renderFrameSubset(plot::Figure& figure, DrawSubset subset) {
    ++frameSeq_;
    auto ext = backend_.extent();
    // tight raster expansion: lay out at the original canvas size, then
    // translate every axes rect into the enlarged frame.
    auto layoutExt = tightLayoutExtent_.value_or(
        plot::Extent2D{ext.width, ext.height});
    figure.layout(layoutExt);
    if (tightShiftPx_.x != 0.0f || tightShiftPx_.y != 0.0f)
        for (auto& pl : figure.placements()) {
            pl.axes->rect.x += int32_t(std::lround(tightShiftPx_.x));
            pl.axes->rect.y += int32_t(std::lround(tightShiftPx_.y));
        }
    mathFontset_ = text::parseMathFontset(figure.style().mathFontset);
    if (figure.alignXLabels() || figure.alignYLabels())
        alignAxesLabels(figure);

    // GPU pre-pass: IPlot::preDraw records compute work (line
    // tessellation, ...) that must run outside the render pass. The
    // pre-pass is submitted on the graphics queue ahead of the frame —
    // same-queue ordering makes its writes visible to the draw
    // submission (same mechanism as staging uploads).
    {
        auto pre = gpu().beginPrePass();
        gpu().gpuLine().resetScratch();
        for (auto& p : figure.placements())
            for (auto* plot : p.axes->drawOrder()) {
                if (subset == DrawSubset::StaticOnly && plot->animated)
                    continue;
                if (subset == DrawSubset::AnimatedOnly && !plot->animated)
                    continue;
                const_cast<plot::IPlot*>(plot)->preDraw(
                    *pre, *this, *p.axes, p.axes->rect);
            }
        gpu().submitPrePass(std::move(pre));
    }

    auto cmdOwner = subset == DrawSubset::AnimatedOnly
                        ? backend_.beginFrameLoad()
                        : backend_.beginFrame();
    render::Cmd& cmd = *cmdOwner;
    gpu().beginFrameScratch();

    // Figure patch (figure.facecolor) fills the canvas under everything.
    const auto& figFc = figure.style().faceColor;
    if (subset != DrawSubset::AnimatedOnly && graphicsReady_ &&
        figure.style().frameOn && figFc.a > 0.0f) {
        plot::Rect2D fullRect{0, 0, ext.width, ext.height};
        plot::Rect2D canvas{0, 0, ext.width, ext.height};
        gpu().spine().drawFilledRect(cmd, fullRect, ext, canvas, figFc);
    }

    for (const auto* p : figure.axesDrawOrder()) {
        // mpl Axes.set_visible(False) hides the whole axes.
        if (!p->axes->visible()) continue;
        plot::Rect2D rect = p->axes->rect;
        plot::Rect2D vrect{rect.x, rect.y, rect.width, rect.height};

        const bool gridOn = p->axes->style().xAxis.grid ||
                            p->axes->style().yAxis.grid;

        // Axes facecolor patch (matplotlib axes.facecolor). Drawn only
        // when both axison and frame_on are set (mpl Axes.draw: the
        // patch is inserted into the draw list iff axison && frameon).
        if (subset != DrawSubset::AnimatedOnly && graphicsReady_ &&
            p->axes->axison() && p->axes->frameOn()) {
            // mpl Axes.set_alpha scales the patch alpha.
            auto fc = p->axes->style().axesFaceColor;
            if (auto a = p->axes->alpha()) fc.a *= *a;
            if (fc.a > 0.0f)
                gpu().spine().drawFilledRect(cmd, vrect, ext, rect, fc);
        }

        const auto projKind = p->axes->projection().kind;
        const bool polar = projKind == plot::ProjectionKind::Polar;
        const bool geo = isGeoProj(projKind);

        // Draw tick-aligned grid lines (per-axis enable). axisBelow
        // selects whether the grid sits under or over the plot artists.
        // Polar axes draw radial spokes + r-circles; geo axes draw a
        // graticule.
        if (subset != DrawSubset::AnimatedOnly && gridOn &&
            p->axes->style().axisBelow)
            polar ? drawPolarGrid(cmd, *p->axes, rect)
            : geo ? drawGeoGrid(cmd, *p->axes, rect)
                  : drawGrid(cmd, *p->axes, rect);

        // Draw plot layers in zorder, filtered by the blit subset.
        for (auto* plot : p->axes->drawOrder()) {
            if (!plot->visible) continue;  // mpl set_visible(False)
            if (subset == DrawSubset::StaticOnly && plot->animated) continue;
            if (subset == DrawSubset::AnimatedOnly && !plot->animated) continue;
            const_cast<plot::IPlot*>(plot)->draw(cmd, *this, *p->axes,
                                                 plot->drawRect(rect));
        }

        if (subset != DrawSubset::AnimatedOnly && gridOn &&
            !p->axes->style().axisBelow)
            polar ? drawPolarGrid(cmd, *p->axes, rect)
            : geo ? drawGeoGrid(cmd, *p->axes, rect)
                  : drawGrid(cmd, *p->axes, rect);

        if (subset == DrawSubset::AnimatedOnly) continue;

        // 3D plots (matplotlib projection="3d") draw no 2D spine
        // rectangle — mplot3d renders its own box/panes instead.
        bool has3D = std::ranges::any_of(p->axes->drawOrder(),
            [](const plot::IPlot* pl) { return pl->is3D(); });
        // mpl cax axes (fig.colorbar(cax=)/colorbar.make_axes) have no
        // spines or tick furniture of their own.
        bool isCax = p->axes->style().colorbar.caxMode;

        // Draw axis spines and tick marks. Polar axes get a circular
        // frame plus theta/r labels; geo axes get the projected domain
        // boundary plus degree labels — instead of rectilinear furniture.
        if (polar) drawPolarSpineAndLabels(cmd, *p->axes, rect);
        else if (geo) drawGeoFrameAndLabels(cmd, *p->axes, rect);
        else if (!has3D && !isCax) drawSpines(cmd, *p->axes, rect);
        // Draw text (axis labels, tick labels, title).
        if (!isCax && textReady_) {
            drawText(cmd, *p->axes, rect);
        }

        // Draw text annotations and arrow annotations.
        if (textReady_) {
            drawAnnotations(cmd, *p->axes, rect);
        }

        // Draw legend (if enabled).
        drawLegend(cmd, *p->axes, rect);

        // Draw anchored size bars.
        if (textReady_)
            drawSizeBars(cmd, *p->axes, rect);

        // Draw anchored text boxes.
        if (textReady_)
            drawAnchoredTexts(cmd, *p->axes, rect);

        // Draw inset-zoom indicators (connectors span the canvas).
        drawInsetIndicators(cmd, *p->axes, rect);

        // Draw colorbar (if enabled).
        drawColorbar(cmd, *p->axes, rect);
    }

    // Figure-level legend (mpl fig.legend) sits above all axes.
    if (subset != DrawSubset::AnimatedOnly)
        drawFigureLegend(cmd, figure);

    // Figure suptitle at top center (mirrors VectorRenderer).
    const auto& ft = figure.style().title;
    if (subset != DrawSubset::AnimatedOnly && textReady_ &&
        !ft.text.empty()) {
        plot::Rect2D fullRect{0, 0, ext.width, ext.height};
        float scale = ft.font.size / 12.0f;
        auto m = measureRichText(ft.text, scale);
        auto fm = richTextFace(ft.font);
        drawRichText(cmd, fullRect, ft.text,
                     ext.width * 0.5f - m.width * 0.5f,
                     m.ascent + 2.0f, ft.color, scale,
                     ft.font.rotation, plot::HAlign::Center, &ft.font);
        if ((ft.weight == "bold" || ft.font.weight == "bold") && !fm.bold)
            drawRichText(cmd, fullRect, ft.text,
                         ext.width * 0.5f - m.width * 0.5f + 0.6f,
                         m.ascent + 2.0f, ft.color, scale,
                         ft.font.rotation, plot::HAlign::Center,
                         &ft.font);
    }

    // Figure-level texts (mpl fig.text / fig.texts) — figure-fraction
    // coords by default, honor per-text transform/coords/bbox.
    if (subset != DrawSubset::AnimatedOnly && textReady_) {
        plot::Rect2D fullRect{0, 0, ext.width, ext.height};
        plot::Extent2D figExtent{ext.width, ext.height};
        float dpi = figure.style().dpi;
        const float kFS = dpi / (72.0f * 16.0f);
        for (const auto& t : figure.texts()) {
            if (!t.visible || t.detached || t.text.empty()) continue;
            // No axes context: resolve Figure/Display coords directly.
            plot::Point2D pos;
            if (t.transform) pos = t.transform->apply({t.x, t.y});
            else if (t.coords == plot::CoordSystem::Display)
                pos = {t.x, t.y};
            else  // Figure fraction (mpl fig.text default)
                pos = {t.x * ext.width, (1.0f - t.y) * ext.height};
            pos.x += t.dragOffset.x;
            pos.y += t.dragOffset.y;
            auto m = measureRichText(t.text, t.fontSize * kFS);
            if (t.hasBbox || t.bboxFaceColor.a > 0.0f) {
                auto al = plot::alignText(pos, t.halign, t.valign,
                                          m.width, m.height, m.ascent, m.lastBaseline);
                drawTextBbox(cmd, fullRect, ext, gpu().spine(),
                             al.x, al.y - m.ascent,
                             m.width, m.height, t.bboxPadding,
                             t.bboxFaceColor, t.bboxEdgeColor,
                             t.bboxEdgeWidth, t.boxStyle,
                             t.fontSize * dpi / 72.0f);
            }
            auto al = plot::alignText(pos, t.halign, t.valign,
                                      m.width, m.height, m.ascent, m.lastBaseline);
            drawRichTextFx(cmd, fullRect, t.pathEffects, t.text,
                           al.x, al.y, t.color, t.fontSize * kFS,
                           t.rotation, t.halign, dpi, &t.font);
        }
    }

    // Figure-level axis labels (mpl fig.supxlabel / fig.supylabel):
    // bottom-center horizontal and left-center rotated bottom-to-top.
    // Font follows figure.labelsize ('large' ≈ 12pt).
    if (subset != DrawSubset::AnimatedOnly && textReady_ &&
        (!figure.supxlabel().empty() || !figure.supylabel().empty())) {
        plot::Rect2D fullRect{0, 0, ext.width, ext.height};
        float dpi = figure.style().dpi;
        float labScale = figure.supXlabelFont.size * dpi /
                         (72.0f * 16.0f);
        if (!figure.supxlabel().empty()) {
            auto m = measureRichText(figure.supxlabel(), labScale);
            drawRichText(cmd, fullRect, figure.supxlabel(),
                         ext.width * 0.5f - m.width * 0.5f,
                         ext.height - 4.0f - m.height + m.ascent,
                         figure.supXlabelColor, labScale, 0.0f,
                         plot::HAlign::Center, &figure.supXlabelFont);
        }
        labScale = figure.supYlabelFont.size * dpi / (72.0f * 16.0f);
        if (!figure.supylabel().empty()) {
            auto m = measureRichText(figure.supylabel(), labScale);
            // Rotated text reads bottom-to-top at the left margin
            // (mpl supylabel at fig fraction (0.02, 0.5)).
            drawRichText(cmd, fullRect, figure.supylabel(),
                         4.0f + m.ascent,
                         ext.height * 0.5f + m.width * 0.5f,
                         figure.supYlabelColor, labScale,
                         -1.5707963267948966f /* -π/2, bottom-to-top */,
                         plot::HAlign::Center, &figure.supYlabelFont);
        }
    }

    // Interactive overlays (§11): widgets + nav zoom rubber-band.
    if (subset != DrawSubset::AnimatedOnly && graphicsReady_) {
        plot::Rect2D fullRect{0, 0, ext.width, ext.height};
        Painter painter{cmd, *this, fullRect};
        for (auto& w : figure.widgets()) w->draw(painter);
        if (figure.navCreated() && figure.nav().hasZoomRect()) {
            auto [a, b] = figure.nav().zoomRect();
            plot::Rect2D zr{int32_t(std::lround(std::min(a.x, b.x))),
                            int32_t(std::lround(std::min(a.y, b.y))),
                            uint32_t(std::lround(std::abs(b.x - a.x))),
                            uint32_t(std::lround(std::abs(b.y - a.y)))};
            gpu().spine().drawRect(cmd, fullRect, ext, zr,
                                    plot::Color{0.0f, 0.0f, 0.0f, 0.8f}, 1.0f);
        }
    }
    backend_.endFrame();
}

} // namespace volcano::render

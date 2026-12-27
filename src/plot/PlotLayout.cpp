// volcano/plot/PlotLayout.cpp
#include "volcano/plot/Plot.hpp"
#include "volcano/plot/Interaction.hpp"
#include "volcano/plot/Rc.hpp"
#include "volcano/plot/Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace volcano::plot {

void Figure::computeTightMargins(Extent2D extent) {
    // Estimate required margins from axis decoration presence.
    // Units: figure fractions.
    float needLeft = 0.02f, needRight = 0.02f;
    float needBottom = 0.02f, needTop = 0.02f;
    for (const auto& p : placements_) {
        const auto& st = p.axes->style();
        float fontPx = st.fontSize * st.dpi / 72.0f;
        // Left: tick labels (~40px) + tick length + optional ylabel.
        float left = (4.0f + 4.0f + 40.0f) / extent.width;
        if (st.yAxis.visible && !st.yAxis.label.empty())
            left += (fontPx + 8.0f) / extent.width;
        needLeft = std::max(needLeft, left);
        // Bottom: tick labels (~16px) + ticks + optional xlabel.
        float bottom = (4.0f + 4.0f + 16.0f) / extent.height;
        if (st.xAxis.visible && !st.xAxis.label.empty())
            bottom += (fontPx + 8.0f) / extent.height;
        needBottom = std::max(needBottom, bottom);
        // Top: axes title (its own font size, mpl titlesize='large').
        if (!st.title.text.empty())
            needTop = std::max(needTop,
                (st.title.font.size * st.dpi / 72.0f + st.title.pad +
                 6.0f) / extent.height);
        // Right: colorbar (strip + gap + tick labels, ~72px for labels).
        // fraction/pad reserve (fraction + pad) of the axes width; the
        // strip itself narrows to height/aspect, so ~72px covers labels.
        if (st.colorbar.visible) {
            if (st.colorbar.orientation == "horizontal")
                needBottom = std::max(needBottom,
                    st.colorbar.fraction + st.colorbar.pad +
                        28.0f / extent.height);
            else
                needRight = std::max(needRight,
                    st.colorbar.fraction + st.colorbar.pad +
                        72.0f / extent.width);
        }
        // Right-side y ticks (twinx) or a secondary axis need margin.
        if ((p.axes->yTicksRight() || p.axes->secondaryY()) &&
            st.yAxis.visible)
            needRight = std::max(needRight,
                (4.0f + 4.0f + 40.0f) / extent.width);
        // mpl yaxis.set_label_position('right'): the ylabel needs right
        // margin even when the tick labels stay on the left.
        if (p.axes->yFurniture().labelFar && !st.yAxis.label.empty())
            needRight += (fontPx + 8.0f) / extent.width;
        if (p.axes->xTicksTop() && st.xAxis.visible)
            needTop = std::max(needTop, (4.0f + 4.0f + 16.0f) / extent.height);
        // mpl xaxis.set_label_position('top'): the xlabel needs top
        // margin alongside the title.
        if (p.axes->xFurniture().labelFar && !st.xAxis.label.empty())
            needTop += (fontPx + 8.0f) / extent.height;
    }
    // Figure suptitle (figure.titlesize='large', drawn at the top edge).
    if (!style_.title.text.empty())
        needTop += (style_.title.font.size * style_.dpi / 72.0f +
                    style_.title.pad + 4.0f) / extent.height;

    // mpl TightLayoutEngine `pad` scales all decoration margins.
    needLeft *= tightPadScale; needRight *= tightPadScale;
    needBottom *= tightPadScale; needTop *= tightPadScale;
    grid_->left = needLeft;
    grid_->right = 1.0f - needRight;
    grid_->bottom = needBottom;
    grid_->top = 1.0f - needTop;
    // mpl TightLayoutEngine `rect`: the subplot region must fit inside
    // the given (left, bottom, right, top) figure-fraction bounds.
    if (tightRect) {
        grid_->left = std::max(grid_->left, (*tightRect)[0]);
        grid_->bottom = std::max(grid_->bottom, (*tightRect)[1]);
        grid_->right = std::min(grid_->right, (*tightRect)[2]);
        grid_->top = std::min(grid_->top, (*tightRect)[3]);
    }
    if (tightLayout_) {
        // mpl TightLayoutEngine also expands inter-axes spacing so
        // titles/labels between subplots fit: reserve a row gap covering
        // the lower axes' title + the upper axes' x decorations, and a
        // column gap for y decorations between columns.
        float rowGapPx = 0.0f, colGapPx = 0.0f;
        uint32_t nrows = 1, ncols = 1;
        for (const auto& p : placements_) {
            if (p.mode != PlacementMode::Grid || !p.spec.grid) continue;
            nrows = std::max(nrows, p.spec.grid->rows());
            ncols = std::max(ncols, p.spec.grid->cols());
            const auto& st = p.axes->style();
            float fontPx = st.fontSize * st.dpi / 72.0f;
            float v = 12.0f + 24.0f;  // pad + x tick labels
            if (st.xAxis.visible && !st.xAxis.label.empty())
                v += fontPx + 8.0f;
            if (!st.title.text.empty())
                v += st.title.font.size * st.dpi / 72.0f +
                     st.title.pad + 6.0f;
            rowGapPx = std::max(rowGapPx, v);
            float h = 8.0f;
            if (st.yAxis.visible && !st.yAxis.label.empty())
                h += fontPx + 6.0f;
            colGapPx = std::max(colGapPx, h);
        }
        if (nrows > 1) {
            float axesHPx =
                (grid_->top - grid_->bottom) / float(nrows) *
                extent.height;
            if (axesHPx > 0.0f)
                grid_->hspace = std::max(grid_->hspace,
                                         rowGapPx / axesHPx);
        }
        if (ncols > 1) {
            float axesWPx =
                (grid_->right - grid_->left) / float(ncols) *
                extent.width;
            if (axesWPx > 0.0f)
                grid_->wspace = std::max(grid_->wspace,
                                         colGapPx / axesWPx);
        }
    }
    if (constrainedLayout_) {
        // Constrained layout additionally enforces inter-axes padding for
        // decorations between subplots.
        grid_->wspace = std::max(grid_->wspace, constrainedWSpace);
        grid_->hspace = std::max(grid_->hspace, constrainedHSpace);
    }
}

std::vector<const AxesPlacement*> Figure::axesDrawOrder() const {
    std::vector<const AxesPlacement*> out;
    out.reserve(placements_.size());
    for (const auto& p : placements_) out.push_back(&p);
    std::ranges::stable_sort(out, [](const AxesPlacement* a,
                                     const AxesPlacement* b) {
        return a->axes->zorder() < b->axes->zorder();
    });
    return out;
}

void Figure::applyAspect() {
    for (auto& p : placements_) {
        // Axes::applyAspect covers aspect='equal' (box or datalim
        // adjustable) and an explicit box_aspect; both early-out when
        // neither applies.
        p.axes->applyAspect();
    }
}

void Figure::layout(Extent2D extent) {
    layoutInRect(Rect2D{0, 0, extent.width, extent.height});
}

void Figure::layoutInRect(Rect2D rect) {
    figRect_ = rect;
    // Propagate shared axis ranges before computing rects.
    syncSharedAxes();

    Rect2D fig{0, 0, rect.width, rect.height};
    fig.x = rect.x; fig.y = rect.y;

    // Resolve this figure's grid region inside `rect`.
    // For a subfigure, `rect` is the cell rect; for the top figure it's the
    // whole canvas. grid_->region applies left/right/bottom/top margins.
    if (tightLayout_ || constrainedLayout_)
        computeTightMargins(Extent2D{rect.width, rect.height});
    // matplotlib draws the axes title inside the top margin — no shrink.

    Rect2D region = grid_->region(fig);

    // First pass: grid + figure-fraction placements.
    for (auto& p : placements_) {
        switch (p.mode) {
        case PlacementMode::Grid:
            p.axes->rect = p.spec.grid
                ? p.spec.grid->cellRect(p.spec.grid->resolveRegion(fig),
                                        p.spec)
                : region;
            break;
        case PlacementMode::FigureFraction:
            p.axes->rect = Rect2D{
                fig.x + static_cast<int32_t>(p.fx * fig.width),
                fig.y + static_cast<int32_t>((1.0f - p.fy - p.fh) * fig.height),
                static_cast<uint32_t>(p.fw * fig.width),
                static_cast<uint32_t>(p.fh * fig.height)};
            break;
        default:
            break; // handled in second pass
        }
        // matplotlib shrinks the axes to make room for the colorbar
        // (strip + padding + tick labels live in the reclaimed space).
        const auto& cbs = p.axes->style().colorbar;
        p.axes->setColorbarRegion({});
        if (cbs.visible && !cbs.caxMode &&
            (p.mode == PlacementMode::Grid ||
             p.mode == PlacementMode::FigureFraction)) {
            if (cbs.orientation == "horizontal") {
                // mpl make_axes horizontal: the parent keeps the top
                // (1 - fraction - pad) of its box; the colorbar region
                // is the bottom `fraction` slice.
                float origH = float(p.axes->rect.height);
                float reserve = origH * (cbs.fraction + cbs.pad);
                if (reserve < origH) {
                    float cby = p.axes->rect.y +
                                origH * (1.0f - cbs.fraction);
                    p.axes->setColorbarRegion(Rect2D{
                        p.axes->rect.x, static_cast<int32_t>(cby),
                        p.axes->rect.width,
                        static_cast<uint32_t>(origH * cbs.fraction)});
                    p.axes->rect.height -= static_cast<uint32_t>(reserve);
                }
            } else {
                // mpl make_axes: the parent keeps the left
                // (1 - fraction - pad) of its original box; the colorbar
                // region is the right `fraction` slice.
                float origW = float(p.axes->rect.width);
                float reserve = origW * (cbs.fraction + cbs.pad);
                if (reserve < origW) {
                    float cbx = p.axes->rect.x + origW * (1.0f - cbs.fraction);
                    p.axes->setColorbarRegion(Rect2D{
                        static_cast<int32_t>(cbx), p.axes->rect.y,
                        static_cast<uint32_t>(origW * cbs.fraction),
                        p.axes->rect.height});
                    p.axes->rect.width -= static_cast<uint32_t>(reserve);
                }
            }
        }
    }

    // Aspect-ratio adjustment on grid rects (before dependent placements).
    applyAspect();

    // Second pass: placements relative to a parent axes.
    for (auto& p : placements_) {
        if (!p.relTo) continue;
        const Rect2D pr = p.relTo->rect;
        switch (p.mode) {
        case PlacementMode::Overlay:
            p.axes->rect = pr;
            break;
        case PlacementMode::Inset:
            p.axes->rect = Rect2D{
                pr.x + static_cast<int32_t>(p.fx * pr.width),
                pr.y + static_cast<int32_t>((1.0f - p.fy - p.fh) * pr.height),
                static_cast<uint32_t>(p.fw * pr.width),
                static_cast<uint32_t>(p.fh * pr.height)};
            break;
        case PlacementMode::Located: {
            float padPxX = p.locatedPad * rect.width;
            float padPxY = p.locatedPad * rect.height;
            Rect2D r = pr;
            switch (p.side) {
            case Side::Right:
                r.x = pr.x + static_cast<int32_t>(pr.width + padPxX);
                r.width = static_cast<uint32_t>(p.locatedSize * pr.width);
                break;
            case Side::Left:
                r.width = static_cast<uint32_t>(p.locatedSize * pr.width);
                r.x = pr.x - static_cast<int32_t>(r.width + padPxX);
                break;
            case Side::Top:
                r.height = static_cast<uint32_t>(p.locatedSize * pr.height);
                r.y = pr.y - static_cast<int32_t>(r.height + padPxY);
                break;
            case Side::Bottom:
                r.y = pr.y + static_cast<int32_t>(pr.height + padPxY);
                r.height = static_cast<uint32_t>(p.locatedSize * pr.height);
                break;
            }
            p.axes->rect = r;
            break;
        }
        default:
            break;
        }
    }

    // Recurse into subfigures: each gets its cell rect.
    for (auto& s : subfigs_) {
        Rect2D cell = s.spec.grid ? s.spec.grid->cellRect(region, s.spec)
                                  : region;
        // A subfigure occupies the full cell (its own grid applies margins
        // relative to that rect).
        auto sub = s.figure.get();
        auto* g = &sub->grid();
        float sl = g->left, sr = g->right, sb = g->bottom, st = g->top;
        g->left = 0.0f; g->right = 1.0f; g->bottom = 0.0f; g->top = 1.0f;
        sub->layoutInRect(cell);
        g->left = sl; g->right = sr; g->bottom = sb; g->top = st;
    }
}

} // namespace volcano::plot

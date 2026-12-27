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

/// Paint a legend box whose (bx,by) box-fraction corner sits at `anchor`
/// (canvas px) — shared by the axes and figure legends.
void VectorRenderer::emitLegendBox(VectorCanvas& c,
        const std::vector<LegendVecEntry>& entries,
        const plot::LegendStyle& lg, plot::Color textColor,
        Point2D anchor, float bx, float by, float forceW, float dpi) {
    const float scale = lg.font.size * dpi / (72.0f * 16.0f);
    const float fontPx = 16.0f * scale;
    // mpl FancyBboxPatch boxstyle pad=0 — fancybox adds no padding.
    const float pad = lg.borderPad * fontPx;
    const float handleW = lg.handleLength * fontPx;
    const float textGap = lg.handleTextPad * fontPx;
    const float colGap = lg.columnSpacing * fontPx;
    const float rowSep = lg.labelSpacing * fontPx;

    // mpl handle box extents around the text baseline (see drawLegend).
    const float hBelow = 0.35f * fontPx * (lg.handleHeight - 0.7f);
    const float hBoxH = lg.handleHeight * fontPx - hBelow;
    const float hAbove = hBoxH - hBelow;

    const int n = int(entries.size());
    // mpl np.array_split into `cols` columns: sizes differ by at most
    // one, extras in the FIRST columns; empty trailing columns drop.
    int cols;
    if (lg.nrows > 0) {
        cols = (n + lg.nrows - 1) / lg.nrows;
    } else {
        cols = std::max(1, lg.ncols);
    }
    std::vector<int> colStart(cols), colCount(cols);
    {
        const int base = n / cols, rem = n % cols;
        int at = 0;
        for (int c = 0; c < cols; ++c) {
            colStart[c] = at;
            colCount[c] = base + (c < rem ? 1 : 0);
            at += colCount[c];
        }
        while (cols > 0 && colCount[cols - 1] == 0) --cols;
        colStart.resize(cols);
        colCount.resize(cols);
    }
    if (cols == 0) return;

    // mpl packs rows with the font's OS/2 typo extents (see
    // Renderer::measureLegend); single-line labels only.
    const auto typo = typo_ ? typo_(scale) : std::pair{0.0f, 0.0f};
    const bool haveTypo = typo.first > 0.0f && typo.second > 0.0f;

    struct ItemMetric { float ascent, above, below; };
    std::vector<ItemMetric> im(n);
    for (int i = 0; i < n; ++i) {
        auto m = measure(entries[i].label, scale);
        im[i].ascent = m.ascent;
        const bool single =
            entries[i].label.find('\n') == std::string::npos;
        if (single && haveTypo) {
            im[i].above = std::max(typo.first, hAbove);
            im[i].below = std::max(typo.second, hBelow);
        } else {
            im[i].above = std::max(m.ascent, hAbove);
            im[i].below = std::max(m.height - m.ascent, hBelow);
        }
    }

    std::vector<float> colW(cols, 0.0f), colH(cols, 0.0f);
    for (int col = 0; col < cols; ++col)
        for (int r = 0; r < colCount[col]; ++r) {
            int idx = colStart[col] + r;
            colW[col] = std::max(colW[col],
                handleW + textGap + measure(entries[idx].label, scale).width);
            colH[col] += im[idx].above + im[idx].below + (r ? rowSep : 0.0f);
        }
    float contentW = colGap * (cols - 1);
    for (float w : colW) contentW += w;
    const float contentH = *std::ranges::max_element(colH);

    float titleW = 0.0f, titleH = 0.0f, titleAscent = 0.0f;
    const float titleScale = lg.titleFont.size * dpi / (72.0f * 16.0f);
    if (!lg.title.empty()) {
        auto m = measure(lg.title, titleScale);
        titleW = m.width;
        if (lg.title.find('\n') == std::string::npos && typo_) {
            const auto tt = typo_(titleScale);
            if (tt.first > 0.0f && tt.second > 0.0f) {
                titleH = tt.first + tt.second;
                titleAscent = tt.first;
            } else {
                titleH = m.height;
                titleAscent = m.ascent;
            }
        } else {
            titleH = m.height;
            titleAscent = m.ascent;
        }
    }
    // mpl mode="expand": widen the box; columns share the extra width.
    float boxW = pad * 2 + std::max(contentW, titleW);
    if (forceW > boxW) {
        const float extra = forceW - boxW;
        for (auto& w : colW) w += extra / std::max(1, cols);
        contentW += extra;
        boxW = forceW;
    }
    // Empty title: mpl's TextArea("") drops out of the VPacker — no
    // height and no labelspacing sep.
    const float titleSep = titleH > 0.0f ? rowSep : 0.0f;
    const float boxH = pad * 2 + titleH + titleSep + contentH;

    const float boxX = anchor.x - bx * boxW;
    const float boxY = anchor.y - (1.0f - by) * boxH;

    // mpl alignment: entry block + title align within the inner width.
    const float innerW = boxW - 2.0f * pad;
    const float alignF = lg.alignment == "left" ? 0.0f
                       : lg.alignment == "right" ? 1.0f : 0.5f;
    const float blockShift = std::max(0.0f, innerW - contentW) * alignF;

    if (lg.shadow) {
        const float so = fontPx * 0.25f;
        fillRect(c, {int32_t(boxX + so), int32_t(boxY + so),
                     uint32_t(boxW), uint32_t(boxH)},
                 Color::fromRgba8(0, 0, 0, 100));
    }
    if (lg.frameOn) {
        auto bg = lg.faceColor;
        bg.a *= lg.frameAlpha;
        fillRect(c, {int32_t(boxX), int32_t(boxY),
                     uint32_t(boxW), uint32_t(boxH)}, bg);
        strokeRect(c, {int32_t(boxX), int32_t(boxY),
                       uint32_t(boxW), uint32_t(boxH)},
                   penOf(lg.edgeColor, 1.0f));
    }

    float contentTop = boxY + pad;
    if (titleH > 0.0f) {
        auto m = measure(lg.title, titleScale);
        richText(c, lg.title,
                 boxX + pad + std::max(0.0f, innerW - m.width) * alignF,
                 contentTop + titleAscent, textColor, titleScale);
    }
    contentTop += titleH + titleSep;

    const auto labelColor = lg.labelColor.value_or(textColor);
    const float markerSize = fontPx * lg.markerScale;
    float firstAbove = 0.0f;
    for (int col = 0; col < cols; ++col)
        firstAbove = std::max(firstAbove, im[colStart[col]].above);

    auto handlePoints = [&](const LegendVecEntry& e) {
        if (e.points >= 0) return e.points;
        if (e.points == -2) return lg.numpoints;
        return e.marker == plot::LegendMarker::Circle ? lg.scatterpoints : 0;
    };
    auto disc = [&](float cx, float cy, float r, plot::Color col) {
        std::vector<Point2D> d;
        d.reserve(16);
        for (int k = 0; k < 16; ++k) {
            float a = k * 0.392699f;
            d.push_back({cx + r * std::cos(a), cy + r * std::sin(a)});
        }
        c.polygon(d, col);
    };
    // Marker shapes for legend handles (mirrors Renderer::drawLegend):
    // filled polygons for the regular shapes, stroked arms for the
    // cross/asterisk markers, unit-circle paths scaled by r.
    auto shape = [&](float cx, float cy, float r, plot::MarkerStyle ms,
                     plot::Color col) {
        constexpr float pi = 3.14159265358979f;
        auto poly = [&](int n, float a0) {
            std::vector<Point2D> d;
            d.reserve(size_t(n));
            for (int k = 0; k < n; ++k) {
                const float t = a0 + k * 2.0f * pi / n;
                d.push_back({cx + r * std::cos(t), cy + r * std::sin(t)});
            }
            c.polygon(d, col);
        };
        auto strokes = [&](int arms, float a0) {
            const float lw = std::max(1.0f, r * 0.4f);
            for (int k = 0; k < arms; ++k) {
                const float t = a0 + k * pi / arms;
                line(c, {cx - r * std::cos(t), cy - r * std::sin(t)},
                     {cx + r * std::cos(t), cy + r * std::sin(t)},
                     penOf(col, lw));
            }
        };
        using MS = plot::MarkerStyle;
        switch (ms) {
        case MS::Triangle:    poly(3, -pi / 2.0f); break;
        case MS::TriDown:     poly(3, pi / 2.0f); break;
        case MS::TriLeft:     poly(3, pi); break;
        case MS::TriRight:    poly(3, 0.0f); break;
        case MS::Square:      poly(4, -pi / 4.0f); break;
        case MS::Diamond:     poly(4, -pi / 2.0f); break;
        case MS::ThinDiamond: {
            Point2D v[4] = {{cx, cy - r}, {cx + r * 0.6f, cy},
                            {cx, cy + r}, {cx - r * 0.6f, cy}};
            c.polygon(std::span{v, 4}, col);
            break;
        }
        case MS::Pentagon:    poly(5, -pi / 2.0f); break;
        case MS::Hexagon1:    poly(6, 0.0f); break;
        case MS::Hexagon2:    poly(6, pi / 6.0f); break;
        case MS::Octagon:     poly(8, pi / 8.0f); break;
        case MS::Star: {
            std::vector<Point2D> d;
            d.reserve(10);
            const float ri = r * 0.381966f;
            for (int k = 0; k < 10; ++k) {
                const float ro = (k % 2 == 0) ? r : ri;
                const float t = -pi / 2.0f + k * pi / 5.0f;
                d.push_back({cx + ro * std::cos(t), cy + ro * std::sin(t)});
            }
            c.polygon(d, col);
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

    for (int col = 0; col < cols; ++col) {
        float colX = boxX + pad + blockShift;
        for (int j = 0; j < col; ++j) colX += colW[j] + colGap;
        float baseline = contentTop + firstAbove;
        int prev = -1;
        for (int r = 0; r < colCount[col]; ++r) {
            const int i = colStart[col] + r;
            if (prev >= 0)
                baseline += im[prev].below + rowSep + im[i].above;
            prev = i;
            const float midY = baseline - hAbove + hBoxH * 0.5f;
            const auto& e = entries[i];
            const int npts = handlePoints(e);

            // mpl markerfirst: [handle, text]; else [text, handle].
            const float hX = lg.markerFirst
                ? colX
                : colX + measure(e.label, scale).width + textGap;
            const float tX = lg.markerFirst
                ? colX + handleW + textGap
                : colX;

            const float entryMarkerSize = e.markerSizePt > 0.0f
                ? e.markerSizePt * dpi / 72.0f * lg.markerScale
                : markerSize;
            if (!e.ops.empty()) {
                // Custom handle ops — normalized to the handle cell,
                // same contract as the raster path (Renderer::drawLegend).
                const float cX = hX, cY = midY - hBoxH * 0.5f;
                const float cW = handleW, cH = hBoxH;
                const auto opCol = [&](const plot::LegendHandleOp& o) {
                    return o.color.a > 0.0f ? o.color : e.color;
                };
                const auto opW = [&](const plot::LegendHandleOp& o) {
                    // Pen.width is px — convert pt like the raster path.
                    if (o.widthPt > 0.0f) return o.widthPt * dpi / 72.0f;
                    if (e.lineWidthPt > 0.0f)
                        return e.lineWidthPt * dpi / 72.0f;
                    return 2.0f;
                };
                for (const auto& o : e.ops) {
                    const float ax = cX + o.x0 * cW, ay = cY + o.y0 * cH;
                    const float bx = cX + o.x1 * cW, by = cY + o.y1 * cH;
                    switch (o.kind) {
                    case plot::LegendOpKind::LineSeg:
                        line(c, {ax, ay}, {bx, by}, penOf(opCol(o), opW(o)));
                        break;
                    case plot::LegendOpKind::FilledRect:
                        fillRect(c, {int32_t(std::min(ax, bx)),
                                     int32_t(std::min(ay, by)),
                                     uint32_t(std::abs(bx - ax)),
                                     uint32_t(std::abs(by - ay))},
                                 opCol(o));
                        break;
                    case plot::LegendOpKind::Disc:
                        disc(ax, ay, o.size * cH, opCol(o));
                        break;
                    case plot::LegendOpKind::Marker:
                        // Vector legend has no marker-shape path yet —
                        // draw the disc approximation.
                        disc(ax, ay, o.size * cH, opCol(o));
                        break;
                    }
                }
            } else if (e.marker == plot::LegendMarker::Line) {
                if (e.line) {
                    // mpl: the handle inherits the artist's linewidth (pt→px).
                    const float hwPx = e.lineWidthPt > 0.0f
                        ? e.lineWidthPt * dpi / 72.0f : 2.0f;
                    line(c, {hX, midY}, {hX + handleW, midY},
                         penOf(e.color, hwPx));
                }
                const float rad = e.markerShape != plot::MarkerStyle::None
                    ? entryMarkerSize * 0.5f : entryMarkerSize * 0.3f;
                for (int p = 0; p < npts; ++p) {
                    const float fx = npts == 1 ? 0.5f
                        : float(p) / float(npts - 1);
                    shape(hX + fx * handleW, midY, rad, e.markerShape,
                          e.color);
                }
            } else if (e.marker == plot::LegendMarker::Circle) {
                const float rad = entryMarkerSize * (npts > 1 ? 0.35f : 0.5f);
                // mpl: handle markers carry the collection's edgecolor/
                // linewidth — stroke straddles the path edge.
                const float edgePx = e.edgeColor.a > 0.0f
                    ? (e.lineWidthPt > 0.0f ? e.lineWidthPt * dpi / 72.0f
                                          : 2.0f) * 0.5f
                    : 0.0f;
                for (int p = 0; p < npts; ++p) {
                    const float fx = npts == 1 ? 0.5f
                        : float(p) / float(npts - 1);
                    const float cx = hX + handleW * 0.15f
                                   + fx * handleW * 0.7f;
                    if (edgePx > 0.0f)
                        shape(cx, midY, rad + edgePx, e.markerShape,
                              e.edgeColor);
                    shape(cx, midY, rad - edgePx, e.markerShape, e.color);
                }
            } else {
                const float sx = hX + (handleW - markerSize) / 2.0f;
                fillRect(c, {int32_t(sx), int32_t(midY - markerSize / 2.0f),
                             uint32_t(markerSize), uint32_t(markerSize)},
                         e.color);
            }
            richText(c, e.label, tX, baseline, labelColor, scale);
        }
    }
}

} // namespace volcano::render

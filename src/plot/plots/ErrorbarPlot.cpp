// volcano/plot/plots/ErrorbarPlot.cpp
#include "volcano/plot/plots/ErrorbarPlot.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "volcano/plot/Stroke.hpp"
#include "../VectorEmitHelpers.hpp"
#include "volcano/render/primitives/ReduceRenderer.hpp"
#include "volcano/backend/Backend.hpp"
#include <algorithm>
#include <cmath>

namespace volcano::plot {

std::pair<float, float> ErrorbarPlot::xerrBounds(size_t i) const {
    float lower, upper;
    if (!cfg_.xerrLower.empty() && !cfg_.xerrUpper.empty()) {
        lower = cfg_.xerrLower[i];
        upper = cfg_.xerrUpper[i];
    } else if (!cfg_.xerr.empty()) {
        lower = cfg_.xerr[i];
        upper = cfg_.xerr[i];
    } else {
        return {x_[i], x_[i]};
    }
    return {x_[i] - lower, x_[i] + upper};
}

std::pair<float, float> ErrorbarPlot::yerrBounds(size_t i) const {
    float lower, upper;
    if (!cfg_.yerrLower.empty() && !cfg_.yerrUpper.empty()) {
        lower = cfg_.yerrLower[i];
        upper = cfg_.yerrUpper[i];
    } else if (!cfg_.yerr.empty()) {
        lower = cfg_.yerr[i];
        upper = cfg_.yerr[i];
    } else {
        return {y_[i], y_[i]};
    }
    return {y_[i] - lower, y_[i] + upper};
}

std::vector<LegendHandle> ErrorbarPlot::legendEntries() const {
    if (cfg_.label.empty()) return {};
    LegendHandle h{cfg_.label, cfg_.color, LegendMarker::Line};
    h.lineWidthPt = cfg_.lineWidth;

    const bool hasYerr = !cfg_.yerr.empty() || !cfg_.yerrLower.empty() ||
                         !cfg_.yerrUpper.empty();
    const bool hasXerr = !cfg_.xerr.empty() || !cfg_.xerrLower.empty() ||
                         !cfg_.xerrUpper.empty();

    // mpl HandlerErrorbar._create_artists order: error-bar line(s),
    // cap lines, data line, point marker — all inside one handle cell.
    // Ops use normalized cell coords (LegendHandleOp); the error-bar
    // extent mirrors mpl's 0.5*fontsize half-size ≈ ±0.36 of the cell.
    auto seg = [](float x0, float y0, float x1, float y1, float wpt,
                  Color c) {
        LegendHandleOp o;
        o.kind = LegendOpKind::LineSeg;
        o.x0 = x0; o.y0 = y0; o.x1 = x1; o.y1 = y1;
        o.widthPt = wpt;
        o.color = c;
        return o;
    };
    // mpl capsize is in points; the cell is ~handleHeight*fontsize
    // tall, so a fixed fraction scaled mildly by capsize approximates
    // the real cap width without font metrics at this layer.
    const float capHalf =
        std::clamp(cfg_.capSize > 0.0f ? cfg_.capSize * 0.04f : 0.10f,
                   0.05f, 0.25f);
    constexpr float errLo = 0.14f, errHi = 0.86f;
    if (hasYerr) {
        h.ops.push_back(seg(0.5f, errLo, 0.5f, errHi,
                            cfg_.errorbarWidth, cfg_.errorbarColor));
        if (cfg_.drawCaps) {
            h.ops.push_back(seg(0.5f - capHalf, errLo, 0.5f + capHalf, errLo,
                                cfg_.errorbarWidth, cfg_.errorbarColor));
            h.ops.push_back(seg(0.5f - capHalf, errHi, 0.5f + capHalf, errHi,
                                cfg_.errorbarWidth, cfg_.errorbarColor));
        }
    }
    if (hasXerr) {
        h.ops.push_back(seg(errLo, 0.5f, errHi, 0.5f,
                            cfg_.errorbarWidth, cfg_.errorbarColor));
        if (cfg_.drawCaps) {
            h.ops.push_back(seg(errLo, 0.5f - capHalf, errLo, 0.5f + capHalf,
                                cfg_.errorbarWidth, cfg_.errorbarColor));
            h.ops.push_back(seg(errHi, 0.5f - capHalf, errHi, 0.5f + capHalf,
                                cfg_.errorbarWidth, cfg_.errorbarColor));
        }
    }
    if (cfg_.drawLine)
        h.ops.push_back(seg(0.0f, 0.5f, 1.0f, 0.5f, cfg_.lineWidth,
                            cfg_.color));
    if (cfg_.drawMarker) {
        LegendHandleOp o;
        o.kind = LegendOpKind::Disc;
        o.x0 = 0.5f; o.y0 = 0.5f; o.size = 0.20f;
        o.color = cfg_.markerColor;
        h.ops.push_back(o);
    }
    return {h};
}

void ErrorbarPlot::buildErrorSegments() {
    errorSegments_.clear();
    capYPoints_.clear();
    capXPoints_.clear();
    size_t n = x_.size();
    if (n == 0) return;

    // mpl draws caps as '_' / '|' markers at capsize points — collected
    // here as positions and rendered as markers in px (not segments),
    // so cap size is exact at any axes size.
    float xSpan = *std::max_element(x_.begin(), x_.end()) -
                  *std::min_element(x_.begin(), x_.end());
    float ySpan = *std::max_element(y_.begin(), y_.end()) -
                  *std::min_element(y_.begin(), y_.end());
    if (xSpan <= 0) xSpan = 1;
    if (ySpan <= 0) ySpan = 1;
    // Arrowhead half-extent for lim markers (data-space approximation).
    // capSize is in points — convert to px for the 256px-axes heuristic.
    const float capPx =
        cfg_.capSize * (owner() ? owner()->dpi() : 72.0f) / 72.0f;
    float xCapData = capPx * xSpan / 256.0f;
    float yCapData = capPx * ySpan / 256.0f;

    bool hasXerr = !cfg_.xerr.empty() ||
                   (!cfg_.xerrLower.empty() && !cfg_.xerrUpper.empty());
    bool hasYerr = !cfg_.yerr.empty() ||
                   (!cfg_.yerrLower.empty() && !cfg_.yerrUpper.empty());

    auto flag = [](const std::vector<bool>& f, size_t i) {
        return i < f.size() ? f[i] : false;
    };
    uint32_t every = std::max(1u, cfg_.errorevery);

    for (size_t i = 0; i < n; ++i) {
        if (i % every != 0) continue;  // mpl errorevery

        // Vertical error bar (y direction).
        if (hasYerr) {
            auto [ylo, yhi] = yerrBounds(i);
            bool up = flag(cfg_.uplims, i);    // upper limit → bar goes down
            bool lo = flag(cfg_.lolims, i);    // lower limit → bar goes up
            if (up && !lo) yhi = y_[i];
            if (lo && !up) ylo = y_[i];
            errorSegments_.push_back({x_[i], ylo});
            errorSegments_.push_back({x_[i], yhi});

            if (!lo) {
                if (up) {  // arrowhead at the point end (limit)
                    errorSegments_.push_back({x_[i] - xCapData, yhi - yCapData});
                    errorSegments_.push_back({x_[i], yhi});
                    errorSegments_.push_back({x_[i] + xCapData, yhi - yCapData});
                    errorSegments_.push_back({x_[i], yhi});
                } else if (cfg_.drawCaps) {
                    capYPoints_.push_back({x_[i], yhi});
                }
            }
            if (!up) {
                if (lo) {  // arrowhead at the point end
                    errorSegments_.push_back({x_[i] - xCapData, ylo + yCapData});
                    errorSegments_.push_back({x_[i], ylo});
                    errorSegments_.push_back({x_[i] + xCapData, ylo + yCapData});
                    errorSegments_.push_back({x_[i], ylo});
                } else if (cfg_.drawCaps) {
                    capYPoints_.push_back({x_[i], ylo});
                }
            }
        }

        // Horizontal error bar (x direction).
        if (hasXerr) {
            auto [xlo, xhi] = xerrBounds(i);
            bool xu = flag(cfg_.xuplims, i);
            bool xl = flag(cfg_.xlolims, i);
            if (xu && !xl) xhi = x_[i];
            if (xl && !xu) xlo = x_[i];
            errorSegments_.push_back({xlo, y_[i]});
            errorSegments_.push_back({xhi, y_[i]});

            if (!xl) {
                if (xu) {
                    errorSegments_.push_back({xhi - xCapData, y_[i] - yCapData});
                    errorSegments_.push_back({xhi, y_[i]});
                    errorSegments_.push_back({xhi - xCapData, y_[i] + yCapData});
                    errorSegments_.push_back({xhi, y_[i]});
                } else if (cfg_.drawCaps) {
                    capXPoints_.push_back({xhi, y_[i]});
                }
            }
            if (!xu) {
                if (xl) {
                    errorSegments_.push_back({xlo + xCapData, y_[i] - yCapData});
                    errorSegments_.push_back({xlo, y_[i]});
                    errorSegments_.push_back({xlo + xCapData, y_[i] + yCapData});
                    errorSegments_.push_back({xlo, y_[i]});
                } else if (cfg_.drawCaps) {
                    capXPoints_.push_back({xlo, y_[i]});
                }
            }
        }
    }

    errorVertexCount_ = static_cast<uint32_t>(errorSegments_.size());
    hasErrors_ = hasXerr || hasYerr;
}

void ErrorbarPlot::prepare(render::Renderer& r) {

    // Build error bar segments.
    buildErrorSegments();

    // mpl linewidths are in points — convert with the effective dpi.
    const float kPtPx = (owner() ? owner()->dpi() : 72.0f) / 72.0f;

    // Initialize connecting line renderer.
    if (cfg_.drawLine && x_.size() >= 2) {
        if (!lineRenderer_) lineRenderer_ = r.gpu().createLineRenderer();
        std::vector<Point2D> linePoints;
        linePoints.reserve(x_.size());
        for (size_t i = 0; i < x_.size(); ++i)
            linePoints.push_back({x_[i], y_[i]});
        lineRenderer_->upload(std::span{linePoints.data(), linePoints.size()},
                             cfg_.color, cfg_.lineWidth * kPtPx);
    }

    // Initialize error bar segment renderer.
    if (hasErrors_ && errorVertexCount_ >= 2) {
        if (!errorRenderer_) errorRenderer_ = r.gpu().createLineSegmentRenderer();
        errorRenderer_->upload(std::span{errorSegments_.data(),
                                        errorSegments_.size()},
                              cfg_.errorbarColor, cfg_.errorbarWidth * kPtPx);
    }

    // Initialize point renderer for markers.
    if (cfg_.drawMarker && !x_.empty()) {
        if (!pointRenderer_) pointRenderer_ = r.gpu().createPointRenderer();
        std::vector<Point2D> pts;
        std::vector<Color> colors;
        std::vector<float> sizes;
        pts.reserve(x_.size());
        colors.resize(x_.size(), cfg_.markerColor);
        sizes.resize(x_.size(), cfg_.markerSize * kPtPx);
        for (size_t i = 0; i < x_.size(); ++i)
            pts.push_back({x_[i], y_[i]});
        pointRenderer_->upload(std::span{pts.data(), pts.size()},
                              std::span{colors.data(), colors.size()},
                              std::span{sizes.data(), sizes.size()});
    }

    // Cap markers (mpl draws caps as '_' / '|' markers at capsize pts).
    auto uploadCaps = [&](std::unique_ptr<render::primitives::PointRenderer>& pr,
                          const std::vector<Point2D>& pts) {
        if (pts.empty()) return;
        std::vector<Color> colors(pts.size(), cfg_.errorbarColor);
        std::vector<float> sizes(pts.size(), cfg_.capSize * kPtPx);
        pr->upload(std::span{pts.data(), pts.size()},
                   std::span{colors.data(), colors.size()},
                   std::span{sizes.data(), sizes.size()});
    };
    if (cfg_.drawCaps) {
        if (!capYRenderer_) capYRenderer_ = r.gpu().createPointRenderer();
        if (!capXRenderer_) capXRenderer_ = r.gpu().createPointRenderer();
        uploadCaps(capYRenderer_, capYPoints_);
        uploadCaps(capXRenderer_, capXPoints_);
    }

    prepared_ = true;
}

void ErrorbarPlot::draw(render::Cmd& cmd, render::Renderer& r,
                        const Axes& axes, Rect2D rect) {
    if (!prepared_) return;
    Transform2D t = axes.transform();
    Rect2D vrect = clipRectVk(rect, r.gpu().extent());

    // Draw error bars first (behind line and markers).
    if (hasErrors_ && errorVertexCount_ >= 2)
        errorRenderer_->draw(cmd, vrect, t, errorVertexCount_);

    // Caps as '_' / '|' markers (mpl renders caps via cap marker styles).
    if (cfg_.drawCaps) {
        render::primitives::MarkerParams mp;
        if (capYRenderer_->pointCount() > 0) {
            mp.code = static_cast<float>(
                static_cast<int>(MarkerStyle::HLine));
            capYRenderer_->draw(cmd, vrect, t,
                               capYRenderer_->pointCount(), mp);
        }
        if (capXRenderer_->pointCount() > 0) {
            mp.code = static_cast<float>(
                static_cast<int>(MarkerStyle::VLine));
            capXRenderer_->draw(cmd, vrect, t,
                               capXRenderer_->pointCount(), mp);
        }
    }

    // Draw connecting line.
    if (cfg_.drawLine && x_.size() >= 2)
        lineRenderer_->draw(cmd, vrect, t, static_cast<uint32_t>(x_.size()));

    // Draw markers on top.
    if (cfg_.drawMarker && !x_.empty())
        pointRenderer_->draw(cmd, vrect, t, static_cast<uint32_t>(x_.size()));
}

void ErrorbarPlot::emitVector(render::VectorCanvas& c, const Axes& axes,
                              Rect2D rect) {
    if (errorSegments_.empty() && hasErrors_ == false)
        buildErrorSegments();
    auto toPx = pxMapper(axes, rect);
    const float kPtPx = axes.dpi() / 72.0f;
    // Error bars + caps (line-segment soup, pairs of points).
    render::VectorCanvas::Pen ep;
    ep.color = cfg_.errorbarColor;
    ep.width = cfg_.errorbarWidth * kPtPx;
    for (size_t i = 0; i + 1 < errorSegments_.size(); i += 2) {
        Point2D seg[2] = {toPx(errorSegments_[i]),
                          toPx(errorSegments_[i + 1])};
        c.polyline(seg, ep);
    }
    // Connecting line.
    if (cfg_.drawLine && x_.size() >= 2) {
        std::vector<Point2D> px;
        px.reserve(x_.size());
        for (size_t i = 0; i < x_.size(); ++i)
            px.push_back(toPx({x_[i], y_[i]}));
        render::VectorCanvas::Pen lp;
        lp.color = cfg_.color;
        lp.width = cfg_.lineWidth * kPtPx;
        c.polyline(px, lp);
    }
    // Caps as '_' / '|' markers (px-exact, like mpl).
    if (cfg_.drawCaps) {
        auto gy = markerGeom(MarkerStyle::HLine);
        emitMarkerAt(c, toPx, capYPoints_, gy, cfg_.capSize * kPtPx,
                     cfg_.errorbarColor);
        auto gx = markerGeom(MarkerStyle::VLine);
        emitMarkerAt(c, toPx, capXPoints_, gx, cfg_.capSize * kPtPx,
                     cfg_.errorbarColor);
    }
    // Markers.
    if (cfg_.drawMarker && !x_.empty()) {
        std::vector<Point2D> pts(x_.size());
        for (size_t i = 0; i < x_.size(); ++i) pts[i] = {x_[i], y_[i]};
        auto g = markerGeom(MarkerStyle::Circle);
        emitMarkerAt(c, toPx, pts, g, cfg_.markerSize * kPtPx,
                     cfg_.markerColor);
    }
}

void ErrorbarPlot::contributeToAutoscale(Viewport& v) const {
    for (size_t i = 0; i < x_.size(); ++i) {
        // Include error bar extents.
        auto [xlo, xhi] = xerrBounds(i);
        auto [ylo, yhi] = yerrBounds(i);
        v.x.min = std::min(v.x.min, xlo);
        v.x.max = std::max(v.x.max, xhi);
        v.y.min = std::min(v.y.min, ylo);
        v.y.max = std::max(v.y.max, yhi);
    }
}

void ErrorbarPlot::contributeToAutoscaleGpu(
    render::primitives::ReduceRenderer& reducer, Viewport& v) const {
    // Use the error segment buffer if available (it contains all the
    // extreme points including error bar ends). Fall back to the line
    // renderer's buffer, then to CPU.
    if (hasErrors_ && errorRenderer_->pointCount() > 0) {
        auto r = reducer.reduceMinMax2D(errorRenderer_->pointBuffer(),
                                        errorRenderer_->pointCount());
        if (r) {
            v.x.min = std::min(v.x.min, r->minX);
            v.x.max = std::max(v.x.max, r->maxX);
            v.y.min = std::min(v.y.min, r->minY);
            v.y.max = std::max(v.y.max, r->maxY);
            return;
        }
    }
    if (cfg_.drawLine && lineRenderer_->pointCount() > 0) {
        auto r = reducer.reduceMinMax2D(lineRenderer_->pointBuffer(),
                                        lineRenderer_->pointCount());
        if (r) {
            v.x.min = std::min(v.x.min, r->minX);
            v.x.max = std::max(v.x.max, r->maxX);
            v.y.min = std::min(v.y.min, r->minY);
            v.y.max = std::max(v.y.max, r->maxY);
            return;
        }
    }
    contributeToAutoscale(v);
}

} // namespace volcano::plot

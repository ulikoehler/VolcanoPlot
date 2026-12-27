// volcano/plot/plots/Axes3DPlot.cpp — mplot3d-style axes box
#include "volcano/plot/plots/Axes3DPlot.hpp"
#include "volcano/plot/Ticks.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/text/TextRenderer.hpp"
#include "volcano/backend/Backend.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <functional>
#include <limits>

namespace volcano::plot {
namespace {

// NDC variant with the historical cw==0 → 1e-9 guard (the label/tick
// math keeps its original degenerate behaviour).
Point2D projectNdc(const std::array<float, 16>& vp,
                   float x, float y, float z) {
    float cx = vp[0]*x + vp[1]*y + vp[2]*z + vp[3];
    float cy = vp[4]*x + vp[5]*y + vp[6]*z + vp[7];
    float cw = vp[12]*x + vp[13]*y + vp[14]*z + vp[15];
    if (cw == 0.0f) cw = 1e-9f;
    // -ndcY: Vulkan NDC +y is down; the 2D renderers expect y-up data.
    return {cx / cw, -cy / cw};
}

} // namespace

Axes3DPlot::Axes3DPlot(Camera3D camera, Viewport dataRange,
                       Axes3DConfig config)
    : camera_(camera), range_(dataRange), config_(std::move(config)) {}

void Axes3DPlot::recomputeRange() {
    if (!owner()) return;
    constexpr float inf = std::numeric_limits<float>::infinity();
    Viewport v{inf, -inf, inf, -inf, inf, -inf};
    for (auto& p : owner()->plots()) {
        if (p.get() == this || !p->camera3D()) continue;
        p->contributeToAutoscale(v);
    }
    if (v.x.min <= v.x.max) range_.x = v.x;
    if (v.y.min <= v.y.max) range_.y = v.y;
    if (v.z.min <= v.z.max) range_.z = v.z;
    manualX_ = manualY_ = manualZ_ = false;
    invalidate();
}

void Axes3DPlot::setXTickValues(std::vector<float> v,
                                std::vector<std::string> labels) {
    config_.xTicks = std::move(v);
    config_.xTickLabels = std::move(labels);
    invalidate();
}
void Axes3DPlot::setYTickValues(std::vector<float> v,
                                std::vector<std::string> labels) {
    config_.yTicks = std::move(v);
    config_.yTickLabels = std::move(labels);
    invalidate();
}
void Axes3DPlot::setZTickValues(std::vector<float> v,
                                std::vector<std::string> labels) {
    config_.zTicks = std::move(v);
    config_.zTickLabels = std::move(labels);
    invalidate();
}

const std::vector<float>& Axes3DPlot::xTickValues() const {
    return config_.xTicks.empty() ? lastXTicks_ : config_.xTicks;
}
const std::vector<float>& Axes3DPlot::yTickValues() const {
    return config_.yTicks.empty() ? lastYTicks_ : config_.yTicks;
}
const std::vector<float>& Axes3DPlot::zTickValues() const {
    return config_.zTicks.empty() ? lastZTicks_ : config_.zTicks;
}

void Axes3DPlot::contributeToAutoscale(Viewport& v) const {
    v.x = {std::min(v.x.min, range_.x.min), std::max(v.x.max, range_.x.max)};
    v.y = {std::min(v.y.min, range_.y.min), std::max(v.y.max, range_.y.max)};
    v.z = {std::min(v.z.min, range_.z.min), std::max(v.z.max, range_.z.max)};
}

Viewport Axes3DPlot::displayRange() const {
    Viewport d = range_;
    if (auto* o = owner()) {
        auto pad = [](plot::Range& r, float m) {
            float p = (r.max - r.min) * m;
            r.min -= p; r.max += p;
        };
        if (!manualX_) pad(d.x, o->marginX());
        if (!manualY_) pad(d.y, o->marginY());
        if (!manualZ_) pad(d.z, o->zMargin());
    }
    return d;
}

void Axes3DPlot::prepare(render::Renderer& r) {
    // Idempotent: rebuild all cached geometry (invalidate() also clears).
    paneTris_.clear(); lineSegs_.clear(); axisSegs_.clear(); labels_.clear();

    // mpl autoscale margins apply to the 3D box too — the camera data
    // box (and therefore every 3D plot's projection) spans the padded
    // display range, so panes/ticks/labels and data stay consistent.
    const Viewport dr = displayRange();
    camera_.dataMin = {dr.x.min, dr.y.min, dr.z.min};
    camera_.dataMax = {dr.x.max, dr.y.max, dr.z.max};
    if (owner())
        for (auto& p : owner()->plots())
            if (auto* c = p->camera3D()) {
                c->dataMin = camera_.dataMin;
                c->dataMax = camera_.dataMax;
            }
    vp_ = camera_.viewProjection();
    const auto& vp = vp_;

    const float x0 = dr.x.min, x1 = dr.x.max;
    const float y0 = dr.y.min, y1 = dr.y.max;
    const float z0 = dr.z.min, z1 = dr.z.max;
    float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, cz = (z0 + z1) / 2;
    (void)cx; (void)cy; (void)cz;

    // Pane faces: the far side of each axis (opposite the camera eye).
    // With box normalization the eye is in box space centered at 0, so
    // sign(eye) selects the near face; the pane is the opposite face.
    float xp = camera_.eye.x > 0 ? x0 : x1;
    float yp = camera_.eye.y > 0 ? y0 : y1;
    float zp = camera_.eye.z > 0 ? z0 : z1;

    // P: raw world point (renderer projects it); Pn: NDC for the
    // screen-space tick/label math.
    auto P = [&](float x, float y, float z) { return Point3D{x, y, z}; };
    auto Pn = [&](float x, float y, float z) {
        return projectNdc(vp, x, y, z); };
    auto quad = [&](Point3D a, Point3D b, Point3D c, Point3D d) {
        paneTris_.insert(paneTris_.end(), {a, b, c, a, c, d});
    };

    // Pane fills (projected quads → two triangles each).
    if (config_.panes) {
        quad(P(xp, y0, z0), P(xp, y1, z0), P(xp, y1, z1), P(xp, y0, z1));
        quad(P(x0, yp, z0), P(x1, yp, z0), P(x1, yp, z1), P(x0, yp, z1));
        quad(P(x0, y0, zp), P(x1, y0, zp), P(x1, y1, zp), P(x0, y1, zp));
    }

    auto clipT = [](std::vector<float>& ts, float lo, float hi) {
        std::erase_if(ts, [&](float t) { return t < lo - 1e-6f || t > hi + 1e-6f; });
    };
    MaxNLocator loc(config_.tickBins);
    auto pickTicks = [&](const std::vector<float>& explicit_,
                         std::vector<float>& last,
                         float lo, float hi) {
        std::vector<float> ts;
        if (!explicit_.empty()) ts = explicit_;
        else { ts = loc.tickValues(lo, hi); last = ts; }
        clipT(ts, lo, hi);
        return ts;
    };
    auto xt = pickTicks(config_.xTicks, lastXTicks_, x0, x1);
    auto yt = pickTicks(config_.yTicks, lastYTicks_, y0, y1);
    auto zt = pickTicks(config_.zTicks, lastZTicks_, z0, z1);

    auto seg = [&](Point3D a, Point3D b) {
        lineSegs_.push_back(a); lineSegs_.push_back(b);
    };

    // Pane gridlines at tick positions.
    if (config_.grid) {
        for (float t : yt) { seg(P(xp, t, z0), P(xp, t, z1)); }
        for (float t : zt) { seg(P(xp, y0, t), P(xp, y1, t)); }
        for (float t : xt) { seg(P(t, yp, z0), P(t, yp, z1)); }
        for (float t : zt) { seg(P(x0, yp, t), P(x1, yp, t)); }
        for (float t : xt) { seg(P(t, y0, zp), P(t, y1, zp)); }
        for (float t : yt) { seg(P(x0, t, zp), P(x1, t, zp)); }
    }

    // 12 box edges.
    if (config_.edges) {
        for (float x : {x0, x1})
            for (float y : {y0, y1}) seg(P(x, y, z0), P(x, y, z1));
        for (float x : {x0, x1})
            for (float z : {z0, z1}) seg(P(x, y0, z), P(x, y1, z));
        for (float y : {y0, y1})
            for (float z : {z0, z1}) seg(P(x0, y, z), P(x1, y, z));
    }

    // Tick labels on the three outer axis edges:
    //   x axis: front-bottom edge (y = front, z = zmin)
    //   y axis: front-bottom edge (x = front, z = zmin)
    //   z axis: front vertical edge (x = front, y = front)
    // "front" is the near side for that axis.
    float yf = camera_.eye.y > 0 ? y1 : y0;
    float xf = camera_.eye.x > 0 ? x1 : x0;
    // mpl places the z axis on the rightmost vertical box edge.
    float zx = xf, zy = yf, bestX = -2.0f;
    for (float ex : {x0, x1})
        for (float ey : {y0, y1}) {
            float nx = Pn(ex, ey, cz).x;
            if (nx > bestX) { bestX = nx; zx = ex; zy = ey; }
        }
    // Box center in NDC — tick marks and labels point away from it.
    auto ctr = Pn(cx, cy, cz);

    // Axis lines: the three tick edges are drawn darker than the pane
    // edges (matplotlib draws the mplot3d axis line over the box edge).
    // Tick marks protrude outward perpendicular to each edge (mpl
    // tick_out); labels are centered just beyond the marks.
    auto axisEdge = [&](Point2D a, Point2D b, const std::vector<float>& ts,
                        const std::vector<std::string>& tickLabels,
                        const std::function<Point2D(float)>& tickPt,
                        const std::string& axisLabel) {
        axisSegs_.push_back(a); axisSegs_.push_back(b);
        float dx = b.x - a.x, dy = b.y - a.y;
        float n = std::sqrt(dx*dx + dy*dy);
        if (n < 1e-9f) return;
        Point2D perp{-dy / n, dx / n};
        // Flip perp so it points away from the box center.
        Point2D mid{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f};
        if (perp.x * (mid.x - ctr.x) + perp.y * (mid.y - ctr.y) < 0.0f) {
            perp.x = -perp.x; perp.y = -perp.y;
        }
        ScalarFormatter fmt;
        fmt.setLocs(ts);  // uniform precision across labels, like mpl
        for (size_t ti = 0; ti < ts.size(); ++ti) {
            float t = ts[ti];
            Point2D p = tickPt(t);
            axisSegs_.push_back(p);
            axisSegs_.push_back({p.x + perp.x * config_.tickSize,
                                 p.y + perp.y * config_.tickSize});
            if (config_.tickLabels) {
                // mpl labels= kwarg overrides the formatted text.
                std::string text =
                    ti < tickLabels.size() ? tickLabels[ti]
                                           : fmt.format(t, 0);
                labels_.push_back({p.x + perp.x * config_.labelPad,
                                   p.y + perp.y * config_.labelPad, text});
            }
        }
        // Axis label centered on the edge, beyond the tick labels
        // (matplotlib Axes3D set_xlabel/set_ylabel/set_zlabel).
        if (!axisLabel.empty())
            labels_.push_back({mid.x + perp.x * config_.axisLabelPad,
                               mid.y + perp.y * config_.axisLabelPad,
                               axisLabel});
    };
    axisEdge(Pn(x0, yf, z0), Pn(x1, yf, z0), xt, config_.xTickLabels,
             [&](float t) { return Pn(t, yf, z0); }, config_.xLabel);
    axisEdge(Pn(xf, y0, z0), Pn(xf, y1, z0), yt, config_.yTickLabels,
             [&](float t) { return Pn(xf, t, z0); }, config_.yLabel);
    axisEdge(Pn(zx, zy, z0), Pn(zx, zy, z1), zt, config_.zTickLabels,
             [&](float t) { return Pn(zx, zy, t); }, config_.zLabel);

    if (!paneTris_.empty()) {
        if (!fillRenderer_) fillRenderer_ = r.gpu().createFillRenderer();
        std::vector<Color> cols(paneTris_.size(), config_.paneColor);
        fillRenderer_->upload3D(std::span{paneTris_}, std::span{cols},
                                vp_);
    }
    if (!lineSegs_.empty()) {
        if (!lineRenderer_) lineRenderer_ = r.gpu().createLineSegmentRenderer();
        lineRenderer_->upload3D(std::span{lineSegs_}, config_.edgeColor,
                                config_.lineWidth *
                                    (owner() ? owner()->dpi() : 72.0f) /
                                    72.0f, vp_);
    }
    if (!axisSegs_.empty()) {
        if (!axisRenderer_) axisRenderer_ = r.gpu().createLineSegmentRenderer();
        axisRenderer_->upload(std::span{axisSegs_}, config_.axisColor,
                             config_.lineWidth *
                                 (owner() ? owner()->dpi() : 72.0f) / 72.0f);
    }
    prepared_ = true;
}

void Axes3DPlot::draw(render::Cmd& cmd, render::Renderer& r,
                      const Axes&, Rect2D rect) {
    if (!prepared_) return;

    Transform2D t;
    t.view.x = {-1.0f, 1.0f};
    t.view.y = {-1.0f, 1.0f};
    t.view.z = {0, 1};
    Rect2D vrect = clipRectVk(rect, r.gpu().extent());

    if (!paneTris_.empty())
        fillRenderer_->draw(cmd, vrect, t);
    if (!lineSegs_.empty())
        lineRenderer_->draw(cmd, vrect, t,
                           static_cast<uint32_t>(lineSegs_.size()));
    if (!axisSegs_.empty())
        axisRenderer_->draw(cmd, vrect, t,
                           static_cast<uint32_t>(axisSegs_.size()));

    // Tick labels in pixel space. NDC (x, y-up) → pixel.
    if (config_.tickLabels && !labels_.empty()) {
        auto& text = r.gpu().text();
        auto ext = r.gpu().extent();
        Rect2D fullRect{0, 0, ext.width, ext.height};
        for (const auto& l : labels_) {
            float px = rect.x + (l.x + 1.0f) * 0.5f * rect.width;
            float py = rect.y + (1.0f - (l.y + 1.0f) * 0.5f) * rect.height;
            auto m = text.measureText(l.text, 1.0f);
            // draw() takes the baseline y: center vertically on the
            // label point via baseline = py + ascent - height/2.
            text.draw(cmd, fullRect, l.text,
                      px - m.width * 0.5f,
                      py + m.ascent - m.height * 0.5f,
                      config_.labelColor, 1.0f);
        }
    }
}

} // namespace volcano::plot

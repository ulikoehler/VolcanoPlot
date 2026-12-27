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
    // mpl _autoscale_axis → set_bound(v0, v1, self._view_margin):
    // ±span/48 view margin, part of autoscaling → non-manual axes
    // only. Manual set_*lim3d goes through _set_lim3d where
    // view_margin = rcParams['axes3d.automargin'] ? 1/48 : 0, and the
    // rcParam defaults to False (matplotlibrc:453).
    auto padView = [](plot::Range& r) {
        if (!(r.min < r.max)) return;
        float p = (r.max - r.min) / 48.0f;
        r.min -= p; r.max += p;
    };
    if (!manualX_) padView(d.x);
    if (!manualY_) padView(d.y);
    if (!manualZ_) padView(d.z);
    return d;
}

void Axes3DPlot::prepare(render::Renderer& r) {
    // Idempotent: rebuild all cached geometry (invalidate() also clears).
    paneTris_.clear(); gridSegs_.clear(); edgeSegs_.clear();
    axisSegs_.clear(); anchors_.clear();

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

    const float lo[3] = {dr.x.min, dr.y.min, dr.z.min};
    const float hi[3] = {dr.x.max, dr.y.max, dr.z.max};

    // Full projection: {x, y-up NDC, clip-z/w depth} — the y-up NDC is
    // the same convention projectPoint3D produces for the 3D primitives.
    auto P3 = [&](float x, float y, float z) -> std::array<float, 3> {
        float cx = vp[0]*x + vp[1]*y + vp[2]*z + vp[3];
        float cy = vp[4]*x + vp[5]*y + vp[6]*z + vp[7];
        float cz = vp[8]*x + vp[9]*y + vp[10]*z + vp[11];
        float cw = vp[12]*x + vp[13]*y + vp[14]*z + vp[15];
        if (cw == 0.0f) cw = 1e-9f;
        return {cx / cw, -cy / cw, cz / cw};
    };
    auto Pn = [&](float x, float y, float z) {
        auto q = P3(x, y, z);
        return Point2D{q[0], q[1]};
    };
    auto P = [&](float x, float y, float z) { return Point3D{x, y, z}; };
    auto quad = [&](Point3D a, Point3D b, Point3D c, Point3D d) {
        paneTris_.insert(paneTris_.end(), {a, b, c, a, c, d});
    };

    // --- mpl axis3d._get_coord_info (axes3d view is 'z' vertical) ---
    // Cube corners in mpl's order (bit0=x, bit1=y, bit2=z) and the six
    // bounding planes; `highs[i]` marks which side of axis i faces the
    // camera (smaller mean projected depth = nearer).
    static const int kPlanes[6][4] = {
        {0,3,7,4}, {1,2,6,5},   // yz planes: x = min, x = max
        {0,1,5,4}, {3,2,6,7},   // xz planes: y = min, y = max
        {0,1,2,3}, {4,5,6,7}};  // xy planes: z = min, z = max
    float cpos[8][3], pz[8];
    for (int i = 0; i < 8; ++i) {
        cpos[i][0] = (i & 1) ? hi[0] : lo[0];
        cpos[i][1] = (i & 2) ? hi[1] : lo[1];
        cpos[i][2] = (i & 4) ? hi[2] : lo[2];
        pz[i] = P3(cpos[i][0], cpos[i][1], cpos[i][2])[2];
    }
    bool highs[3];
    for (int i = 0; i < 3; ++i) {
        float z0 = 0.0f, z1 = 0.0f;
        for (int k = 0; k < 4; ++k) {
            z0 += pz[kPlanes[2 * i][k]];
            z1 += pz[kPlanes[2 * i + 1][k]];
        }
        highs[i] = z0 < z1;
    }
    // mpl minmax/maxmin: minmax is the camera-facing side of each axis
    // (also the drawn pane coordinate), maxmin the far side.
    float minmax[3], maxmin[3];
    for (int i = 0; i < 3; ++i) {
        minmax[i] = highs[i] ? hi[i] : lo[i];
        maxmin[i] = highs[i] ? lo[i] : hi[i];
        centers_[i] = 0.5f * (lo[i] + hi[i]);
        deltas_[i] = (hi[i] - lo[i]) * 0.08f;   // mpl _calc_centers_deltas
    }

    // Pane fills — one translucent quad per camera-facing box face.
    if (config_.panes) {
        quad(P(minmax[0], lo[1], lo[2]), P(minmax[0], hi[1], lo[2]),
             P(minmax[0], hi[1], hi[2]), P(minmax[0], lo[1], hi[2]));
        quad(P(lo[0], minmax[1], lo[2]), P(hi[0], minmax[1], lo[2]),
             P(hi[0], minmax[1], hi[2]), P(lo[0], minmax[1], hi[2]));
        quad(P(lo[0], lo[1], minmax[2]), P(hi[0], lo[1], minmax[2]),
             P(hi[0], hi[1], minmax[2]), P(lo[0], hi[1], minmax[2]));
    }

    // mpl 3D axes use AutoLocator (nbins='auto'→tick_space≈9,
    // steps=[1,2,2.5,5,10]) with raw_step scaled by 23/24 (axes3d.py
    // automargin compensation). config_.xTicks etc. are mpl's explicit
    // set_xticks values (empty → locator).
    MaxNLocator loc(config_.tickBins);
    loc.setSteps({1.0f, 2.0f, 2.5f, 5.0f, 10.0f});
    loc.setRawStepScale(23.0 / 24.0);
    auto clipT = [](std::vector<float>& ts, float l, float h) {
        std::erase_if(ts, [&](float t) { return t < l - 1e-6f || t > h + 1e-6f; });
    };
    auto pickTicks = [&](const std::vector<float>& explicit_,
                         std::vector<float>& last, int a) {
        std::vector<float> ts;
        if (!explicit_.empty()) ts = explicit_;
        else { ts = loc.tickValues(lo[a], hi[a]); last = ts; }
        clipT(ts, lo[a], hi[a]);
        return ts;
    };
    auto xt = pickTicks(config_.xTicks, lastXTicks_, 0);
    auto yt = pickTicks(config_.yTicks, lastYTicks_, 1);
    auto zt = pickTicks(config_.zTicks, lastZTicks_, 2);
    const std::vector<float>* tickLists[3] = {&xt, &yt, &zt};
    const std::vector<std::string>* tickLabelLists[3] = {
        &config_.xTickLabels, &config_.yTickLabels, &config_.zTickLabels};

    // mpl draw_grid: each tick emits an L-shaped 3-point path wrapping
    // the box corner — p0 offset along coord (a+1)%3, p2 along (a+2)%3,
    // both at the minmax/maxmin frame (axis3d.py draw_grid).
    if (config_.grid) {
        for (int a = 0; a < 3; ++a) {
            for (float t : *tickLists[a]) {
                float base[3] = {minmax[0], minmax[1], minmax[2]};
                base[a] = t;
                float p0[3] = {base[0], base[1], base[2]};
                p0[(a + 1) % 3] = maxmin[(a + 1) % 3];
                float p2[3] = {base[0], base[1], base[2]};
                p2[(a + 2) % 3] = maxmin[(a + 2) % 3];
                gridSegs_.push_back(P(p0[0], p0[1], p0[2]));
                gridSegs_.push_back(P(base[0], base[1], base[2]));
                gridSegs_.push_back(P(base[0], base[1], base[2]));
                gridSegs_.push_back(P(p2[0], p2[1], p2[2]));
            }
        }
    }

    // 12 box edges — off by default (mpl pane edgecolor == facecolor).
    if (config_.edges) {
        for (float x : {lo[0], hi[0]})
            for (float y : {lo[1], hi[1]}) {
                edgeSegs_.push_back(P(x, y, lo[2]));
                edgeSegs_.push_back(P(x, y, hi[2]));
            }
        for (float x : {lo[0], hi[0]})
            for (float z : {lo[2], hi[2]}) {
                edgeSegs_.push_back(P(x, lo[1], z));
                edgeSegs_.push_back(P(x, hi[1], z));
            }
        for (float y : {lo[1], hi[1]})
            for (float z : {lo[2], hi[2]}) {
                edgeSegs_.push_back(P(lo[0], y, z));
                edgeSegs_.push_back(P(hi[0], y, z));
            }
    }

    // --- mpl axis lines, ticks and label anchors ---------------------
    // _get_axis_line_edge_points (position='default', vertical_axis='z'):
    // ep0 = minmax with juggled[0] taken from maxmin; ep1 = ep0 with
    // juggled[1] likewise. tickdir per _AXINFO (x→1, y→0, z→0).
    static const int kJug[3][2] = {{1, 0}, {0, 1}, {0, 2}};
    static const int kTickdir[3] = {1, 0, 0};
    const std::string* axisLabels[3] = {&config_.xLabel,
                                        &config_.yLabel,
                                        &config_.zLabel};
    for (int a = 0; a < 3; ++a) {
        float e0[3] = {minmax[0], minmax[1], minmax[2]};
        e0[kJug[a][0]] = maxmin[kJug[a][0]];
        float e1[3] = {e0[0], e0[1], e0[2]};
        e1[kJug[a][1]] = maxmin[kJug[a][1]];

        // Axis line itself (mpl axisline: axes.linewidth/edgecolor).
        axisSegs_.push_back(Pn(e0[0], e0[1], e0[2]));
        axisSegs_.push_back(Pn(e1[0], e1[1], e1[2]));

        const int td = kTickdir[a];
        const float tdd = highs[td] ? deltas_[td] : -deltas_[td];
        const float out = e0[td] + 0.1f * tdd;   // outward_factor
        const float inn = e0[td] - 0.2f * tdd;   // inward_factor

        ScalarFormatter fmt;
        fmt.setLocs(*tickLists[a]);  // uniform precision, like mpl
        const auto& ticks = *tickLists[a];
        const auto& tlabels = *tickLabelLists[a];
        for (size_t ti = 0; ti < ticks.size(); ++ti) {
            float t = ticks[ti];
            float po[3] = {e0[0], e0[1], e0[2]};
            po[a] = t; po[td] = out;
            float pi[3] = {e0[0], e0[1], e0[2]};
            pi[a] = t; pi[td] = inn;
            axisSegs_.push_back(Pn(po[0], po[1], po[2]));
            axisSegs_.push_back(Pn(pi[0], pi[1], pi[2]));
            if (config_.tickLabels) {
                // mpl labels= kwarg overrides the formatted text.
                std::string text = ti < tlabels.size() ? tlabels[ti]
                                                       : fmt.format(t, 0);
                // Label anchor: edgep1 with index=tick loc (the
                // move_from_center offset is applied in draw()).
                float lp[3] = {e0[0], e0[1], e0[2]};
                lp[a] = t;
                anchors_.push_back(
                    {{lp[0], lp[1], lp[2]}, uint8_t(a),
                     config_.tickPad + 8.0f, false, 0.0f, text});
            }
        }

        // Axis label: midpoint of the edge moved off-center by
        // (labelpad + 21)pt; rotated to the edge direction when the
        // text is longer than 4 chars (mpl get_rotate_label default).
        if (!axisLabels[a]->empty()) {
            float lp[3];
            for (int i = 0; i < 3; ++i) lp[i] = 0.5f * (e0[i] + e1[i]);
            auto s0 = Pn(e0[0], e0[1], e0[2]);
            auto s1 = Pn(e1[0], e1[1], e1[2]);
            float rot = 0.0f;
            if (axisLabels[a]->size() > 4) {
                // mpl angle in display (y-up) coords, normalized to
                // (-90, 90] deg by art3d._norm_text_angle; VP rotation
                // is clockwise-positive in y-down screen space, i.e.
                // the negated angle.
                float dy = s1.y - s0.y, dx = s1.x - s0.x;
                float deg = std::atan2(dy, dx) * 180.0f / float(M_PI);
                deg = std::fmod(deg + 180.0f, 180.0f);
                if (deg < 0.0f) deg += 180.0f;
                if (deg > 90.0f) deg -= 180.0f;
                rot = -deg * float(M_PI) / 180.0f;
            }
            anchors_.push_back(
                {{lp[0], lp[1], lp[2]}, uint8_t(a),
                 config_.axisLabelPad + 21.0f, true, rot,
                 *axisLabels[a]});
        }
    }

    const float lineWpx = config_.lineWidth *
        (owner() ? owner()->dpi() : 72.0f) / 72.0f;
    if (!paneTris_.empty()) {
        if (!fillRenderer_) fillRenderer_ = r.gpu().createFillRenderer();
        // Quads are appended x,y,z — each pane gets its mpl panecolor.
        const Color paneCols[3] = {config_.paneColorX, config_.paneColorY,
                                   config_.paneColorZ};
        std::vector<Color> cols;
        cols.reserve(paneTris_.size());
        for (size_t q = 0; q < paneTris_.size() / 6; ++q)
            for (int k = 0; k < 6; ++k)
                cols.push_back(paneCols[std::min(q, size_t(2))]);
        fillRenderer_->upload3D(std::span{paneTris_}, std::span{cols},
                                vp_);
    }
    if (!gridSegs_.empty()) {
        if (!gridRenderer_) gridRenderer_ = r.gpu().createLineSegmentRenderer();
        gridRenderer_->upload3D(std::span{gridSegs_}, config_.gridColor,
                                lineWpx, vp_);
    }
    if (!edgeSegs_.empty()) {
        if (!edgeRenderer_) edgeRenderer_ = r.gpu().createLineSegmentRenderer();
        edgeRenderer_->upload3D(std::span{edgeSegs_}, config_.edgeColor,
                                lineWpx, vp_);
    }
    if (!axisSegs_.empty()) {
        if (!axisRenderer_) axisRenderer_ = r.gpu().createLineSegmentRenderer();
        axisRenderer_->upload(std::span{axisSegs_}, config_.axisColor,
                              lineWpx);
    }
    prepared_ = true;
}

void Axes3DPlot::draw(render::Cmd& cmd, render::Renderer& r,
                      const Axes& axes, Rect2D rect) {
    if (!prepared_) return;

    Transform2D t;
    t.view.x = {-1.0f, 1.0f};
    t.view.y = {-1.0f, 1.0f};
    t.view.z = {0, 1};
    Rect2D vrect = clipRectVk(rect, r.gpu().extent());

    if (!paneTris_.empty())
        fillRenderer_->draw(cmd, vrect, t);
    if (!gridSegs_.empty())
        gridRenderer_->draw(cmd, vrect, t,
                            static_cast<uint32_t>(gridSegs_.size()));
    if (!edgeSegs_.empty())
        edgeRenderer_->draw(cmd, vrect, t,
                            static_cast<uint32_t>(edgeSegs_.size()));
    if (!axisSegs_.empty())
        axisRenderer_->draw(cmd, vrect, t,
                            static_cast<uint32_t>(axisSegs_.size()));

    // Tick/axis labels: anchors were stored in view-limit space during
    // prepare(); the move_from_center offset needs mpl's
    // deltas_per_point, which depends on the axes size in inches — only
    // known here (rect + dpi).
    if (!anchors_.empty()) {
        auto& text = r.gpu().text();
        auto ext = r.gpu().extent();
        Rect2D fullRect{0, 0, ext.width, ext.height};
        const float dpi = axes.dpi();
        // mpl: ax_inches = axes.bbox.size / dpi;
        // ax_points_estimate = 72 * (w_in + h_in);
        // deltas_per_point = 48 / ax_points_estimate.
        const float dpp =
            48.0f * dpi / (72.0f * (float(rect.width) + float(rect.height)));
        const auto& st = axes.style();
        const float pt2sc = dpi / (72.0f * 16.0f);  // atlas is 16px @ scale 1
        // z shares x's fonts — mpl sizes all three from the same
        // medium labelsize/ticklabelsize rcParams by default.
        const float tickPt[3] = {st.xAxis.tickFont.size,
                                 st.yAxis.tickFont.size,
                                 st.xAxis.tickFont.size};
        const float labPt[3] = {st.xAxis.labelFont.size,
                                st.yAxis.labelFont.size,
                                st.xAxis.labelFont.size};
        for (const auto& an : anchors_) {
            // _move_from_center: push every non-axis coord away from
            // the view-limit center by off*dpp*deltas[i].
            float pos[3] = {an.p[0], an.p[1], an.p[2]};
            for (int i = 0; i < 3; ++i) {
                if (i == an.axis) continue;
                const float s = pos[i] >= centers_[i] ? 1.0f : -1.0f;
                pos[i] += s * an.off * dpp * deltas_[i];
            }
            const float cx = vp_[0]*pos[0] + vp_[1]*pos[1] + vp_[2]*pos[2] + vp_[3];
            const float cy = vp_[4]*pos[0] + vp_[5]*pos[1] + vp_[6]*pos[2] + vp_[7];
            const float cw = vp_[12]*pos[0] + vp_[13]*pos[1] + vp_[14]*pos[2] + vp_[15];
            const float w = cw == 0.0f ? 1e-9f : cw;
            const float nx = cx / w, ny = -cy / w;
            const float px = rect.x + (nx + 1.0f) * 0.5f * rect.width;
            const float py = rect.y + (1.0f - (ny + 1.0f) * 0.5f) * rect.height;
            const float scale =
                (an.axisLabel ? labPt[an.axis] : tickPt[an.axis]) * pt2sc;
            if (!an.axisLabel) {
                // mpl tick labels: va='top', ha='center', unrotated.
                auto m = text.measureText(an.text, scale);
                text.draw(cmd, fullRect, an.text,
                          px - m.width * 0.5f, py + m.ascent,
                          config_.labelColor, scale);
            } else {
                // mpl axis labels: va='center', ha='center',
                // rotation_mode='anchor' — center the text on the
                // anchor, then rotate about it.
                auto m = text.measureText(an.text, scale);
                const float ox = m.width * 0.5f;
                const float oy = m.height * 0.5f - m.ascent;
                const float cr = std::cos(an.rotation);
                const float sr = std::sin(an.rotation);
                const float rx = ox * cr - oy * sr;
                const float ry = ox * sr + oy * cr;
                text.draw(cmd, fullRect, an.text,
                          px - rx, py - ry,
                          config_.labelColor, scale, an.rotation);
            }
        }
    }
}

} // namespace volcano::plot

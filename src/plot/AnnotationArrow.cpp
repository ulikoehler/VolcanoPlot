// volcano/plot/AnnotationArrow.cpp — arrowstyle geometry (mpl transmute)
#include "volcano/plot/Annotation.hpp"
#include "volcano/plot/Axes.hpp"

#include <algorithm>
#include <array>
#include <tuple>
#include <charconv>
#include <cmath>

namespace volcano::plot {
namespace {

/// Unit tangent at a path end and its left normal (screen Y-down).
struct EndFrame { Point2D u, n; };

EndFrame frameAt(std::span<const Point2D> path, bool atEnd) {
    Point2D d = atEnd
        ? Point2D{path.back().x - path[path.size() - 2].x,
                  path.back().y - path[path.size() - 2].y}
        : Point2D{path[0].x - path[1].x,
                  path[0].y - path[1].y};
    float l = std::hypot(d.x, d.y);
    if (l < 1e-6f) return {{1, 0}, {0, -1}};
    Point2D u{d.x / l, d.y / l};
    return {u, {-u.y, u.x}};
}

/// Walk the path from the end, returning the point `dist` back along it.
Point2D pointBackAlongPath(std::span<const Point2D> path, float dist) {
    Point2D cur = path.back();
    for (size_t i = path.size() - 1; i > 0; --i) {
        Point2D prev = path[i - 1];
        float seg = std::hypot(cur.x - prev.x, cur.y - prev.y);
        if (seg > dist) {
            float t = dist / seg;
            return {cur.x + (prev.x - cur.x) * t,
                    cur.y + (prev.y - cur.y) * t};
        }
        dist -= seg;
        cur = prev;
    }
    return cur;
}

/// Shorten the path by `dist` at the end (B side).
std::vector<Point2D> trimPathEnd(std::span<const Point2D> path, float dist) {
    std::vector<Point2D> out(path.begin(), path.end());
    while (out.size() > 1 && dist > 0.0f) {
        Point2D& last = out.back();
        Point2D prev = out[out.size() - 2];
        float seg = std::hypot(last.x - prev.x, last.y - prev.y);
        if (seg > dist + 1e-4f) {
            float t = dist / seg;
            last = {last.x + (prev.x - last.x) * t,
                    last.y + (prev.y - last.y) * t};
            break;
        }
        dist -= seg;
        out.pop_back();
    }
    return out;
}


// ─── mpl bezier.py ports (quadratic Bézier helpers) ───────────────────────

using QuadBez = std::array<Point2D, 3>;

Point2D quadAt(const QuadBez& b, float t) {
    float u = 1.0f - t;
    return {u*u*b[0].x + 2*u*t*b[1].x + t*t*b[2].x,
            u*u*b[0].y + 2*u*t*b[1].y + t*t*b[2].y};
}

// mpl get_cos_sin
std::pair<float,float> getCosSin(float x0, float y0, float x1, float y1) {
    float d = std::hypot(x1 - x0, y1 - y0);
    if (d == 0.0f) return {0.0f, 0.0f};
    return {(x1 - x0) / d, (y1 - y0) / d};
}

// mpl get_normal_points → {left, right}
std::pair<Point2D,Point2D> getNormalPoints(float cx, float cy,
                                         float cosT, float sinT,
                                         float length) {
    if (length == 0.0f) return {{cx, cy}, {cx, cy}};
    return {{cx + length * sinT, cy - length * cosT},
            {cx - length * sinT, cy + length * cosT}};
}

// mpl find_control_points: quad bezier through c1 (t=0), mm (t=0.5), c2 (t=1)
QuadBez findControlPoints(Point2D c1, Point2D mm, Point2D c2) {
    return {c1, {0.5f * (4*mm.x - (c1.x + c2.x)),
                 0.5f * (4*mm.y - (c1.y + c2.y))}, c2};
}

// mpl make_wedged_bezier2 → {left, right} quad beziers.
std::pair<QuadBez,QuadBez> makeWedgedBezier2(const QuadBez& b, float width,
                                           float w1 = 1.0f, float wm = 0.5f,
                                           float w2 = 0.0f) {
    auto [c1, cm, c3] = std::tie(b[0], b[1], b[2]);
    auto [ct1, st1] = getCosSin(c1.x, c1.y, cm.x, cm.y);
    auto [ct2, st2] = getCosSin(cm.x, cm.y, c3.x, c3.y);
    auto [c1l, c1r] = getNormalPoints(c1.x, c1.y, ct1, st1, width * w1);
    auto [c3l, c3r] = getNormalPoints(c3.x, c3.y, ct2, st2, width * w2);
    Point2D c12{(c1.x + cm.x) * .5f, (c1.y + cm.y) * .5f};
    Point2D c23{(cm.x + c3.x) * .5f, (cm.y + c3.y) * .5f};
    Point2D c123{(c12.x + c23.x) * .5f, (c12.y + c23.y) * .5f};
    auto [ct123, st123] = getCosSin(c12.x, c12.y, c23.x, c23.y);
    auto [c123l, c123r] = getNormalPoints(c123.x, c123.y, ct123, st123,
                                          width * wm);
    return {findControlPoints(c1l, c123l, c3l),
            findControlPoints(c1r, c123r, c3r)};
}

// mpl get_parallels → {left, right} quad beziers.
std::pair<QuadBez,QuadBez> getParallels(const QuadBez& b, float width) {
    auto [c1, cm, c2] = std::tie(b[0], b[1], b[2]);
    float ct1, st1, ct2, st2;
    // check_if_parallel on (c1-cm) and (cm-c2)
    float t1 = std::atan2(c1.x - cm.x, c1.y - cm.y);
    float t2 = std::atan2(cm.x - c2.x, cm.y - c2.y);
    float dt = std::abs(t1 - t2);
    bool antiParallel = std::abs(dt - float(M_PI)) < 1e-5f;
    if (antiParallel) {
        std::tie(ct1, st1) = getCosSin(c1.x, c1.y, c2.x, c2.y);
        ct2 = ct1; st2 = st1;
    } else {
        std::tie(ct1, st1) = getCosSin(c1.x, c1.y, cm.x, cm.y);
        std::tie(ct2, st2) = getCosSin(cm.x, cm.y, c2.x, c2.y);
    }
    auto [c1l, c1r] = getNormalPoints(c1.x, c1.y, ct1, st1, width);
    auto [c2l, c2r] = getNormalPoints(c2.x, c2.y, ct2, st2, width);
    // mpl get_intersection; falls back to midpoint on near-parallel lines.
    auto intersect = [](float cx1, float cy1, float c1t, float s1t,
                        float cx2, float cy2, float c2t, float s2t,
                        Point2D fb) {
        float a = s1t, b_ = -c1t, c = s2t, d = -c2t;
        float ad_bc = a * d - b_ * c;
        if (std::abs(ad_bc) < 1e-12f) return fb;
        float r1 = s1t * cx1 - c1t * cy1;
        float r2 = s2t * cx2 - c2t * cy2;
        return Point2D{(d * r1 - b_ * r2) / ad_bc,
                       (-c * r1 + a * r2) / ad_bc};
    };
    Point2D cml = intersect(c1l.x, c1l.y, ct1, st1, c2l.x, c2l.y, ct2, st2,
                            {0.5f*(c1l.x + c2l.x), 0.5f*(c1l.y + c2l.y)});
    Point2D cmr = intersect(c1r.x, c1r.y, ct1, st1, c2r.x, c2r.y, ct2, st2,
                            {0.5f*(c1r.x + c2r.x), 0.5f*(c1r.y + c2r.y)});
    return {{c1l, cml, c2l}, {c1r, cmr, c2r}};
}

// mpl split_de_casteljau for a quad bezier.
std::pair<QuadBez,QuadBez> splitQuad(const QuadBez& b, float t) {
    Point2D a{b[0].x + (b[1].x - b[0].x) * t, b[0].y + (b[1].y - b[0].y) * t};
    Point2D c{b[1].x + (b[2].x - b[1].x) * t, b[1].y + (b[2].y - b[1].y) * t};
    Point2D m{a.x + (c.x - a.x) * t, a.y + (c.y - a.y) * t};
    return {{b[0], a, m}, {m, c, b[2]}};
}

// mpl split_bezier_intersecting_with_closedpath for a circle.
// Returns {left, right}; nullopt when both ends are on the same side.
std::optional<std::pair<QuadBez,QuadBez>>
splitQuadAtCircle(const QuadBez& b, Point2D cc, float r) {
    float r2 = r * r;
    auto inside = [&](Point2D p) {
        float dx = p.x - cc.x, dy = p.y - cc.y;
        return dx*dx + dy*dy < r2;
    };
    float t0 = 0.0f, t1 = 1.0f;
    Point2D start = quadAt(b, t0), end = quadAt(b, t1);
    bool sIn = inside(start), eIn = inside(end);
    if (sIn == eIn && (start.x != end.x || start.y != end.y))
        return std::nullopt;
    const float tol = 0.01f;
    while (std::hypot(start.x - end.x, start.y - end.y) >= tol) {
        float tm = 0.5f * (t0 + t1);
        Point2D mid = quadAt(b, tm);
        if (sIn != inside(mid)) {
            t1 = tm;
            if (end.x == mid.x && end.y == mid.y) break;
            end = mid;
        } else {
            t0 = tm;
            if (start.x == mid.x && start.y == mid.y) break;
            start = mid; sIn = inside(mid);
        }
    }
    return splitQuad(b, 0.5f * (t0 + t1));
}

// mpl _point_along_a_line: point at distance d from (x0,y0) toward (x1,y1)
Point2D pointAlongLine(Point2D p0, Point2D p1, float d) {
    float dx = p0.x - p1.x, dy = p0.y - p1.y;
    float ff = d / std::hypot(dx, dy);
    return {p0.x - ff * dx, p0.y - ff * dy};
}

// Fit a quadratic bezier to the sampled connection path (exact when the
// underlying connection is itself quadratic, e.g. mpl arc3).
QuadBez quadFit(std::span<const Point2D> path) {
    Point2D c0 = path.front(), c2 = path.back();
    Point2D mid = path[path.size() / 2];   // ≈ B(0.5)
    return {c0, {2*mid.x - 0.5f*(c0.x + c2.x),
                 2*mid.y - 0.5f*(c0.y + c2.y)}, c2};
}

// Flattened mpl arrow body built from quad-bézier control points.
std::vector<Point2D> bezierBodyOutline(const QuadBez& arrow,
                                       const ArrowStyleSpec& spec,
                                       float ms) {
    Path p;
    auto c3 = [](Path& q, const QuadBez& b) { q.curve3(b[1], b[2]); };
    if (spec.body == ArrowStyleSpec::Body::Wedge) {
        auto [bl, br] = makeWedgedBezier2(arrow, spec.tailWidth * ms / 2.0f,
                                          1.0f, spec.shrinkFactor, 0.0f);
        p.moveTo(bl[0]); c3(p, bl);
        p.lineTo(br[2]); c3(p, QuadBez{br[2], br[1], br[0]});
        p.close();
    } else if (spec.body == ArrowStyleSpec::Body::Simple) {
        float hl = spec.headLength * ms;
        auto split = splitQuadAtCircle(arrow, arrow[2], hl);
        QuadBez head;
        std::optional<QuadBez> tail;
        if (split) { tail = split->first; head = split->second; }
        else {
            // Straight-line fallback (mpl NonIntersectingPathException).
            Point2D h0 = pointAlongLine(arrow[2], arrow[1], hl);
            head = {h0, {0.5f*(h0.x + arrow[2].x), 0.5f*(h0.y + arrow[2].y)},
                    arrow[2]};
        }
        auto [hl_, hr_] = makeWedgedBezier2(head, spec.headWidth * ms / 2.0f,
                                            1.0f, 0.5f, 0.0f);
        if (tail) {
            auto [tl, tr] = getParallels(*tail, spec.tailWidth * ms / 2.0f);
            p.moveTo(tr[0]); c3(p, tr);
            p.lineTo(hr_[0]); c3(p, hr_);
            p.curve3(hl_[1], hl_[0]);
            p.lineTo(tl[2]); c3(p, QuadBez{tl[2], tl[1], tl[0]});
            p.close();
        } else {
            p.moveTo(hr_[0]); c3(p, hr_);
            p.curve3(hl_[1], hl_[0]);
            p.close();
        }
    } else {  // Fancy
        float hl = spec.headLength * ms;
        auto split = splitQuadAtCircle(arrow, arrow[2], hl);
        QuadBez head;
        if (split) head = split->second;
        else {
            Point2D h0 = pointAlongLine(arrow[2], arrow[1], hl);
            head = {h0, {0.5f*(h0.x + arrow[2].x), 0.5f*(h0.y + arrow[2].y)},
                    arrow[2]};
        }
        auto split2 = splitQuadAtCircle(arrow, arrow[2], hl * 0.8f);
        QuadBez tail = split2 ? split2->first
                              : QuadBez{arrow[0], arrow[0], arrow[0]};
        auto [hl_, hr_] = makeWedgedBezier2(head, spec.headWidth * ms / 2.0f,
                                            1.0f, 0.6f, 0.0f);
        auto [tl, tr] = makeWedgedBezier2(tail, spec.tailWidth * ms * 0.5f,
                                        1.0f, 0.6f, 0.3f);
        auto split3 = splitQuadAtCircle(arrow, arrow[0],
                                        spec.tailWidth * ms * 0.3f);
        Point2D tailStart = split3 ? split3->first[2] : arrow[0];
        p.moveTo(tailStart);
        p.lineTo(tr[0]); c3(p, tr);
        p.lineTo(hr_[0]); c3(p, hr_);
        p.curve3(hl_[1], hl_[0]);
        p.lineTo(tl[2]); c3(p, QuadBez{tl[2], tl[1], tl[0]});
        p.lineTo(tailStart);
        p.close();
    }
    auto pts = p.flatten(24);
    return pts;
}
} // namespace

ArrowGeometry buildArrowGeometry(std::span<const Point2D> path,
                                 const ArrowStyleSpec& spec,
                                 float lineWidth) {
    ArrowGeometry g;
    if (path.size() < 2) return g;
    float ms = spec.mutationSize;
    float hl = spec.headLength * ms;
    float hw = spec.headWidth * ms;

    // Named full-body styles: mpl Simple/Fancy/Wedge transmute — one
    // filled bezier outline swept along the connection path.
    if (spec.body != ArrowStyleSpec::Body::None) {
        g.fills.push_back(bezierBodyOutline(quadFit(path), spec, ms));
        return g;
    }

    // Shaft: trim back where heads attach (mpl pulls the line to the
    // head base so it doesn't poke through filled heads).
    auto shaft = std::vector<Point2D>(path.begin(), path.end());
    auto trimFor = [&](ArrowStyleSpec::End e, bool atEnd) {
        if (e == ArrowStyleSpec::End::Filled)
            shaft = atEnd ? trimPathEnd(shaft, hl * 0.5f) : shaft;
    };
    trimFor(spec.headB, true);
    if (!shaft.empty()) g.strokes.push_back(shaft);

    auto addEnd = [&](ArrowStyleSpec::End e, Point2D tip, EndFrame f,
                      float widthScale, float lengthScale) {
        // mpl pad_projected: heads overshoot the nominal tip by
        // 0.5·linewidth/sin(θ) so the projected cap covers it.
        float headDist = std::hypot(hl, hw);
        float sinT = headDist > 1e-6f ? hw / headDist : 0.0f;
        float pad = sinT > 1e-3f ? 0.5f * lineWidth / sinT : 0.0f;
        Point2D apex{tip.x + f.u.x * pad, tip.y + f.u.y * pad};
        switch (e) {
        case ArrowStyleSpec::End::Open:
            // mpl _Curve head: half-width = head_width·ms.
            g.strokes.push_back({{tip.x - f.u.x * hl + f.n.x * hw,
                                  tip.y - f.u.y * hl + f.n.y * hw},
                                 apex});
            g.strokes.push_back({{tip.x - f.u.x * hl - f.n.x * hw,
                                  tip.y - f.u.y * hl - f.n.y * hw},
                                 apex});
            break;
        case ArrowStyleSpec::End::Filled:
            g.fills.push_back({apex,
                {tip.x - f.u.x * hl + f.n.x * hw,
                 tip.y - f.u.y * hl + f.n.y * hw},
                {tip.x - f.u.x * hl - f.n.x * hw,
                 tip.y - f.u.y * hl - f.n.y * hw}});
            break;
        case ArrowStyleSpec::End::Bracket:
        case ArrowStyleSpec::End::Bar: {
            // mpl _get_bracket: stroked "[" — crossbar ±width·scale at
            // the tip plus stubs length·scale back along the path.
            float w = widthScale * ms;
            float l = lengthScale * ms;
            Point2D p1{tip.x + f.n.x * w, tip.y + f.n.y * w};
            Point2D p2{tip.x - f.n.x * w, tip.y - f.n.y * w};
            g.strokes.push_back({
                {p1.x - f.u.x * l, p1.y - f.u.y * l}, p1, p2,
                {p2.x - f.u.x * l, p2.y - f.u.y * l}});
            break;
        }
        case ArrowStyleSpec::End::None: break;
        }
    };
    if (spec.headA != ArrowStyleSpec::End::None)
        addEnd(spec.headA, path.front(), frameAt(path, false),
               spec.widthA, spec.lengthA);
    if (spec.headB != ArrowStyleSpec::End::None)
        addEnd(spec.headB, path.back(), frameAt(path, true),
               spec.widthB, spec.lengthB);
    return g;
}

} // namespace volcano::plot

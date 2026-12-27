// volcano/plot/Collections.cpp — patch primitives + collection rendering
#include "volcano/plot/Collections.hpp"
#include "volcano/plot/Axes.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "volcano/render/primitives/SpineRenderer.hpp"
#include "volcano/render/primitives/InstancedPathRenderer.hpp"
#include "volcano/backend/Backend.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace volcano::plot {

// ═══ patch primitives ═════════════════════════════════════════════════════

// ─── mpl BoxStyle ─────────────────────────────────────────────────────────

namespace {

std::string trimStr(std::string s) {
    auto ws = [](char c) { return c == ' ' || c == '\t'; };
    while (!s.empty() && ws(s.front())) s.erase(s.begin());
    while (!s.empty() && ws(s.back())) s.pop_back();
    return s;
}

// mpl Sawtooth._get_sawtooth_vertices: interleaved tooth/edge vertices.
std::vector<Point2D> sawtoothVertices(float x0, float y0, float w, float h,
                                      const BoxStyleSpec& s) {
    float pad = s.mutationSize * s.pad;
    float ts = s.toothSize >= 0.0f ? s.toothSize * s.mutationSize
                                   : s.pad * 0.5f * s.mutationSize;
    float hsz = ts / 2;
    float width = w + 2 * pad - ts;
    float height = h + 2 * pad - ts;
    if (ts <= 1e-9f || width <= ts || height <= ts)
        return {{x0, y0}, {x0 + w, y0}, {x0 + w, y0 + h}, {x0, y0 + h}};

    int dsx_n = int(std::lround((width - ts) / (ts * 2))) * 2;
    int dsy_n = int(std::lround((height - ts) / (ts * 2))) * 2;

    float ax0 = x0 - pad + hsz, ay0 = y0 - pad + hsz;
    float ax1 = ax0 + width, ay1 = ay0 + height;

    auto linspace = [](float a, float b, int n) {
        std::vector<float> out;
        for (int i = 0; i < n; ++i)
            out.push_back(a + (b - a) * (n > 1 ? float(i) / (n - 1) : 0.0f));
        return out;
    };
    // xs pattern per mpl:
    //  bottom: x0, linspace(x0+hsz, x1-hsz, 2dsx_n+1)
    //  right:  [x1, x1+hsz, x1, x1-hsz]*dsy_n, first 2dsy_n+2
    //  top:    x1, linspace(x1-hsz, x0+hsz, 2dsx_n+1)
    //  left:   [x0, x0-hsz, x0, x0+hsz]*dsy_n, first 2dsy_n+2
    auto toothRun = [](float a, float b, float c, float d, int n, int take) {
        std::vector<float> out;
        float pat[4] = {a, b, c, d};
        for (int i = 0; i < take; ++i) out.push_back(pat[i % 4]);
        (void)n;
        return out;
    };
    std::vector<float> xs, ys;
    xs.push_back(ax0);
    for (float v : linspace(ax0 + hsz, ax1 - hsz, 2 * dsx_n + 1)) xs.push_back(v);
    for (float v : toothRun(ax1, ax1 + hsz, ax1, ax1 - hsz, dsy_n, 2 * dsy_n + 2))
        xs.push_back(v);
    xs.push_back(ax1);
    for (float v : linspace(ax1 - hsz, ax0 + hsz, 2 * dsx_n + 1)) xs.push_back(v);
    for (float v : toothRun(ax0, ax0 - hsz, ax0, ax0 + hsz, dsy_n, 2 * dsy_n + 2))
        xs.push_back(v);

    for (float v : toothRun(ay0, ay0 - hsz, ay0, ay0 + hsz, dsx_n, 2 * dsx_n + 2))
        ys.push_back(v);
    ys.push_back(ay0);
    for (float v : linspace(ay0 + hsz, ay1 - hsz, 2 * dsy_n + 1)) ys.push_back(v);
    for (float v : toothRun(ay1, ay1 + hsz, ay1, ay1 - hsz, dsx_n, 2 * dsx_n + 2))
        ys.push_back(v);
    ys.push_back(ay1);
    for (float v : linspace(ay1 - hsz, ay0 + hsz, 2 * dsy_n + 1)) ys.push_back(v);

    std::vector<Point2D> out;
    for (size_t i = 0; i < xs.size(); ++i) out.push_back({xs[i], ys[i]});
    return out;
}

} // namespace

std::optional<BoxStyleSpec> parseBoxStyle(std::string_view sv) {
    std::string s{sv};
    std::vector<std::string> parts;
    size_t pos = 0;
    while (true) {
        size_t c = s.find(',', pos);
        parts.push_back(trimStr(s.substr(pos, c == std::string::npos
                                              ? c : c - pos)));
        if (c == std::string::npos) break;
        pos = c + 1;
    }
    if (parts.empty() || parts[0].empty()) return std::nullopt;
    std::string name = parts[0];
    std::ranges::transform(name, name.begin(),
                           [](char c) { return char(std::tolower(c)); });
    BoxStyleSpec spec;
    using K = BoxStyleSpec::Kind;
    static const std::pair<const char*, K> kinds[] = {
        {"square", K::Square}, {"circle", K::Circle}, {"ellipse", K::Ellipse},
        {"round", K::Round}, {"round4", K::Round4},
        {"sawtooth", K::Sawtooth}, {"roundtooth", K::Roundtooth},
        {"larrow", K::LArrow}, {"rarrow", K::RArrow}, {"darrow", K::DArrow}};
    bool found = false;
    for (auto& [n, k] : kinds)
        if (name == n) { spec.kind = k; found = true; break; }
    if (!found) return std::nullopt;
    for (size_t i = 1; i < parts.size(); ++i) {
        auto eq = parts[i].find('=');
        if (eq == std::string::npos) continue;
        std::string key = trimStr(parts[i].substr(0, eq));
        std::string val = trimStr(parts[i].substr(eq + 1));
        float f = 0.0f;
        try { f = std::stof(val); } catch (...) { continue; }
        if (key == "pad") spec.pad = f;
        else if (key == "rounding_size") spec.roundingSize = f;
        else if (key == "tooth_size") spec.toothSize = f;
        else if (key == "mutation_scale") spec.mutationSize = f;
    }
    return spec;
}

Path boxStylePath(float x0, float y0, float w, float h,
                  const BoxStyleSpec& spec) {
    using K = BoxStyleSpec::Kind;
    float ms = spec.mutationSize;
    float pad = ms * spec.pad;
    float x1 = x0 + w, y1 = y0 + h;
    Path p;
    switch (spec.kind) {
    case K::Square: {
        // mpl: pad the rect on all sides.
        float ax0 = x0 - pad, ay0 = y0 - pad;
        float ax1 = x1 + pad, ay1 = y1 + pad;
        p.moveTo({ax0, ay0});
        p.lineTo({ax1, ay0}); p.lineTo({ax1, ay1}); p.lineTo({ax0, ay1});
        p.close();
        return p;
    }
    case K::Circle: {
        float width = w + 2 * pad, height = h + 2 * pad;
        float ax0 = x0 - pad, ay0 = y0 - pad;
        float r = std::max(width, height) / 2;
        return Path::ellipse({ax0 + width / 2, ay0 + height / 2}, r, r);
    }
    case K::Ellipse: {
        float width = w + 2 * pad, height = h + 2 * pad;
        float ax0 = x0 - pad, ay0 = y0 - pad;
        return Path::ellipse({ax0 + width / 2, ay0 + height / 2},
                             width / std::sqrt(2.0f), height / std::sqrt(2.0f));
    }
    case K::LArrow:
    case K::RArrow:
    case K::DArrow: {
        float height = h + 2 * pad;
        // LArrow/RArrow pad width by 2*pad; DArrow pads x via the arrows.
        float width = spec.kind == K::DArrow ? w : w + 2 * pad;
        float ax0 = x0 - pad, ay0 = y0 - pad;
        float ax1 = spec.kind == K::DArrow ? x1 : ax0 + width;
        float ay1 = ay0 + height;
        float dx = (ay1 - ay0) / 2;
        float dxx = dx / 2;
        ax0 += pad / 1.4f;  // adjust by ~sqrt(2)
        if (spec.kind == K::DArrow) {
            p.moveTo({ax0 + dxx, ay0});
            p.lineTo({ax1, ay0});
            p.lineTo({ax1, ay0 - dxx}); p.lineTo({ax1 + dx + dxx, ay0 + dx});
            p.lineTo({ax1, ay1 + dxx});
            p.lineTo({ax1, ay1});
            p.lineTo({ax0 + dxx, ay1});
            p.lineTo({ax0 + dxx, ay1 + dxx}); p.lineTo({ax0 - dx, ay0 + dx});
            p.lineTo({ax0 + dxx, ay0 - dxx});
            p.close();
        } else {
            // LArrow; RArrow mirrors x about the rect centre.
            auto mk = [&](bool mirror) {
                Path q;
                auto pt = [&](float px, float py) {
                    return mirror ? Point2D{2 * x0 + w - px, py}
                                  : Point2D{px, py};
                };
                q.moveTo(pt(ax0 + dxx, ay0));
                q.lineTo(pt(ax1, ay0)); q.lineTo(pt(ax1, ay1));
                q.lineTo(pt(ax0 + dxx, ay1));
                q.lineTo(pt(ax0 + dxx, ay1 + dxx));
                q.lineTo(pt(ax0 - dx, ay0 + dx));
                q.lineTo(pt(ax0 + dxx, ay0 - dxx));
                q.close();
                return q;
            };
            return mk(spec.kind == K::RArrow);
        }
        return p;
    }
    case K::Round: {
        float dr = spec.roundingSize >= 0.0f ? ms * spec.roundingSize : pad;
        float ax0 = x0 - pad, ay0 = y0 - pad;
        float ax1 = x1 + pad, ay1 = y1 + pad;
        // mpl: quadratic-bezier corners.
        p.moveTo({ax0 + dr, ay0});
        p.lineTo({ax1 - dr, ay0});
        p.curve3({ax1, ay0}, {ax1, ay0 + dr});
        p.lineTo({ax1, ay1 - dr});
        p.curve3({ax1, ay1}, {ax1 - dr, ay1});
        p.lineTo({ax0 + dr, ay1});
        p.curve3({ax0, ay1}, {ax0, ay1 - dr});
        p.lineTo({ax0, ay0 + dr});
        p.curve3({ax0, ay0}, {ax0 + dr, ay0});
        p.close();
        return p;
    }
    case K::Round4: {
        float dr = spec.roundingSize >= 0.0f ? ms * spec.roundingSize
                                             : pad / 2.0f;
        float ax0 = x0 - pad + dr, ay0 = y0 - pad + dr;
        float ax1 = x1 + pad - dr, ay1 = y1 + pad - dr;
        p.moveTo({ax0, ay0});
        p.curve4({ax0 + dr, ay0 - dr}, {ax1 - dr, ay0 - dr}, {ax1, ay0});
        p.curve4({ax1 + dr, ay0 + dr}, {ax1 + dr, ay1 - dr}, {ax1, ay1});
        p.curve4({ax1 - dr, ay1 + dr}, {ax0 + dr, ay1 + dr}, {ax0, ay1});
        p.curve4({ax0 - dr, ay1 - dr}, {ax0 - dr, ay0 + dr}, {ax0, ay0});
        p.close();
        return p;
    }
    case K::Sawtooth: {
        auto vs = sawtoothVertices(x0, y0, w, h, spec);
        if (!vs.empty()) {
            p.moveTo(vs[0]);
            for (size_t i = 1; i < vs.size(); ++i) p.lineTo(vs[i]);
            p.close();
        }
        return p;
    }
    case K::Roundtooth: {
        auto vs = sawtoothVertices(x0, y0, w, h, spec);
        if (vs.empty()) return p;
        vs.push_back(vs.front());  // mpl appends the first vertex
        p.moveTo(vs[0]);
        for (size_t i = 1; i + 1 < vs.size(); i += 2)
            p.curve3(vs[i], vs[i + 1]);
        p.close();
        return p;
    }
    }
    return p;
}

namespace patch {

Patch Rectangle(float x, float y, float w, float h) {
    return {Path::rectangle(x, y, w, h), {}};
}

Patch Circle(Point2D c, float r) {
    return {Path::ellipse(c, r, r), {}};
}

Patch Ellipse(Point2D c, float w, float h, float angleDeg) {
    return {Path::ellipse(c, w * 0.5f, h * 0.5f, angleDeg), {}};
}

Patch Polygon(std::vector<Point2D> pts, bool closed) {
    Path p;
    for (size_t i = 0; i < pts.size(); ++i)
        i == 0 ? p.moveTo(pts[i]) : p.lineTo(pts[i]);
    if (closed) p.close();
    return {p, {}};
}

Patch Wedge(Point2D c, float r, float t1, float t2) {
    auto p = Path::unitWedge(t1, t2);
    Patch out{Path{}, {}};
    // scale+translate the unit wedge into data coords
    for (auto& v : p.vertices) v = {c.x + v.x * r, c.y + v.y * r};
    out.path = std::move(p);
    return out;
}

Patch FancyBboxPatch(float x, float y, float w, float h, float pad) {
    // Rounded rect: 4 straight sides + 4 quarter-circle corners (Curve4
    // approximation with kappa = 0.5523).
    const float k = 0.5523f;
    float r = std::min({pad, w * 0.5f, h * 0.5f});
    Path p;
    p.moveTo({x + r, y});
    p.lineTo({x + w - r, y});
    p.curve4({x + w - r + k * r, y}, {x + w, y + r - k * r}, {x + w, y + r});
    p.lineTo({x + w, y + h - r});
    p.curve4({x + w, y + h - r + k * r}, {x + w - r + k * r, y + h},
             {x + w - r, y + h});
    p.lineTo({x + r, y + h});
    p.curve4({x + r - k * r, y + h}, {x, y + h - r + k * r},
             {x, y + h - r});
    p.lineTo({x, y + r});
    p.curve4({x, y + r - k * r}, {x + r - k * r, y}, {x + r, y});
    p.close();
    return {p, {}};
}

Patch FancyBboxPatch(float x, float y, float w, float h,
                     const BoxStyleSpec& spec) {
    return {boxStylePath(x, y, w, h, spec), {}};
}

Patch FancyArrowPatch(Point2D a, Point2D b, float headW, float headL) {
    Point2D d{b.x - a.x, b.y - a.y};
    float len = std::hypot(d.x, d.y);
    if (len < 1e-9f) return {Path{}, {}};
    d = {d.x / len, d.y / len};
    Point2D n{-d.y, d.x};
    float hl = std::min(headL, len);
    Point2D neck{b.x - d.x * hl, b.y - d.y * hl};
    Path p;
    p.moveTo(a);
    p.lineTo(neck);
    p.lineTo({neck.x + n.x * headW * 0.5f, neck.y + n.y * headW * 0.5f});
    p.lineTo(b);
    p.lineTo({neck.x - n.x * headW * 0.5f, neck.y - n.y * headW * 0.5f});
    p.lineTo(neck);
    p.close();
    return {p, {}};
}

Patch PathPatch(Path path) { return {std::move(path), {}}; }

} // namespace patch

} // namespace volcano::plot

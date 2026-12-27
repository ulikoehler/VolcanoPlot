// volcano/plot/PathShapes.cpp — Path unit shape builders
#include "volcano/plot/Path.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace volcano::plot {

namespace {

constexpr float kPi = 3.14159265358979323846f;

} // namespace

// ─── unit shapes ──────────────────────────────────────────────────────────

Path Path::unitCircle() {
    Path p;
    for (int i = 0; i < 64; ++i) {
        float a = kPi * 2.0f * float(i) / 64.0f;
        i == 0 ? p.moveTo({std::cos(a), std::sin(a)})
               : p.lineTo({std::cos(a), std::sin(a)});
    }
    p.close();
    return p;
}

Path Path::unitRectangle() {
    return rectangle(-0.5f, -0.5f, 1.0f, 1.0f);
}

Path Path::unitRegularPolygon(int n) {
    Path p;
    for (int i = 0; i < n; ++i) {
        float a = kPi * 2.0f * float(i) / float(n);
        i == 0 ? p.moveTo({std::cos(a), std::sin(a)})
               : p.lineTo({std::cos(a), std::sin(a)});
    }
    p.close();
    return p;
}

Path Path::unitStar(int n) {
    Path p;
    const float inner = 0.381966f; // mpl golden-ratio inner radius
    for (int i = 0; i < 2 * n; ++i) {
        float r = (i % 2 == 0) ? 1.0f : inner;
        float a = kPi * float(i) / float(n);
        i == 0 ? p.moveTo({r * std::cos(a), r * std::sin(a)})
               : p.lineTo({r * std::cos(a), r * std::sin(a)});
    }
    p.close();
    return p;
}

Path Path::unitAsterisk(int n) {
    Path p;
    for (int i = 0; i < n; ++i) {
        float a = kPi * float(i) / float(n);
        Point2D d{std::cos(a), std::sin(a)};
        p.moveTo({-d.x, -d.y});
        p.lineTo({d.x, d.y});
    }
    return p;
}

Path Path::unitWedge(float t1, float t2, float innerR) {
    Path p;
    int steps = 32;
    for (int i = 0; i <= steps; ++i) {
        float a = (t1 + (t2 - t1) * float(i) / steps) * kPi / 180.0f;
        i == 0 ? p.moveTo({std::cos(a), std::sin(a)})
               : p.lineTo({std::cos(a), std::sin(a)});
    }
    if (innerR > 0.0f) {
        for (int i = steps; i >= 0; --i) {
            float a = (t1 + (t2 - t1) * float(i) / steps) * kPi / 180.0f;
            p.lineTo({innerR * std::cos(a), innerR * std::sin(a)});
        }
    } else {
        p.lineTo({0, 0});
    }
    p.close();
    return p;
}

Path Path::rectangle(float x, float y, float w, float h) {
    Path p;
    p.moveTo({x, y});
    p.lineTo({x + w, y});
    p.lineTo({x + w, y + h});
    p.lineTo({x, y + h});
    p.close();
    return p;
}

Path Path::ellipse(Point2D c, float rx, float ry, float angleDeg) {
    Path p;
    float ca = std::cos(angleDeg * kPi / 180.0f);
    float sa = std::sin(angleDeg * kPi / 180.0f);
    for (int i = 0; i < 64; ++i) {
        float a = kPi * 2.0f * float(i) / 64.0f;
        float ex = rx * std::cos(a), ey = ry * std::sin(a);
        Point2D v{c.x + ex * ca - ey * sa, c.y + ex * sa + ey * ca};
        i == 0 ? p.moveTo(v) : p.lineTo(v);
    }
    p.close();
    return p;
}

} // namespace volcano::plot

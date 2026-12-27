// Helper module: 15_hatch_layout
#pragma once
#include "14_paths_hatch.hpp"
namespace vpbind {
inline MplMarkerSpec mplMarkerSpec(const PyMarkerStyle& ms) {
    using plot::Affine2D;
    using PC = plot::Path::Code;
    auto A = [](float sx, float sy = 0.0f) {
        return sy == 0.0f ? Affine2D::scale(sx)
                          : Affine2D::scale(sx, sy);
    };
    MplMarkerSpec s;
    const bool hf = markerHalfFill(ms);
    if (ms.customPath) {
        // mpl _set_custom_marker: scale(0.5/rescale), rescale =
        // max|vertices|.
        float mx = 0.0f;
        for (auto v : ms.customPath->vertices)
            mx = std::max({mx, std::abs(v.x), std::abs(v.y)});
        s.transform = A(mx > 0.0f ? 0.5f / mx : 0.5f);
        s.path = *ms.customPath;
        return s;
    }
    switch (ms.style) {
    case plot::MarkerStyle::Circle:
        s.transform = A(0.5f);
        s.snap = std::numeric_limits<double>::infinity();
        if (!hf) { s.path = mplCirclePath(false); break; }
        s.path = mplCirclePath(true); s.altPath = s.path;
        s.transform = Affine2D::rotateDeg(
            ms.fill == plot::MarkerFill::Right ? 0.0f :
            ms.fill == plot::MarkerFill::Top ? 90.0f :
            ms.fill == plot::MarkerFill::Left ? 180.0f : 270.0f)
            .concat(s.transform);
        s.altTransform = Affine2D::rotateDeg(180.0f).concat(s.transform);
        break;
    case plot::MarkerStyle::Point:
        s.transform = A(0.25f);
        s.snap = std::numeric_limits<double>::infinity();
        if (!hf) { s.path = mplCirclePath(false); break; }
        s.path = mplCirclePath(true); s.altPath = s.path;
        s.transform = Affine2D::rotateDeg(
            ms.fill == plot::MarkerFill::Right ? 0.0f :
            ms.fill == plot::MarkerFill::Top ? 90.0f :
            ms.fill == plot::MarkerFill::Left ? 180.0f : 270.0f)
            .concat(s.transform);
        s.altTransform = Affine2D::rotateDeg(180.0f).concat(s.transform);
        break;
    case plot::MarkerStyle::Pixel:
        // mpl _set_pixel: unit rect, offset -0.49999 for snap rounding.
        s.transform = Affine2D::translate(-0.49999f, -0.49999f);
        s.path = mplClosed({{0,0},{1,0},{1,1},{0,1}});
        break;
    case plot::MarkerStyle::Square:
        s.transform = Affine2D::translate(-0.5f, -0.5f);
        s.snap = 2.0; s.join = "miter";
        if (!hf) {
            s.path = mplClosed({{0,0},{1,0},{1,1},{0,1}});
            break;
        }
        s.path = mplClosed({{0,0},{1,0},{1,0.5f},{0,0.5f}});
        s.altPath = mplClosed({{0,0.5f},{1,0.5f},{1,1},{0,1}});
        s.transform = Affine2D::rotateDeg(
            ms.fill == plot::MarkerFill::Bottom ? 0.0f :
            ms.fill == plot::MarkerFill::Right ? 90.0f :
            ms.fill == plot::MarkerFill::Top ? 180.0f : 270.0f)
            .concat(s.transform);
        s.altTransform = s.transform;
        break;
    case plot::MarkerStyle::Diamond:
    case plot::MarkerStyle::ThinDiamond: {
        s.transform = Affine2D::rotateDeg(45.0f)
            .concat(Affine2D::translate(-0.5f, -0.5f));
        s.snap = 5.0; s.join = "miter";
        if (!hf) {
            s.path = mplClosed({{0,0},{1,0},{1,1},{0,1}});
        } else {
            s.path = mplClosed({{0,0},{1,0},{1,1}});
            s.altPath = mplClosed({{0,0},{0,1},{1,1}});
            s.transform = Affine2D::rotateDeg(
                ms.fill == plot::MarkerFill::Right ? 0.0f :
                ms.fill == plot::MarkerFill::Top ? 90.0f :
                ms.fill == plot::MarkerFill::Left ? 180.0f : 270.0f)
                .concat(s.transform);
            s.altTransform = s.transform;
        }
        if (ms.style == plot::MarkerStyle::ThinDiamond)
            s.transform = A(0.6f, 1.0f).concat(s.transform);
        break;
    }
    case plot::MarkerStyle::Triangle:
    case plot::MarkerStyle::TriDown:
    case plot::MarkerStyle::TriLeft:
    case plot::MarkerStyle::TriRight: {
        // mpl _set_triangle(rot, skip).
        float rot = 0.0f; int skip = 0;
        if (ms.style == plot::MarkerStyle::TriDown) { rot = 180; skip = 2; }
        else if (ms.style == plot::MarkerStyle::TriLeft) { rot = 90; skip = 3; }
        else if (ms.style == plot::MarkerStyle::TriRight) { rot = 270; skip = 1; }
        s.transform = Affine2D::rotateDeg(rot).concat(A(0.5f));
        s.snap = 5.0; s.join = "miter";
        if (!hf) {
            s.path = mplClosed({{0,1},{-1,-1},{1,-1}});
            break;
        }
        plot::Path qu[4] = {
            mplClosed({{0,1},{-0.6f,-0.2f},{0.6f,-0.2f}}),   // up
            mplClosed({{0,1},{0,-1},{-1,-1}}),              // left
            mplClosed({{-0.6f,-0.2f},{0.6f,-0.2f},{1,-1},{-1,-1}}),  // down
            mplClosed({{0,1},{0,-1},{1,-1}}),               // right
        };
        int idx = ms.fill == plot::MarkerFill::Top ? 0 :
                  ms.fill == plot::MarkerFill::Left ? 1 :
                  ms.fill == plot::MarkerFill::Bottom ? 2 : 3;
        s.path = qu[(idx + skip) % 4];
        s.altPath = qu[((idx + 2) % 4 + skip) % 4];
        s.altTransform = s.transform;
        break;
    }
    case plot::MarkerStyle::Tri1:
    case plot::MarkerStyle::Tri2:
    case plot::MarkerStyle::Tri3:
    case plot::MarkerStyle::Tri4: {
        float rot = ms.style == plot::MarkerStyle::Tri1 ? 0.0f :
                    ms.style == plot::MarkerStyle::Tri2 ? 180.0f :
                    ms.style == plot::MarkerStyle::Tri3 ? 270.0f : 90.0f;
        s.transform = Affine2D::rotateDeg(rot).concat(A(0.5f));
        s.snap = 5.0; s.filled = false;
        s.path = mplPath({{0,0},{0,-1},{0,0},{0.8f,0.5f},{0,0},{-0.8f,0.5f}},
                         {PC::MoveTo, PC::LineTo, PC::MoveTo, PC::LineTo,
                          PC::MoveTo, PC::LineTo});
        break;
    }
    case plot::MarkerStyle::Plus:
        s.transform = A(0.5f); s.snap = 1.0; s.filled = false;
        s.path = mplPath({{-1,0},{1,0},{0,-1},{0,1}},
                         {PC::MoveTo, PC::LineTo, PC::MoveTo, PC::LineTo});
        break;
    case plot::MarkerStyle::X:
        s.transform = A(0.5f); s.snap = 3.0; s.filled = false;
        s.path = mplPath({{-1,-1},{1,1},{-1,1},{1,-1}},
                         {PC::MoveTo, PC::LineTo, PC::MoveTo, PC::LineTo});
        break;
    case plot::MarkerStyle::VLine:
        s.transform = A(0.5f); s.snap = 1.0; s.filled = false;
        s.path = mplPath({{0,-1},{0,1}}, {PC::MoveTo, PC::LineTo});
        break;
    case plot::MarkerStyle::HLine:
        s.transform = Affine2D::rotateDeg(90.0f).concat(A(0.5f));
        s.snap = 1.0; s.filled = false;
        s.path = mplPath({{0,-1},{0,1}}, {PC::MoveTo, PC::LineTo});
        break;
    case plot::MarkerStyle::PlusFilled:
    case plot::MarkerStyle::XFilled: {
        s.snap = 5.0; s.join = "miter";
        bool plus = ms.style == plot::MarkerStyle::PlusFilled;
        const float k = plus ? 1.0f / 6.0f : 1.0f / 4.0f;
        std::vector<plot::Point2D> full = plus
            ? std::vector<plot::Point2D>{
                {-1,-3},{1,-3},{1,-1},{3,-1},{3,1},{1,1},
                {1,3},{-1,3},{-1,1},{-3,1},{-3,-1},{-1,-1}}
            : std::vector<plot::Point2D>{
                {-1,-2},{0,-1},{1,-2},{2,-1},{1,0},{2,1},
                {1,2},{0,1},{-1,2},{-2,1},{-1,0},{-2,-1}};
        for (auto& v : full) { v.x *= k; v.y *= k; }
        if (!hf) { s.path = mplClosed(std::move(full)); break; }
        std::vector<plot::Point2D> top = plus
            ? std::vector<plot::Point2D>{
                {3,0},{3,1},{1,1},{1,3},{-1,3},{-1,1},{-3,1},{-3,0}}
            : std::vector<plot::Point2D>{
                {1,0},{2,1},{1,2},{0,1},{-1,2},{-2,1},{-1,0}};
        for (auto& v : top) { v.x *= k; v.y *= k; }
        s.path = mplClosed(std::move(top)); s.altPath = s.path;
        s.transform = Affine2D::rotateDeg(
            ms.fill == plot::MarkerFill::Top ? 0.0f :
            ms.fill == plot::MarkerFill::Left ? 90.0f :
            ms.fill == plot::MarkerFill::Bottom ? 180.0f : 270.0f);
        s.altTransform = Affine2D::rotateDeg(180.0f).concat(s.transform);
        break;
    }
    case plot::MarkerStyle::Star: {
        s.transform = A(0.5f); s.snap = 5.0; s.join = "bevel";
        auto p = mplStar(5, 0.381966f);
        if (!hf) { s.path = p; break; }
        auto& v = p.vertices;
        auto sub = [&](std::initializer_list<int> ix) {
            plot::Path q;
            bool first = true;
            for (int i : ix) {
                if (first) { q.moveTo(v[i]); first = false; }
                else q.lineTo(v[i]);
            }
            return q;
        };
        plot::Path top = sub({0,1,2,3,7,8,9,0});
        plot::Path bottom = sub({3,4,5,6,7,3});
        plot::Path left = sub({0,1,2,3,4,5,0});
        plot::Path right = sub({0,5,6,7,8,9,0});
        switch (ms.fill) {
        case plot::MarkerFill::Top:
            s.path = top; s.altPath = bottom; break;
        case plot::MarkerFill::Bottom:
            s.path = bottom; s.altPath = top; break;
        case plot::MarkerFill::Left:
            s.path = left; s.altPath = right; break;
        default:
            s.path = right; s.altPath = left; break;
        }
        s.altTransform = s.transform;
        break;
    }
    case plot::MarkerStyle::Pentagon: {
        s.transform = A(0.5f); s.snap = 5.0; s.join = "miter";
        auto p = mplPoly(5);
        if (!hf) { s.path = p; break; }
        auto& v = p.vertices;
        float y = (1.0f + std::sqrt(5.0f)) / 4.0f;
        auto sub = [&](std::vector<plot::Point2D> vv) {
            return mplPath(std::move(vv), {});
        };
        plot::Path top = sub({v[0], v[1], v[4], v[0]});
        plot::Path bottom = sub({v[1], v[2], v[3], v[4], v[1]});
        plot::Path left = sub({v[0], v[1], v[2], {0,-y}, v[0]});
        plot::Path right = sub({v[0], v[4], v[3], {0,-y}, v[0]});
        switch (ms.fill) {
        case plot::MarkerFill::Top:
            s.path = top; s.altPath = bottom; break;
        case plot::MarkerFill::Bottom:
            s.path = bottom; s.altPath = top; break;
        case plot::MarkerFill::Left:
            s.path = left; s.altPath = right; break;
        default:
            s.path = right; s.altPath = left; break;
        }
        s.altTransform = s.transform;
        break;
    }
    case plot::MarkerStyle::Hexagon1:
    case plot::MarkerStyle::Hexagon2: {
        s.transform = A(0.5f); s.join = "miter";  // snap stays None
        auto p = mplPoly(6);
        if (ms.style == plot::MarkerStyle::Hexagon2)
            s.transform = Affine2D::rotateDeg(30.0f).concat(s.transform);
        if (!hf) { s.path = p; break; }
        auto& v = p.vertices;
        plot::Path top, bottom, left, right;
        if (ms.style == plot::MarkerStyle::Hexagon1) {
            float x = std::abs(std::cos(5.0f * 3.141592653589793f / 6.0f));
            top = mplPath({{-x,0}, v[1], v[0], v[5], {x,0}}, {});
            bottom = mplPath({{-x,0}, v[2], v[3], v[4], {x,0}}, {});
            left = mplPath({v[0], v[1], v[2], v[3]}, {});
            right = mplPath({v[0], v[5], v[4], v[3]}, {});
        } else {
            float x = std::sqrt(3.0f) / 4.0f, y = 0.75f;
            top = mplPath({v[1], v[0], v[5], v[4], v[1]}, {});
            bottom = mplPath({v[1], v[2], v[3], v[4]}, {});
            left = mplPath({{x,y}, v[0], v[1], v[2], {-x,-y}, {x,y}}, {});
            right = mplPath({{x,y}, v[5], v[4], v[3], {-x,-y}}, {});
        }
        switch (ms.fill) {
        case plot::MarkerFill::Top:
            s.path = top; s.altPath = bottom; break;
        case plot::MarkerFill::Bottom:
            s.path = bottom; s.altPath = top; break;
        case plot::MarkerFill::Left:
            s.path = left; s.altPath = right; break;
        default:
            s.path = right; s.altPath = left; break;
        }
        s.altTransform = s.transform;
        break;
    }
    case plot::MarkerStyle::Octagon: {
        s.transform = A(0.5f); s.snap = 5.0; s.join = "miter";
        if (!hf) {
            s.transform = Affine2D::rotateDeg(22.5f).concat(s.transform);
            s.path = mplPoly(8);
            break;
        }
        float x = 1.4142135623730951f / 4.0f;
        s.path = mplClosed(
            {{0,-1},{0,1},{-x,1},{-1,x},{-1,-x},{-x,-1}});
        s.altPath = s.path;
        s.transform = Affine2D::rotateDeg(
            ms.fill == plot::MarkerFill::Left ? 0.0f :
            ms.fill == plot::MarkerFill::Bottom ? 90.0f :
            ms.fill == plot::MarkerFill::Right ? 180.0f : 270.0f)
            .concat(s.transform);
        s.altTransform = Affine2D::rotateDeg(180.0f).concat(s.transform);
        break;
    }
    case plot::MarkerStyle::TickLeft:
        s.transform = A(-1.0f, 1.0f); s.snap = 1.0; s.filled = false;
        s.path = mplPath({{0,0},{1,0}}, {PC::MoveTo, PC::LineTo});
        break;
    case plot::MarkerStyle::TickRight:
        s.transform = A(1.0f, 1.0f); s.snap = 1.0; s.filled = false;
        s.path = mplPath({{0,0},{1,0}}, {PC::MoveTo, PC::LineTo});
        break;
    case plot::MarkerStyle::TickUp:
        s.transform = A(1.0f, 1.0f); s.snap = 1.0; s.filled = false;
        s.path = mplPath({{0,0},{0,1}}, {PC::MoveTo, PC::LineTo});
        break;
    case plot::MarkerStyle::TickDown:
        s.transform = A(1.0f, -1.0f); s.snap = 1.0; s.filled = false;
        s.path = mplPath({{0,0},{0,1}}, {PC::MoveTo, PC::LineTo});
        break;
    case plot::MarkerStyle::CaretLeft:
    case plot::MarkerStyle::CaretRight:
    case plot::MarkerStyle::CaretUp:
    case plot::MarkerStyle::CaretDown: {
        float rot = ms.style == plot::MarkerStyle::CaretDown ? 0.0f :
                    ms.style == plot::MarkerStyle::CaretUp ? 180.0f :
                    ms.style == plot::MarkerStyle::CaretLeft ? 270.0f : 90.0f;
        s.transform = Affine2D::rotateDeg(rot).concat(A(0.5f));
        s.snap = 3.0; s.join = "miter"; s.filled = false;
        s.path = mplPath({{-1,1.5f},{0,0},{1,1.5f}},
                         {PC::MoveTo, PC::LineTo, PC::LineTo});
        break;
    }
    case plot::MarkerStyle::CaretLeftBase:
    case plot::MarkerStyle::CaretRightBase:
    case plot::MarkerStyle::CaretUpBase:
    case plot::MarkerStyle::CaretDownBase: {
        float rot = ms.style == plot::MarkerStyle::CaretDownBase ? 0.0f :
                    ms.style == plot::MarkerStyle::CaretUpBase ? 180.0f :
                    ms.style == plot::MarkerStyle::CaretLeftBase ? 270.0f
                                                                 : 90.0f;
        s.transform = Affine2D::rotateDeg(rot).concat(A(0.5f));
        s.snap = 3.0; s.join = "miter"; s.filled = false;
        s.path = mplPath({{-1,0},{0,-1.5f},{1,0}},
                         {PC::MoveTo, PC::LineTo, PC::LineTo});
        break;
    }
    case plot::MarkerStyle::Polygon:
        s.transform = Affine2D::rotateDeg(ms.angle).concat(A(0.5f));
        s.join = "miter";
        s.path = mplPoly(ms.numsides);
        break;
    case plot::MarkerStyle::StarN:
        s.transform = Affine2D::rotateDeg(ms.angle).concat(A(0.5f));
        s.join = "bevel";
        s.path = mplStar(ms.numsides, 0.5f);
        break;
    case plot::MarkerStyle::AsteriskN:
        s.transform = Affine2D::rotateDeg(ms.angle).concat(A(0.5f));
        s.join = "bevel"; s.filled = false;
        s.path = mplStar(ms.numsides, 0.0f);
        break;
    case plot::MarkerStyle::CircledN:
        s.transform = Affine2D::rotateDeg(ms.angle).concat(A(0.5f));
        s.snap = std::numeric_limits<double>::infinity();
        s.path = mplCirclePath(false);
        break;
    default:
        s.filled = false;
        break;
    }
    return s;
}
} // namespace vpbind

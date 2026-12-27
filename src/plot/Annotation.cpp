// volcano/plot/Annotation.cpp — annotation coordinate transforms
#include "volcano/plot/Annotation.hpp"
#include "volcano/plot/Axes.hpp"

#include <algorithm>
#include <array>
#include <tuple>
#include <cmath>
#include <cstdlib>
#include <string>

namespace volcano::plot {

Point2D toDisplay(float x, float y, CoordSystem coords,
                  Rect2D axesRect, Extent2D figExtent,
                  const Axes& axes, float dpi,
                  float xyOffsetX, float xyOffsetY) {
    Point2D result{0.0f, 0.0f};
    switch (coords) {
        case CoordSystem::Data: {
            // Data → pixel: x maps to axesRect.x + fraction * width
            // y maps to axesRect.y + (1 - fraction) * height (Y-up → Y-down)
            Point2D f = axes.dataToFraction({x, y});
            result.x = axesRect.x + f.x * axesRect.width;
            result.y = axesRect.y + (1.0f - f.y) * axesRect.height;
            break;
        }
        case CoordSystem::Axes: {
            // (0,0) = bottom-left, (1,1) = top-right of axes rect
            result.x = axesRect.x + x * axesRect.width;
            result.y = axesRect.y + (1.0f - y) * axesRect.height;
            break;
        }
        case CoordSystem::Figure: {
            // (0,0) = bottom-left, (1,1) = top-right of figure
            result.x = x * figExtent.width;
            result.y = (1.0f - y) * figExtent.height;
            break;
        }
        case CoordSystem::Display: {
            // Already in pixel coordinates (Y-down)
            result.x = x;
            result.y = y;
            break;
        }
        case CoordSystem::OffsetPoints: {
            // First convert (x, y) from data to pixel, then apply offset.
            Point2D f = axes.dataToFraction({x, y});
            result.x = axesRect.x + f.x * axesRect.width;
            result.y = axesRect.y + (1.0f - f.y) * axesRect.height;
            // Offset in points: 1 point = dpi/72 pixels.
            // Positive x = right, positive y = up (so subtract from y for Y-down).
            float ptScale = dpi / 72.0f;
            result.x += xyOffsetX * ptScale;
            result.y -= xyOffsetY * ptScale;
            break;
        }
    }
    return result;
}

namespace {

std::string_view trim(std::string_view v) {
    auto isSpace = [](char c) { return c == ' ' || c == '\t'; };
    while (!v.empty() && isSpace(v.front())) v.remove_prefix(1);
    while (!v.empty() && isSpace(v.back())) v.remove_suffix(1);
    return v;
}

} // namespace

ConnectionStyle parseConnectionStyle(std::string_view s) {
    ConnectionStyle cs;
    auto comma = s.find(',');
    std::string_view name = s.substr(0, comma);
    if (name == "arc3")        cs.kind = ConnectionStyle::Kind::Arc3;
    else if (name == "arc")    cs.kind = ConnectionStyle::Kind::Arc;
    else if (name == "angle")  cs.kind = ConnectionStyle::Kind::Angle;
    else if (name == "bar")    cs.kind = ConnectionStyle::Kind::Bar;
    else return cs;  // unknown → straight arc3

    // Parse "key=value" pairs.
    while (comma != std::string_view::npos) {
        size_t next = s.find(',', comma + 1);
        auto kv = s.substr(comma + 1, next == std::string_view::npos
                                          ? next : next - comma - 1);
        if (auto eq = kv.find('='); eq != std::string_view::npos) {
            auto key = trim(kv.substr(0, eq));
            std::string num(kv.substr(eq + 1));
            float val = std::strtof(num.c_str(), nullptr);
            if (key == "rad")           cs.rad = val;
            else if (key == "angleA")   cs.angleA = val;
            else if (key == "angleB")   cs.angleB = val;
            else if (key == "fraction") cs.fraction = val;
        }
        comma = next;
    }
    return cs;
}

// ─── arrowstyle ───────────────────────────────────────────────────────────

ArrowStyleSpec parseArrowStyle(std::string_view s) {
    using End = ArrowStyleSpec::End;
    using Body = ArrowStyleSpec::Body;
    ArrowStyleSpec spec;
    auto comma = s.find(',');
    std::string_view name = trim(s.substr(0, comma));

    // mpl _ArrowStyle._style_list shorthands (patches.py).
    if (name == "-")            { /* both None */ }
    else if (name == "<-")      spec.headA = End::Open;
    else if (name == "->")      spec.headB = End::Open;
    else if (name == "<->")     { spec.headA = spec.headB = End::Open; }
    else if (name == "-[")      spec.headB = End::Bracket;
    else if (name == "<-[")     { spec.headA = End::Open;
                                  spec.headB = End::Bracket; }
    else if (name == "]-[")     { spec.headA = spec.headB = End::Bracket; }
    else if (name == "-|>")     spec.headB = End::Filled;
    else if (name == "<|-")     spec.headA = End::Filled;
    else if (name == "<|-|>")   { spec.headA = spec.headB = End::Filled; }
    else if (name == "|-|")     { spec.headA = spec.headB = End::Bar; }
    else if (name == "simple") {
        spec.body = Body::Simple;
        spec.headLength = 0.5f; spec.headWidth = 0.5f;
        spec.tailWidth = 0.2f;
    }
    else if (name == "fancy") {
        spec.body = Body::Fancy;
        spec.headLength = 0.4f; spec.headWidth = 0.4f;
        spec.tailWidth = 0.4f;
    }
    else if (name == "wedge") {
        spec.body = Body::Wedge;
        spec.tailWidth = 0.3f;
    }
    else spec.headB = End::Open;  // unknown → "->"

    while (comma != std::string_view::npos) {
        size_t next = s.find(',', comma + 1);
        auto kv = s.substr(comma + 1, next == std::string_view::npos
                                          ? next : next - comma - 1);
        if (auto eq = kv.find('='); eq != std::string_view::npos) {
            auto key = trim(kv.substr(0, eq));
            std::string num(kv.substr(eq + 1));
            float val = std::strtof(num.c_str(), nullptr);
            if (key == "head_length")        spec.headLength = val;
            else if (key == "head_width")    spec.headWidth = val;
            else if (key == "tail_width")    spec.tailWidth = val;
            else if (key == "widthA")        spec.widthA = val;
            else if (key == "widthB")        spec.widthB = val;
            else if (key == "lengthA")       spec.lengthA = val;
            else if (key == "lengthB")       spec.lengthB = val;
            else if (key == "shrink_factor") spec.shrinkFactor = val;
            else if (key == "mutation_scale") spec.mutationSize = val;
        }
        comma = next;
    }
    return spec;
}
} // namespace volcano::plot

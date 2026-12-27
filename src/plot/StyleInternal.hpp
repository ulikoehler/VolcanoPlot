// volcano/plot/StyleInternal.hpp — shared helpers for Style*.cpp
#pragma once

#include "volcano/plot/Style.hpp"

#include <algorithm>
#include <string_view>

namespace volcano::plot {

/// Parse a hex color string (with or without #) into a Color.
inline Color hex(std::string_view s) {
    if (!s.empty() && s[0] == '#') s = s.substr(1);
    auto hv = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return 0;
    };
    if (s.size() >= 6) {
        int r = hv(s[0]) * 16 + hv(s[1]);
        int g = hv(s[2]) * 16 + hv(s[3]);
        int b = hv(s[4]) * 16 + hv(s[5]);
        int a = (s.size() >= 8) ? hv(s[6]) * 16 + hv(s[7]) : 255;
        return Color::fromRgba8(r, g, b, a);
    }
    if (s.size() >= 3) {
        int r = hv(s[0]) * 17;
        int g = hv(s[1]) * 17;
        int b = hv(s[2]) * 17;
        return Color::fromRgba8(r, g, b);
    }
    return Color::black();
}

/// Grayscale color from a float string like "0.15" → (38,38,38).
inline Color gray(float v) {
    int c = static_cast<int>(v * 255.0f + 0.5f);
    c = std::clamp(c, 0, 255);
    return Color::fromRgba8(c, c, c);
}

} // namespace volcano::plot

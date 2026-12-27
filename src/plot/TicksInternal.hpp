// volcano/plot/TicksInternal.hpp — helpers shared across Ticks*.cpp
#pragma once

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace volcano::plot {

/// "%g"-style formatting via snprintf.
inline std::string gFormat(float v, int sigDigits = 6) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*g", sigDigits, double(v));
    return buf;
}

/// Recover the float64 value a tick position was meant to represent.
/// Our data model is float32; a value like 0.005f quantizes to
/// 0.004999999888, which then formats differently than mpl's f64
/// 0.005 ("0.00" vs "0.01"). float32 carries ~7 significant decimal
/// digits — anything beyond is quantization noise, so %.7g + strtod
/// snaps back to the intended value.
inline double snapF64(float v) {
    if (!std::isfinite(v)) return v;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.7g", double(v));
    return std::strtod(buf, nullptr);
}

} // namespace volcano::plot

// volcano/plot/WidgetsInternal.hpp — helpers shared across Widgets*.cpp
#pragma once

#include "volcano/plot/Widgets.hpp"

namespace volcano::plot {

inline constexpr Color kBg{0.92f, 0.92f, 0.92f, 1.0f};
inline constexpr Color kFg{0.2f, 0.2f, 0.2f, 1.0f};
inline constexpr Color kAccent{0.3f, 0.5f, 0.9f, 0.8f};
inline constexpr Color kSelect{0.3f, 0.5f, 0.9f, 0.25f};

inline bool isPress(const Event& e) { return e.type == Event::Type::ButtonPress && e.button == 1; }
inline bool isRelease(const Event& e) { return e.type == Event::Type::ButtonRelease && e.button == 1; }
inline bool isMotion(const Event& e) { return e.type == Event::Type::MotionNotify; }

} // namespace volcano::plot

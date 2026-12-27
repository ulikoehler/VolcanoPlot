// volcano/render/MplCanvasInternal.hpp — helpers shared by the
// MplCanvas translation units (MplCanvas*.cpp). Originally file-local
// in MplCanvas.cpp; now inline so every TU sees identical copies.
#pragma once

#include "volcano/render/MplCanvas.hpp"

namespace volcano::render {

inline constexpr float kFontBasePx = 16.0f;  // glyph design size at scale=1

inline plot::Rect2D fullRect(plot::Extent2D e) {
    return {0, 0, e.width, e.height};
}
inline plot::Rect2D clipOr(std::optional<plot::Rect2D> clip, plot::Extent2D e) {
    if (clip) return *clip;
    return {0, 0, e.width, e.height};
}

} // namespace volcano::render

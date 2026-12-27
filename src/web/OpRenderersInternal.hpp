// src/web/OpRenderersInternal.hpp — helpers shared across the
// OpRenderers*.cpp translation units.
#pragma once

#include "OpPayloads.hpp"

namespace volcano::web {

/// Rect2D → Rect2Df convenience wrapper shared by all Op* renderer TUs.
[[nodiscard]] inline Rect2Df clipF(plot::Rect2D r) { return toF(r); }

} // namespace volcano::web

// src/render/VectorRendererInternal.hpp — file-local helpers shared by
// the VectorRenderer translation units (split from VectorRenderer.cpp).
// Everything here has inline linkage; do not add non-inline entities.
#pragma once

#include "volcano/render/VectorRenderer.hpp"
#include "volcano/plot/Annotation.hpp"
#include "volcano/plot/Colormap.hpp"
#include "volcano/plot/Normalize.hpp"
#include "volcano/plot/Path.hpp"
#include "volcano/plot/Stroke.hpp"
#include "volcano/plot/Types.hpp"

#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace volcano::render {

using plot::Color;
using plot::Point2D;
using plot::Rect2D;
using Pen = VectorCanvas::Pen;

inline Pen penOf(Color c, float w, std::vector<float> dashes = {}) {
    Pen p;
    p.color = c;
    p.width = w;
    p.dashes = std::move(dashes);
    return p;
}

inline std::vector<float> gridDashes(std::string_view ls) {
    auto style = plot::lineStyleFromString(ls).value_or(plot::LineStyle::Solid);
    return plot::dashPattern(style, 1.0f);
}

/// Emit a mpl FancyBboxPatch-style text background box: boxStyle
/// outline when set (pad/rounding in units of `mutationPx`), else a
/// plain rect. Face when face.a > 0, edge stroked at `edgeW` when
/// edge.a > 0.
inline void emitTextBbox(VectorCanvas& c, float x0, float y0, float w, float h,
                  float padPx, Color face, Color edge, float edgeW,
                  const std::optional<plot::BoxStyleSpec>& boxStyle,
                  float mutationPx) {
    if (boxStyle) {
        // boxStylePath expands the rect by pad*mutationSize itself —
        // pass the raw text rect, not a pre-padded one.
        auto bs = *boxStyle;
        bs.mutationSize *= mutationPx;
        auto path = plot::boxStylePath(x0, y0, w, h, bs);
        for (auto& sp : path.toPolylines(24)) {
            if (face.a > 0.0f) c.polygon(sp.points, face);
            if (edge.a > 0.0f) {
                auto ring = sp.points;
                if (sp.closed && !ring.empty())
                    ring.push_back(ring.front());
                c.polyline(ring, penOf(edge, edgeW));
            }
        }
    } else {
        float ax = x0 - padPx, ay = y0 - padPx;
        float aw = w + 2 * padPx, ah = h + 2 * padPx;
        Point2D q[5] = {{ax, ay}, {ax + aw, ay}, {ax + aw, ay + ah},
                        {ax, ay + ah}, {ax, ay}};
        if (face.a > 0.0f) c.polygon(std::span{q}.first<4>(), face);
        if (edge.a > 0.0f) c.polyline(std::span{q}, penOf(edge, edgeW));
    }
}

/// One legend row for vector output (mirrors raster LegendEntry).
struct VectorRenderer::LegendVecEntry {
    std::string label;
    plot::Color color;
    plot::LegendMarker marker;
    int points = -1;
    /// LegendHandle::edgeColor — marker edge ring (alpha 0 = none).
    plot::Color edgeColor = plot::Color::transparent();
    /// LegendHandle::lineWidthPt — marker edge width in points.
    float lineWidthPt = 0.0f;
    plot::MarkerStyle markerShape = plot::MarkerStyle::None;
    bool line = true;
    float markerSizePt = 0.0f;
    /// LegendHandle::ops — custom handle drawing ops.
    std::vector<plot::LegendHandleOp> ops;
};

} // namespace volcano::render

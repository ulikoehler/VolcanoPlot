// volcano/render/MplCanvasExecText.cpp — TextOp replay + face
// resolution for MplCanvas. See MplCanvas.cpp for the model.
#include "MplCanvasInternal.hpp"
#include "volcano/render/MplCanvas.hpp"
#include "VulkanGpuServices.hpp"

#include <volcano/backend/HeadlessBackend.hpp>
#ifdef VOLCANO_HAVE_SCREEN
#include <volcano/backend/ScreenBackend.hpp>
#endif
#include <volcano/plot/Collections.hpp>  // hatchTriangles
#include <volcano/plot/Stroke.hpp>
#include <volcano/text/MathText.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <variant>


namespace volcano::render {

font_face* MplCanvas::faceFor(const TextOp& op) {
    auto fm = text_->faceFor(op.family, op.style, op.weight);
    return fm.face;
}

void MplCanvas::execText(render::Cmd& cmd, const TextOp& op) {
    if (op.text.empty()) return;
    auto res = backend_->extent();
    auto clip = clipOr(op.clip, res);
    float scale = op.sizePx / kFontBasePx;
    float rot = op.rotDeg * float(M_PI) / 180.0f;
    if (!op.math) {
        text_->draw(cmd, clip, op.text, op.x, op.y, op.color, scale, rot,
                   plot::HAlign::Left, faceFor(op));
        return;
    }
    // Mathtext: layout runs + rules around the baseline origin.
    float baseScale = scale;
    text::MeasureFn measure = [this, f = faceFor(op)](
                                  std::string_view s, float sc) {
        auto m = text_->measureText(s, sc, f);
        return text::TextMeasure{m.width, m.height, m.ascent};
    };
    text::MeasureFn alt;
    auto* serif = text_->serifFace();
    if (serif)
        alt = [this, serif](std::string_view s, float sc) {
            auto m = text_->measureText(s, sc, serif);
            return text::TextMeasure{m.width, m.height, m.ascent};
        };
    auto lay = text::layoutMathText(
        op.text, baseScale, measure,
        text::parseMathFontset(op.fontset), alt);
    float cosR = std::cos(rot), sinR = std::sin(rot);
    auto rp = [&](float px, float py) {
        return plot::Point2D{op.x + px * cosR - py * sinR,
                       op.y + px * sinR + py * cosR};
    };
    for (auto& r : lay.runs) {
        auto p = rp(r.x, r.baseline);
        text_->draw(cmd, clip, r.text, p.x, p.y, op.color,
                   baseScale * r.scale, rot, plot::HAlign::Left,
                   r.face == 1 ? serif : faceFor(op));
    }
    for (auto& rl : lay.rules) {
        auto p0 = rp(rl.x0, rl.y0), p1 = rp(rl.x1, rl.y0);
        plot::Point2D pts[2] = {p0, p1};
        spine_->drawLineStrip(cmd, clip, res, std::span{pts, 2},
                             op.color, rl.thickness);
    }
}

} // namespace volcano::render

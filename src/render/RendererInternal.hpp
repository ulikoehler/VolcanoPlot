#pragma once
// Helpers shared by the Renderer*.cpp translation units
// (split out of Renderer.cpp).
#include "volcano/render/Renderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "volcano/render/VectorRenderer.hpp"
#include <volcano/plot/Path.hpp>
#include <volcano/plot/Stroke.hpp>
#include <volcano/plot/Widgets.hpp>
#ifndef VOLCANO_WEB
#include "VulkanGpuServices.hpp"
#endif

namespace volcano::render {

#ifndef VOLCANO_WEB
inline static render::VulkanGpuServices& vkGpu(render::GpuServices& g) {
    return static_cast<render::VulkanGpuServices&>(g);
}
#endif

/// WidgetPainter adapter backed by the SpineRenderer + TextRenderer.
class Painter : public plot::WidgetPainter {
public:
    Painter(render::Cmd& cmd, Renderer& r, plot::Rect2D scissor)
        : cmd_(cmd), r_(r), scissor_(scissor) {}

    void fillRect(plot::Rect2D rect, plot::Color c) override {
        r_.spineRenderer().drawFilledRect(cmd_, scissor_,
                                          r_.backend().extent(), rect, c);
    }
    void outlineRect(plot::Rect2D rect, plot::Color c, float w) override {
        r_.spineRenderer().drawRect(cmd_, scissor_,
                                    r_.backend().extent(), rect, c, w);
    }
    void line(std::span<const plot::Point2D> pts, plot::Color c,
              float w) override {
        r_.spineRenderer().drawLineStrip(cmd_, scissor_,
                                         r_.backend().extent(), pts, c, w);
    }
    void text(std::string_view s, float x, float y, plot::Color c,
              float scale) override {
        if (r_.textReady())
            r_.textRenderer().draw(cmd_, scissor_, s, x, y, c, scale);
    }
    Metrics measure(std::string_view s, float scale) override {
        if (!r_.textReady()) return {0.0f, 0.0f, 0.0f};
        auto m = r_.textRenderer().measureText(s, scale);
        return {m.width, m.height, m.ascent};
    }

private:
    render::Cmd& cmd_;
    Renderer& r_;
    plot::Rect2D scissor_;
};

/// Is the projection one of the geographic kinds?
inline bool isGeoProj(plot::ProjectionKind k) noexcept {
    return k == plot::ProjectionKind::Aitoff ||
           k == plot::ProjectionKind::Hammer ||
           k == plot::ProjectionKind::Lambert ||
           k == plot::ProjectionKind::Mollweide;
}

/// Draw a mpl FancyBboxPatch-style text background box: a boxStyle
/// outline when set (pad/rounding in units of `mutationPx` — the text
/// fontsize in px), else a plain rect. Face drawn when face.a > 0,
/// edge stroked at `edgeW` px when edge.a > 0.
inline void drawTextBbox(render::Cmd& cmd, plot::Rect2D clip,
                         plot::Extent2D res, primitives::SpineRenderer& spine,
                         float x0, float y0, float w, float h, float padPx,
                         plot::Color face, plot::Color edge, float edgeW,
                         const std::optional<plot::BoxStyleSpec>& boxStyle,
                         float mutationPx) {
    if (boxStyle) {
        // boxStylePath expands the rect by pad*mutationSize itself —
        // pass the raw text rect, not a pre-padded one.
        auto bs = *boxStyle;
        bs.mutationSize *= mutationPx;
        auto path = plot::boxStylePath(x0, y0, w, h, bs);
        for (auto& sp : path.toPolylines(24)) {
            if (face.a > 0.0f) {
                auto tris = plot::earClip(sp.points);
                if (!tris.empty())
                    spine.drawTriangles(cmd, clip, res,
                                        std::span{tris}, face);
            }
            if (edge.a > 0.0f) {
                auto ring = sp.points;
                if (sp.closed && !ring.empty())
                    ring.push_back(ring.front());
                spine.drawLineStrip(cmd, clip, res,
                                    std::span<const plot::Point2D>{ring},
                                    edge, edgeW);
            }
        }
    } else {
        if (face.a > 0.0f)
            spine.drawFilledRect(cmd, clip, res,
                {int32_t(x0 - padPx), int32_t(y0 - padPx),
                 uint32_t(std::max(w + 2 * padPx, 0.0f)),
                 uint32_t(std::max(h + 2 * padPx, 0.0f))},
                face);
        if (edge.a > 0.0f)
            spine.drawRect(cmd, clip, res,
                {int32_t(x0 - padPx), int32_t(y0 - padPx),
                 uint32_t(std::max(w + 2 * padPx, 0.0f)),
                 uint32_t(std::max(h + 2 * padPx, 0.0f))},
                edge, edgeW);
    }
}

/// Stroke a pixel-space polyline into a triangle mesh and draw it.
inline void strokePxPoly(render::Cmd& cmd,
                  primitives::SpineRenderer& sr,
                  plot::Rect2D clip, plot::Extent2D ext,
                  std::span<const plot::Point2D> pts,
                  plot::Color color, float widthPx) {
    plot::StrokeParams sp;
    sp.width = std::max(widthPx, 1.0f);
    auto mesh = plot::strokePolyline(pts, sp);
    if (!mesh.verts.empty())
        sr.drawTriangles(cmd, clip, ext, mesh.verts, color);
}

/// VectorCanvas that only accumulates drawn-content bounds — used by
/// savefigVector for `bbox_inches="tight"`. Discards all output.
class BoundsCanvas final : public VectorCanvas {
public:
    explicit BoundsCanvas(VectorRenderer::MeasureFn measure)
        : measure_(std::move(measure)) {}

    void polyline(std::span<const plot::Point2D> pts,
                  const Pen& pen) override {
        grow(pts, pen.width * 0.5f);
    }
    void polygon(std::span<const plot::Point2D> pts, plot::Color,
                 const Pen* stroke) override {
        grow(pts, stroke ? stroke->width * 0.5f : 0.0f);
    }
    void text(plot::Point2D base, std::string_view s, float sizePx,
              plot::Color, float rot) override {
        if (!measure_) { grow(base.x, base.y, 0.0f); return; }
        auto m = measure_(s, sizePx / 16.0f);
        float desc = m.height - m.ascent;
        float cs = std::cos(rot), sn = std::sin(rot);
        for (auto [dx, dy] : {std::pair{0.0f, -m.ascent},
                              {m.width, -m.ascent},
                              {m.width, desc}, {0.0f, desc}})
            grow(base.x + dx * cs - dy * sn,
                 base.y + dx * sn + dy * cs, 0.0f);
    }
    void image(plot::Rect2D r, uint32_t, uint32_t,
               std::span<const uint8_t>) override {
        grow(r.x, r.y, 0.0f);
        grow(r.x + r.width, r.y + r.height, 0.0f);
    }
    void pushClip(plot::Rect2D r) override {
        if (!clips_.empty()) {
            const auto& c = clips_.back();
            int32_t cx0 = std::max(c.x, r.x);
            int32_t cy0 = std::max(c.y, r.y);
            int32_t cx1 = std::min(c.x + int32_t(c.width),
                                   r.x + int32_t(r.width));
            int32_t cy1 = std::min(c.y + int32_t(c.height),
                                   r.y + int32_t(r.height));
            r = {cx0, cy0, uint32_t(std::max(0, cx1 - cx0)),
                 uint32_t(std::max(0, cy1 - cy0))};
        }
        clips_.push_back(r);
    }
    void popClip() override {
        if (!clips_.empty()) clips_.pop_back();
    }
    bool finish(const std::filesystem::path&) override { return true; }

    bool empty = true;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;

private:
    void grow(float x, float y, float pad) {
        float ax = x - pad, bx = x + pad;
        float ay = y - pad, by = y + pad;
        if (!clips_.empty()) {
            const auto& c = clips_.back();
            float cx0 = float(c.x), cy0 = float(c.y);
            float cx1 = cx0 + float(c.width), cy1 = cy0 + float(c.height);
            ax = std::clamp(ax, cx0, cx1);
            bx = std::clamp(bx, cx0, cx1);
            ay = std::clamp(ay, cy0, cy1);
            by = std::clamp(by, cy0, cy1);
        }
        if (empty) {
            x0 = ax; x1 = bx; y0 = ay; y1 = by; empty = false;
            return;
        }
        x0 = std::min(x0, ax); x1 = std::max(x1, bx);
        y0 = std::min(y0, ay); y1 = std::max(y1, by);
    }
    void grow(std::span<const plot::Point2D> pts, float pad) {
        for (auto p : pts) grow(p.x, p.y, pad);
    }
    VectorRenderer::MeasureFn measure_;
    std::vector<plot::Rect2D> clips_;
};

/// VectorCanvas decorator translating all emitted geometry by (dx, dy).
class ShiftCanvas final : public VectorCanvas {
public:
    ShiftCanvas(VectorCanvas& inner, float dx, float dy)
        : inner_(inner), dx_(dx), dy_(dy) {}

    void polyline(std::span<const plot::Point2D> pts,
                  const Pen& pen) override {
        scratch_.assign(pts.begin(), pts.end());
        for (auto& p : scratch_) { p.x += dx_; p.y += dy_; }
        inner_.polyline(scratch_, pen);
    }
    void polygon(std::span<const plot::Point2D> pts, plot::Color fill,
                 const Pen* stroke) override {
        scratch_.assign(pts.begin(), pts.end());
        for (auto& p : scratch_) { p.x += dx_; p.y += dy_; }
        inner_.polygon(scratch_, fill, stroke);
    }
    void text(plot::Point2D base, std::string_view s, float sizePx,
              plot::Color c, float rot) override {
        inner_.text({base.x + dx_, base.y + dy_}, s, sizePx, c, rot);
    }
    void image(plot::Rect2D r, uint32_t w, uint32_t h,
               std::span<const uint8_t> rgba) override {
        inner_.image({int32_t(std::lround(r.x + dx_)),
                      int32_t(std::lround(r.y + dy_)),
                      r.width, r.height}, w, h, rgba);
    }
    void pushClip(plot::Rect2D r) override {
        inner_.pushClip({int32_t(std::lround(r.x + dx_)),
                         int32_t(std::lround(r.y + dy_)),
                         r.width, r.height});
    }
    void popClip() override { inner_.popClip(); }
    bool finish(const std::filesystem::path& p) override {
        return inner_.finish(p);
    }

private:
    VectorCanvas& inner_;
    float dx_, dy_;
    std::vector<plot::Point2D> scratch_;
};

} // namespace volcano::render

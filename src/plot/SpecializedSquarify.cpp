// volcano/plot/SpecializedSquarify.cpp — §15: squarify / treemap
#include "volcano/plot/Specialized.hpp"
#include "volcano/plot/Axes.hpp"
#include "volcano/plot/Colormap.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/primitives/SpineRenderer.hpp"
#include "volcano/text/TextRenderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "volcano/backend/Backend.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace volcano::plot {

// ═══ squarify / treemap ═══════════════════════════════════════════════════

namespace {

float worstAspect(std::span<const float> row, float w) {
    float s = 0, mn = 1e30f, mx = 0;
    for (float v : row) { s += v; mn = std::min(mn, v); mx = std::max(mx, v); }
    if (w <= 0 || s <= 0) return 1e30f;
    float w2 = w * w;
    return std::max(w2 * mx / (s * s), s * s / (w2 * mn));
}

} // namespace

std::vector<Rect2Df> squarify(std::span<const float> sizesIn,
                              float x, float y, float w, float h) {
    std::vector<Rect2Df> out;
    float total = 0;
    for (float s : sizesIn) total += std::max(0.0f, s);
    if (total <= 0 || w <= 0 || h <= 0) return out;

    // Normalize sizes to the rectangle's area.
    std::vector<float> sizes(sizesIn.begin(), sizesIn.end());
    float k = w * h / total;
    for (auto& s : sizes) s = std::max(0.0f, s) * k;

    out.reserve(sizes.size());
    std::vector<float> row;
    float rx = x, ry = y, rw = w, rh = h;

    auto layoutRow = [&]() {
        // Lay `row` along the shorter side of the remaining rect.
        float rowSum = 0;
        for (float v : row) rowSum += v;
        if (rw >= rh) {
            // Wider than tall → vertical strip (column) on the left.
            float cw = rowSum / rh;
            float cy = ry;
            for (float v : row) {
                float ch = v / cw;
                out.push_back({rx, cy, cw, ch});
                cy += ch;
            }
            rx += cw; rw -= cw;
        } else {
            // Taller than wide → horizontal strip (row) on the bottom.
            float ch = rowSum / rw;
            float cx = rx;
            for (float v : row) {
                float cw = v / ch;
                out.push_back({cx, ry, cw, ch});
                cx += cw;
            }
            ry += ch; rh -= ch;
        }
        row.clear();
    };

    for (float s : sizes) {
        float side = std::min(rw, rh);
        std::vector<float> trial = row;
        trial.push_back(s);
        if (!row.empty() && worstAspect(trial, side) > worstAspect(row, side))
            layoutRow();
        row.push_back(s);
    }
    if (!row.empty()) layoutRow();
    return out;
}

void treemap(Axes& axes, std::span<const float> sizes,
             const std::vector<std::string>& labels,
             const std::vector<Color>& colors) {
    auto rects = squarify(sizes, 0.0f, 0.0f, 1.0f, 1.0f);
    for (size_t i = 0; i < rects.size(); ++i) {
        auto& rc = rects[i];
        Patch p = patch::Rectangle(rc.x, rc.y, rc.w, rc.h);
        p.style.face = i < colors.size()
                           ? colors[i]
                           : colormaps::hsv().sample(
                                 std::fmod(float(i) * 0.61803f, 1.0f));
        p.style.edge = Color::white();
        p.style.lineWidth = 1.5f;
        axes.addPatch(std::move(p));
        if (i < labels.size() && !labels[i].empty() &&
            rc.w > 0.06f && rc.h > 0.06f) {
            auto* t = axes.text(rc.x + rc.w * 0.5f, rc.y + rc.h * 0.5f,
                                labels[i], CoordSystem::Data);
            t->halign = HAlign::Center;
            t->valign = VAlign::Center;
            t->fontSize = std::min(12.0f, rc.h * 10.8f);
            t->color = Color::white();
        }
    }
    axes.setViewport({{0, 1}, {0, 1}});
}

} // namespace volcano::plot

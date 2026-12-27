// volcano/plot/SpecializedWordCloud.cpp — §15: WordCloudPlot
#include "volcano/plot/Specialized.hpp"
#include "volcano/plot/Axes.hpp"
#include "volcano/plot/Colormap.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/render/primitives/SpineRenderer.hpp"
#include "volcano/text/TextRenderer.hpp"
#include "volcano/render/VectorCanvas.hpp"
#include "volcano/backend/Backend.hpp"
#include "SpecializedInternal.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace volcano::plot {

// ─── WordCloudPlot ──────────────────────────────────────────────────────────

namespace {

bool boxesOverlap(float ax, float ay, float aw, float ah,
                  float bx, float by, float bw, float bh, float margin) {
    return ax - margin < bx + bw && ax + aw + margin > bx &&
           ay - margin < by + bh && ay + ah + margin > by;
}

} // namespace

void WordCloudPlot::layout(render::Renderer& r, Rect2D rect) {
    placed_.clear();
    laidOut_ = true;
    if (words.empty() || !r.textReady()) return;

    // Sort by weight descending, cap at maxWords.
    std::vector<size_t> order(words.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return words[a].weight > words[b].weight;
    });
    if (order.size() > maxWords) order.resize(maxWords);

    double wMin = words[order.back()].weight;
    double wMax = words[order.front()].weight;
    auto toSize = [&](double w) {
        double t = (wMax > wMin) ? (w - wMin) / (wMax - wMin) : 1.0;
        if (logScale) {
            double lw = std::log(std::max(w, 1e-12));
            double l0 = std::log(std::max(wMin, 1e-12));
            double l1 = std::log(std::max(wMax, 1e-12));
            t = (l1 > l0) ? (lw - l0) / (l1 - l0) : 1.0;
        }
        return minFontScale + float(t) * (maxFontScale - minFontScale);
    };

    const Colormap& cm = cmap ? *cmap : colormaps::viridis();
    Lcg rng(seed);
    const float cx = float(rect.x) + float(rect.width) * 0.5f;
    const float cy = float(rect.y) + float(rect.height) * 0.5f;

    struct Box { float x, y, w, h; };
    std::vector<Box> boxes;

    for (size_t rank = 0; rank < order.size(); ++rank) {
        size_t wi = order[rank];
        const auto& word = words[wi];
        float scale = toSize(word.weight);
        auto m = r.gpu().text().measureText(word.text, scale);
        float w = m.width, h = m.height;
        bool vertical = rotationRatio > 0.0f && rng.uniform() < rotationRatio;
        float bw = vertical ? h : w;
        float bh = vertical ? w : h;
        if (bw < 1.0f || bh < 1.0f) continue;
        if (bw > float(rect.width) * 0.95f || bh > float(rect.height) * 0.95f)
            continue;  // too big to ever fit

        // Archimedean spiral from the axes centre.
        bool placed = false;
        float px = 0, py = 0;
        constexpr uint32_t kMaxSteps = 1200;
        for (uint32_t s = 0; s < kMaxSteps; ++s) {
            float theta = float(s) * 0.25f;                 // radians
            float radius = 2.0f + theta * 3.0f;             // px growth
            px = cx + radius * std::cos(theta) - bw * 0.5f;
            py = cy + radius * std::sin(theta) - bh * 0.5f;
            // Must fit fully inside the axes rect.
            if (px < float(rect.x) || py < float(rect.y) ||
                px + bw > float(rect.x) + float(rect.width) ||
                py + bh > float(rect.y) + float(rect.height))
                continue;
            bool hit = false;
            for (const auto& b : boxes)
                if (boxesOverlap(px, py, bw, bh, b.x, b.y, b.w, b.h, margin)) {
                    hit = true; break;
                }
            if (!hit) { placed = true; break; }
        }
        if (!placed) continue;

        boxes.push_back({px, py, bw, bh});
        float t = order.size() > 1 ? float(rank) / float(order.size() - 1) : 0.0f;
        placed_.push_back({wi, px, py, w, h, scale, vertical,
                           cm.sample(0.15f + 0.7f * t)});
    }
}

void WordCloudPlot::draw(render::Cmd& cmd, render::Renderer& r,
                         const Axes&, Rect2D rect) {
    if (!laidOut_) layout(r, rect);
    if (placed_.empty() || !r.textReady()) return;

    Rect2D clip = clipRectVk(rect, r.gpu().extent());
    for (const auto& p : placed_) {
        const auto& word = words[p.word];
        auto m = r.gpu().text().measureText(word.text, p.scale);
        if (p.vertical) {
            // Rotated −90° (reads bottom→top): baseline origin at the
            // box's bottom-right corner.
            r.gpu().text().draw(cmd, clip, word.text,
                                  p.x + m.height, p.y + p.w,
                                  p.color, p.scale, -float(M_PI_2));
        } else {
            // (x, y) is the baseline origin: box top + ascent.
            r.gpu().text().draw(cmd, clip, word.text,
                                  p.x, p.y + m.ascent,
                                  p.color, p.scale);
        }
    }
}

} // namespace volcano::plot

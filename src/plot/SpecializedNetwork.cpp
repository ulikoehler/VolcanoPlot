// volcano/plot/SpecializedNetwork.cpp — §15: NetworkPlot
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

// ─── NetworkPlot ────────────────────────────────────────────────────────────

NetworkPlot::NetworkPlot(uint32_t nodeCount,
                         std::vector<std::pair<uint32_t, uint32_t>> edges,
                         Options opts)
    : n_(nodeCount), edges_(std::move(edges)), opts_(std::move(opts)) {}

void NetworkPlot::computeLayout() {
    pos_.assign(n_, {0.5f, 0.5f});
    if (n_ == 0) { laidOut_ = true; return; }
    Lcg rng(opts_.seed);

    switch (opts_.layout) {
    case Layout::Given:
        if (opts_.positions.size() == n_) pos_ = opts_.positions;
        break;
    case Layout::Circular:
        for (uint32_t i = 0; i < n_; ++i) {
            float a = 2.0f * float(M_PI) * float(i) / float(n_);
            pos_[i] = {0.5f + 0.45f * std::cos(a),
                       0.5f + 0.45f * std::sin(a)};
        }
        break;
    case Layout::Random:
        for (auto& p : pos_) p = {0.05f + 0.9f * rng.uniform(),
                                  0.05f + 0.9f * rng.uniform()};
        break;
    case Layout::Spring: {
        // Fruchterman–Reingold: repulsion between all pairs, attraction
        // along edges, temperature-decayed displacement.
        for (auto& p : pos_) p = {0.1f + 0.8f * rng.uniform(),
                                  0.1f + 0.8f * rng.uniform()};
        const float k = std::sqrt(1.0f / float(std::max(n_, 1u)));
        std::vector<Point2D> disp(n_);
        int iters = std::max(opts_.iterations, 1);
        for (int it = 0; it < iters; ++it) {
            std::fill(disp.begin(), disp.end(), Point2D{0, 0});
            // Repulsion.
            for (uint32_t i = 0; i < n_; ++i) {
                for (uint32_t j = i + 1; j < n_; ++j) {
                    float dx = pos_[i].x - pos_[j].x;
                    float dy = pos_[i].y - pos_[j].y;
                    float d2 = dx * dx + dy * dy + 1e-6f;
                    float f = k * k / d2;
                    float fx = f * dx, fy = f * dy;
                    disp[i].x += fx; disp[i].y += fy;
                    disp[j].x -= fx; disp[j].y -= fy;
                }
            }
            // Attraction along edges.
            for (auto [a, b] : edges_) {
                if (a >= n_ || b >= n_) continue;
                float dx = pos_[a].x - pos_[b].x;
                float dy = pos_[a].y - pos_[b].y;
                float d = std::sqrt(dx * dx + dy * dy) + 1e-6f;
                float f = d * d / k / d;   // = d/k
                disp[a].x -= f * dx; disp[a].y -= f * dy;
                disp[b].x += f * dx; disp[b].y += f * dy;
            }
            float temp = 0.1f * (1.0f - float(it) / float(iters));
            for (uint32_t i = 0; i < n_; ++i) {
                float dl = std::sqrt(disp[i].x * disp[i].x +
                                     disp[i].y * disp[i].y);
                if (dl < 1e-6f) continue;
                float step = std::min(dl, temp) / dl;
                pos_[i].x += disp[i].x * step;
                pos_[i].y += disp[i].y * step;
                pos_[i].x = std::clamp(pos_[i].x, 0.0f, 1.0f);
                pos_[i].y = std::clamp(pos_[i].y, 0.0f, 1.0f);
            }
        }
        break;
    }
    }
    laidOut_ = true;
}

void NetworkPlot::prepare(render::Renderer& r) {
    if (!laidOut_) computeLayout();
    if (!prepared_) {
        if (!edgesR_) edgesR_ = r.gpu().createLineSegmentRenderer();
        if (!nodesR_) nodesR_ = r.gpu().createPointRenderer();
        prepared_ = true;
    }
    // Edge endpoint pairs (a,b) per edge.
    std::vector<Point2D> segPts;
    segPts.reserve(edges_.size() * 2);
    for (auto [a, b] : edges_) {
        if (a >= n_ || b >= n_) continue;
        segPts.push_back(pos_[a]);
        segPts.push_back(pos_[b]);
    }
    if (!segPts.empty())
        edgesR_->upload(std::span{segPts}, opts_.edgeColor, opts_.edgeWidth);
    if (!pos_.empty()) {
        std::vector<Color> colors(pos_.size(), opts_.nodeColor);
        std::vector<float> sizes(pos_.size(), opts_.nodeSize);
        nodesR_->upload(std::span{pos_}, std::span{colors}, std::span{sizes});
    }
}

void NetworkPlot::draw(render::Cmd& cmd, render::Renderer& r,
                       const Axes& axes, Rect2D rect) {
    if (!prepared_) return;
    Transform2D t = axes.transform();
    Rect2D vrect = clipRectVk(rect, r.gpu().extent());
    if (edgesR_->pointCount() >= 2)
        edgesR_->draw(cmd, vrect, t, edgesR_->pointCount());
    if (nodesR_->pointCount() > 0)
        nodesR_->draw(cmd, vrect, t, nodesR_->pointCount());
    // Node labels (mpl `with_labels=True`).
    if (!opts_.labels.empty() && r.textReady()) {
        for (uint32_t i = 0; i < n_ && i < opts_.labels.size(); ++i) {
            if (opts_.labels[i].empty()) continue;
            Point2D f = axes.dataToFraction(pos_[i]);
            float px = rect.x + f.x * rect.width;
            float py = rect.y + (1.0f - f.y) * rect.height;
            auto m = r.gpu().text().measureText(opts_.labels[i],
                                                  opts_.fontScale);
            r.gpu().text().draw(cmd, vrect, opts_.labels[i], px,
                                  py + m.ascent - m.height * 0.5f,
                                  Color::black(), opts_.fontScale, 0.0f,
                                  HAlign::Center);
        }
    }
}

void NetworkPlot::contributeToAutoscale(Viewport& v) const {
    for (const auto& p : pos_) {
        v.x.min = std::min(v.x.min, p.x); v.x.max = std::max(v.x.max, p.x);
        v.y.min = std::min(v.y.min, p.y); v.y.max = std::max(v.y.max, p.y);
    }
}

} // namespace volcano::plot

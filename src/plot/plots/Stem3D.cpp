#include "volcano/plot/plots/Stem3D.hpp"
#include "volcano/render/Renderer.hpp"
#include "volcano/backend/Backend.hpp"

#include <algorithm>
#include <stdexcept>

namespace volcano::plot {

Stem3D::Stem3D(std::vector<float> x, std::vector<float> y,
               std::vector<float> z, Stem3DConfig config)
    : x_(std::move(x)), y_(std::move(y)), z_(std::move(z)),
      config_(std::move(config)) {
    if (x_.size() != y_.size() || x_.size() != z_.size())
        throw std::invalid_argument("Stem3D: x, y, z must have the same size");
}

void Stem3D::prepare(render::Renderer& r) {
    stemSegments_.clear();
    markerPoints_.clear();
    vp_ = camera_.viewProjection();
    stemSegments_.reserve(x_.size() * 2);
    markerPoints_.reserve(x_.size());
    for (size_t i = 0; i < x_.size(); ++i) {
        stemSegments_.push_back({x_[i], y_[i], config_.baselineZ});
        stemSegments_.push_back({x_[i], y_[i], z_[i]});
        markerPoints_.push_back({x_[i], y_[i], z_[i]});
    }

    if (!stemSegments_.empty()) {
        if (!lineRenderer_) lineRenderer_ = r.gpu().createLineSegmentRenderer();
        lineRenderer_->upload3D(std::span{stemSegments_}, config_.color,
                                config_.lineWidth, vp_);
    }
    if (!markerPoints_.empty()) {
        if (!pointRenderer_) pointRenderer_ = r.gpu().createPointRenderer();
        std::vector<Color> colors(markerPoints_.size(), config_.color);
        std::vector<float> sizes(markerPoints_.size(), config_.markerSize);
        pointRenderer_->upload3D(std::span{markerPoints_},
                                 std::span{colors}, std::span{sizes}, vp_);
    }
}

void Stem3D::draw(render::Cmd& cmd, render::Renderer& r,
                  const Axes& axes, Rect2D rect) {
    (void)axes;
    Transform2D t;
    t.view.x = {-1.0f, 1.0f};
    t.view.y = {-1.0f, 1.0f};
    t.view.z = {0.0f, 1.0f};
    Rect2D vrect = clipRectVk(rect, r.gpu().extent());
    if (!stemSegments_.empty())
        lineRenderer_->draw(cmd, vrect, t, static_cast<uint32_t>(stemSegments_.size()));
    if (!markerPoints_.empty())
        pointRenderer_->draw(cmd, vrect, t, static_cast<uint32_t>(markerPoints_.size()));
}

void Stem3D::contributeToAutoscale(Viewport& v) const {
    for (size_t i = 0; i < x_.size(); ++i) {
        v.x.min = std::min(v.x.min, x_[i]); v.x.max = std::max(v.x.max, x_[i]);
        v.y.min = std::min(v.y.min, y_[i]); v.y.max = std::max(v.y.max, y_[i]);
        v.z.min = std::min(v.z.min, std::min(config_.baselineZ, z_[i]));
        v.z.max = std::max(v.z.max, std::max(config_.baselineZ, z_[i]));
    }
}

} // namespace volcano::plot

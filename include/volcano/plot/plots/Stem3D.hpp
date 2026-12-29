#pragma once

#include "volcano/plot/Plot.hpp"
#include "volcano/plot/Transform.hpp"
#include "volcano/render/primitives/LineSegmentRenderer.hpp"
#include "volcano/render/primitives/PointRenderer.hpp"

#include <vector>

namespace volcano::plot {

struct Stem3DConfig {
    Color color = Color::fromRgba8(31, 119, 180, 255);
    float lineWidth = 1.5f;
    float markerSize = 6.0f;
    float baselineZ = 0.0f;
    std::string label;
};

class Stem3D : public IPlot {
public:
    Stem3D(std::vector<float> x, std::vector<float> y,
           std::vector<float> z, Stem3DConfig config = {});

    [[nodiscard]] bool is3D() const override { return true; }
    void setCamera(const Camera3D& camera) { camera_ = camera; }
    Camera3D* camera3D() noexcept override { return &camera_; }
    void prepare(render::Renderer& r) override;
    void draw(render::Cmd& cmd, render::Renderer& r,
              const Axes& axes, Rect2D rect) override;
    void contributeToAutoscale(Viewport& v) const override;
    [[nodiscard]] std::string label() const override { return config_.label; }
    [[nodiscard]] Color legendColor() const override { return config_.color; }
    [[nodiscard]] LegendMarker legendMarker() const override { return LegendMarker::Line; }

private:
    std::vector<float> x_, y_, z_;
    Stem3DConfig config_;
    Camera3D camera_;
    std::array<float, 16> vp_{};
    std::vector<Point3D> stemSegments_;
    std::vector<Point3D> markerPoints_;
    std::unique_ptr<render::primitives::LineSegmentRenderer> lineRenderer_;
    std::unique_ptr<render::primitives::PointRenderer> pointRenderer_;
};

} // namespace volcano::plot

// volcano/render/primitives/ContourfEvalRenderer.hpp — per-pixel contourf
//
// Backend-neutral interface (Vulkan impl: ContourfEvalRendererVk).
// Instances come from GpuServices::createContourfEvalRenderer() — nullptr
// on backends without the path (caller keeps the CPU band tessellation).
//
// Instead of CPU marching-squares polygon clipping, the field is
// uploaded once as a texture and each fragment classifies its pixel into
// a level band (bilinear sample → level lookup → band colour LUT). The
// band boundaries are true bilinear level sets rather than the CPU
// path's per-cell planar chords — sub-cell differences only.
#pragma once

#include <volcano/plot/Transform.hpp>
#include <volcano/plot/Types.hpp>
#include <volcano/render/Cmd.hpp>

#include <cstdint>
#include <span>

namespace volcano::plot { struct Color; }

namespace volcano::render::primitives {

/// Rasterizes filled contour bands of a scalar grid by per-pixel
/// evaluation. `upload` is called when the field/levels change (the
/// caller caches a signature — grid data is typically immutable);
/// `draw` every frame.
class ContourfEvalRenderer {
public:
    virtual ~ContourfEvalRenderer() = default;

    /// (Re)upload the field and classification data.
    /// `grid` is the row-major w×h scalar field; `xRange`/`yRange` its
    /// data extent (Grid2D xRange/yRange). `levels` are the sorted
    /// contour boundaries — the CPU band mapping uses levels[0..n-2] as
    /// boundaries and levels[n-1] only for colour normalisation,
    /// producing n bands; `bandColors` must therefore hold
    /// levels.size() entries. `originLower` selects which texture edge
    /// row 0 maps to (true when row 0 sits at yRange.min).
    /// Returns false when the input cannot be represented — the caller
    /// then runs the CPU marching-squares fill.
    virtual bool upload(std::span<const float> grid, uint32_t w, uint32_t h,
                        plot::Range xRange, plot::Range yRange,
                        std::span<const float> levels,
                        std::span<const plot::Color> bandColors,
                        bool originLower) = 0;

    /// Draw into `rect` (pixel space, pre-clipped) with the data→display
    /// `transform` — same contract as HeatmapRenderer::draw.
    virtual void draw(Cmd& cmd, plot::Rect2D rect,
                      const plot::Transform2D& transform) const = 0;

    [[nodiscard]] virtual bool ready() const noexcept = 0;
};

} // namespace volcano::render::primitives

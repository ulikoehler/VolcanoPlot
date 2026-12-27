// src/web/OpGpuServicesTess.cpp — GpuServices GPU tessellation ops
#include "OpGpuServices.hpp"
#include <cmath>
#include <cstring>
#include <limits>
#include "OpFactory.hpp"
#include <volcano/render/primitives/SpineRenderer.hpp>
#include <volcano/render/primitives/PointRenderer.hpp>
#include <volcano/render/primitives/LineRenderer.hpp>
#include <volcano/render/primitives/LineSegmentRenderer.hpp>
#include <volcano/render/primitives/FillRenderer.hpp>
#include <volcano/render/primitives/BarRenderer.hpp>
#include <volcano/render/primitives/PieRenderer.hpp>
#include <volcano/render/primitives/HeatmapRenderer.hpp>
#include <volcano/render/primitives/SurfaceRenderer.hpp>
#include <volcano/render/primitives/InstancedPathRenderer.hpp>
#include <volcano/render/primitives/GpuLineRenderer.hpp>
#include <volcano/render/primitives/ReduceRenderer.hpp>
#include <volcano/render/primitives/EvalRenderer.hpp>
#include <volcano/render/primitives/KdeEvalRenderer.hpp>

#include "OpCmd.hpp"
#include "OpPayloads.hpp"
#include <volcano/render/Grid3DRenderer.hpp>

namespace volcano::web {

// ── GPU tessellation ────────────────────────────────────────────

bool OpGpuServices::barbsTess(
    std::span<const float> x, std::span<const float> y,
    std::span<const float> u, std::span<const float> v,
    const plot::Transform2D& t, plot::Rect2D rect,
    float length, bool flip,
    render::GpuBuf& segsOut, uint32_t& vertexCount) {
    const size_t n = x.size();
    if (n < 1 || y.size() != n || u.size() != n || v.size() != n) return false;
    if (t.projection.kind != plot::ProjectionKind::Rectilinear) return false;
    // Barbs on a custom transform or a non-closed-form scale stay on the
    // CPU path (the shader only implements the closed-form scales).
    if (t.scaleX.kind == plot::ScaleKind::Function ||
        t.scaleX.kind == plot::ScaleKind::FunctionLog ||
        t.scaleY.kind == plot::ScaleKind::Function ||
        t.scaleY.kind == plot::ScaleKind::FunctionLog)
        return false;

    // Per-barb segment count is a pure function of the speed, so the
    // prefix pass is integer arithmetic only — no geometry, no trig.
    // The shader reproduces the same decomposition exactly.
    std::vector<uint32_t> offs(n + 1, 0);
    for (size_t i = 0; i < n; ++i) {
        uint32_t segs = 0;
        const float speed = std::sqrt(u[i] * u[i] + v[i] * v[i]);
        if (speed >= 0.01f) {
            const int speedInt = int(std::round(speed / 5.0f)) * 5;
            const int nFlags = speedInt / 50;
            const int rem = speedInt % 50;
            const int nFull = rem / 10;
            const int nHalf = (rem % 10) / 5;
            segs = uint32_t(1 + 2 * nFlags + nFull + (nHalf > 0 ? 1 : 0));
        }
        offs[i + 1] = offs[i] + segs;
    }
    const uint32_t totalSegs = offs[n];
    if (!totalSegs) return false;
    vertexCount = totalSegs * 2;

    auto stage = [&](const float* d, size_t count) {
        uint32_t h = createBufferRaw(count * 4 + 16, 1 | 2);
        writeBufferRaw(h, 0, d, count * 4);
        return h;
    };
    const uint32_t outBuf = createBufferRaw(size_t(vertexCount) * 8 + 16, 2 | 16);
    const uint32_t offBuf = createBufferRaw(offs.size() * 4 + 16, 1 | 2);
    writeBufferRaw(offBuf, 0, offs.data(), offs.size() * 4);

    PBarbsTess p{};
    p.xBuf = stage(x.data(), n);
    p.yBuf = stage(y.data(), n);
    p.uBuf = stage(u.data(), n);
    p.vBuf = stage(v.data(), n);
    p.offBuf = offBuf;
    p.outBuf = outBuf;
    p.n = uint32_t(n);
    p.flags = flip ? 1u : 0u;
    p.totalVerts = vertexCount;
    p.length = length;
    p.ubo = makeTransformUBO(t, rect, {});
    stream_.emit(Op::BarbsTess, p);
    segsOut = render::GpuBuf(outBuf);
    return true;
}

bool OpGpuServices::tripcolorTess(
    std::span<const float> xy, std::span<const uint32_t> tris,
    std::span<const float> tvals, std::span<const plot::Color> lut,
    uint32_t mode, float bx, float ax, float by, float ay,
    render::GpuBuf& soupOut, render::GpuBuf& countOut) {
    const uint32_t nTris = uint32_t(tris.size() / 3);
    const uint32_t nVals = uint32_t(tvals.size());
    if (!nTris || !nVals || lut.size() < 259) return false;
    const uint64_t maxVerts = uint64_t(nTris) * 3;
    if (maxVerts * 24 > (256ull << 20)) return false;

    auto stage = [&](const void* d, size_t bytes) {
        uint32_t h = createBufferRaw(bytes + 16, 1 | 2);
        writeBufferRaw(h, 0, d, bytes);
        return h;
    };
    const uint32_t soup = createBufferRaw(maxVerts * 24 + 16, 2 | 16);
    const uint32_t counter = createBufferRaw(16, 2 | 16 | 32);
    const uint32_t seed[4] = {0u, 1u, 0u, 0u};
    writeBufferRaw(counter, 0, seed, sizeof(seed));

    PTripcolorTess p{};
    p.xyBuf = stage(xy.data(), xy.size_bytes());
    p.trisBuf = stage(tris.data(), tris.size_bytes());
    p.zBuf = stage(tvals.data(), tvals.size_bytes());
    p.lutBuf = stage(lut.data(), lut.size_bytes());
    p.outBuf = soup; p.counterBuf = counter;
    p.nTris = nTris; p.mode = mode; p.maxVerts = uint32_t(maxVerts);
    p.bx = bx; p.ax = ax; p.by = by; p.ay = ay;
    stream_.emit(Op::TripcolorTess, p);
    soupOut = render::GpuBuf(soup);
    countOut = render::GpuBuf(counter);
    return true;
}

bool OpGpuServices::contourTessellate(
    std::span<const float> grid, uint32_t w, uint32_t h,
    std::span<const float> levels, std::span<const plot::Color> colors,
    float bx, float ax, float by, float ay, float lineWidth,
    std::span<const float> dashes,
    render::GpuBuf& soupOut, render::GpuBuf& countOut) {
    if (w < 2 || h < 2 || levels.empty() ||
        levels.size() != colors.size()) return false;
    // Upper bound on emitted segments: every (cell, level) may cross.
    // 6 vertices per segment, 6 floats per vertex.
    const uint64_t maxSegs = uint64_t(w - 1) * (h - 1) * levels.size();

    // A dashed level re-strokes each segment as a run of dashes, so the
    // soup needs `dashMul` slots per segment. Segments never exceed the
    // cell diagonal, so the longest possible dash run is bounded by
    // that diagonal over the dash period.
    uint32_t dashMul = 1;
    for (size_t i = 0; i < levels.size(); ++i) {
        const float on = i * 2 + 1 < dashes.size() ? dashes[i * 2] : 0.0f;
        const float off = i * 2 + 1 < dashes.size() ? dashes[i * 2 + 1] : 0.0f;
        if (on <= 0.0f) continue;
        const float period = std::max(on + off, 0.5f);
        const float diag = std::sqrt(ax * ax + ay * ay);
        dashMul = std::max(dashMul,
                           uint32_t(std::ceil(diag / period)) + 1u);
    }
    dashMul = std::min(dashMul, 64u);

    const uint64_t maxVerts = maxSegs * 6 * dashMul;
    // Budget guard: a soup beyond this is not worth the memory; the
    // caller falls back to the CPU stroker.
    constexpr uint64_t kSoupBudget = 256ull << 20;
    if (maxVerts * 24 > kSoupBudget) return false;

    auto stage = [&](const void* d, size_t bytes) {
        uint32_t handle = createBufferRaw(bytes + 16, 1 | 2);
        writeBufferRaw(handle, 0, d, bytes);
        return handle;
    };
    const uint32_t gridBuf = stage(grid.data(), grid.size_bytes());
    const uint32_t levelsBuf = stage(levels.data(), levels.size_bytes());
    // Colours go across as vec4f (the shader reads array<vec4f>).
    std::vector<float> rgba(colors.size() * 4);
    for (size_t i = 0; i < colors.size(); ++i) {
        rgba[i * 4 + 0] = colors[i].r;
        rgba[i * 4 + 1] = colors[i].g;
        rgba[i * 4 + 2] = colors[i].b;
        rgba[i * 4 + 3] = colors[i].a;
    }
    const uint32_t colBuf = stage(rgba.data(), rgba.size() * 4);

    // Per-level dash pattern: (on, off) pairs, on == 0 → solid.
    std::vector<float> dashPairs(levels.size() * 2, 0.0f);
    for (size_t i = 0; i < levels.size() && i * 2 + 1 < dashes.size(); ++i) {
        dashPairs[i * 2] = dashes[i * 2];
        dashPairs[i * 2 + 1] = dashes[i * 2 + 1];
    }
    const uint32_t dashBuf = stage(dashPairs.data(),
                                   dashPairs.size() * 4);

    const uint32_t soup = createBufferRaw(maxVerts * 24 + 16, 2 | 16);
    // Indirect draw arguments: {vertexCount, instanceCount, 0, 0}. The
    // compute bumps vertexCount; instanceCount must already be 1.
    const uint32_t counter = createBufferRaw(16, 2 | 16 | 32);
    const uint32_t seed[4] = {0u, 1u, 0u, 0u};
    writeBufferRaw(counter, 0, seed, sizeof(seed));

    PContourTess payload{};
    payload.gridBuf = gridBuf;
    payload.levelsBuf = levelsBuf;
    payload.colBuf = colBuf;
    payload.outBuf = soup;
    payload.counterBuf = counter;
    payload.gridW = w;
    payload.gridH = h;
    payload.nLevels = uint32_t(levels.size());
    payload.bx = bx; payload.ax = ax;
    payload.by = by; payload.ay = ay;
    payload.hwidth = lineWidth * 0.5f;
    payload.maxVerts = uint32_t(maxVerts);
    payload.dashBuf = dashBuf;
    payload.dashMul = dashMul;
    stream_.emit(Op::ContourTess, payload);
    soupOut = render::GpuBuf(soup);
    countOut = render::GpuBuf(counter);
    return true;
}

bool OpGpuServices::triContourTessellate(
    std::span<const float> xyz,
    std::span<const uint32_t> tris,
    std::span<const float> levels,
    std::span<const plot::Color> colors,
    float bx, float ax, float by, float ay, float lineWidth,
    std::span<const float> dashes, uint32_t mode,
    render::GpuBuf& soupOut, render::GpuBuf& countOut) {
    const uint32_t nTris = uint32_t(tris.size() / 3);
    const uint32_t nLv = mode == 1 && levels.size() > 0
        ? uint32_t(levels.size() - 1) : uint32_t(levels.size());
    if (!nTris || !nLv || xyz.size() < 9) return false;

    // Upper bound: mode 0 → one stroked segment per (tri, level) ×6
    // verts ×dashMul; mode 1 → S–H clip caps a band polygon at 5 verts
    // → 3 triangles = 9 verts per (tri, band).
    uint32_t dashMul = 1;
    if (mode == 0) {
        for (size_t i = 0; i < nLv; ++i) {
            const float on = i * 2 + 1 < dashes.size() ? dashes[i * 2] : 0.f;
            const float off = i * 2 + 1 < dashes.size() ? dashes[i * 2 + 1]
                                                        : 0.f;
            if (on <= 0.0f) continue;
            const float period = std::max(on + off, 0.5f);
            const float diag = std::sqrt(ax * ax + ay * ay) * 2.0f;
            dashMul = std::max(dashMul,
                               uint32_t(std::ceil(diag / period)) + 1u);
        }
        dashMul = std::min(dashMul, 64u);
    }
    const uint64_t per = mode == 1 ? 9 : 6 * dashMul;
    const uint64_t maxVerts = uint64_t(nTris) * nLv * per;
    constexpr uint64_t kSoupBudget = 256ull << 20;
    if (!maxVerts || maxVerts * 24 > kSoupBudget) return false;

    auto stage = [&](const void* d, size_t bytes) {
        uint32_t handle = createBufferRaw(bytes + 16, 1 | 2 | 16);
        writeBufferRaw(handle, 0, d, bytes);
        return handle;
    };
    const uint32_t xyzBuf = stage(xyz.data(), xyz.size_bytes());
    const uint32_t trisBuf = stage(tris.data(), tris.size_bytes());
    const uint32_t levelsBuf = stage(levels.data(), levels.size_bytes());
    std::vector<float> rgba(colors.size() * 4);
    for (size_t i = 0; i < colors.size(); ++i) {
        rgba[i * 4 + 0] = colors[i].r;
        rgba[i * 4 + 1] = colors[i].g;
        rgba[i * 4 + 2] = colors[i].b;
        rgba[i * 4 + 3] = colors[i].a;
    }
    const uint32_t colBuf = stage(rgba.data(), rgba.size() * 4);
    std::vector<float> dashPairs(nLv * 2, 0.0f);
    for (size_t i = 0; i < nLv && i * 2 + 1 < dashes.size(); ++i) {
        dashPairs[i * 2] = dashes[i * 2];
        dashPairs[i * 2 + 1] = dashes[i * 2 + 1];
    }
    const uint32_t dashBuf = stage(dashPairs.data(), dashPairs.size() * 4);
    const uint32_t soup = createBufferRaw(maxVerts * 24 + 16, 2 | 16);
    const uint32_t counter = createBufferRaw(16, 2 | 16 | 32);
    const uint32_t seed[4] = {0u, 1u, 0u, 0u};
    writeBufferRaw(counter, 0, seed, sizeof(seed));

    PTriContourTess p{};
    p.xyzBuf = xyzBuf; p.trisBuf = trisBuf;
    p.levelsBuf = levelsBuf; p.colBuf = colBuf;
    p.outBuf = soup; p.counterBuf = counter; p.dashBuf = dashBuf;
    p.nTris = nTris; p.nLevels = nLv;
    p.bx = bx; p.ax = ax; p.by = by; p.ay = ay;
    p.hwidth = lineWidth * 0.5f;
    p.mode = mode; p.maxVerts = uint32_t(maxVerts); p.dashMul = dashMul;
    stream_.emit(Op::TriContourTess, p);
    soupOut = render::GpuBuf(soup);
    countOut = render::GpuBuf(counter);
    return true;
}

} // namespace volcano::web

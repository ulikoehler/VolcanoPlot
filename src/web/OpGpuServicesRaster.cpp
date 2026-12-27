// src/web/OpGpuServicesRaster.cpp — GpuServices raster/mask/image ops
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

// ── GPU raster / mask / image ops ───────────────────────────────

bool OpGpuServices::scatterSplat(
    std::span<const float> xy, uint32_t w, uint32_t h,
    float bx, float ax, float by, float ay, float radius, float maxDensity,
    const plot::Colormap& cmap, render::GpuTex& densTexOut,
    render::GpuTex& cmapTexOut) {
    const uint32_t n = uint32_t(xy.size() / 2);
    if (!n || !w || !h) return false;
    // Row padding: copyBufferToTexture wants 256-byte rows.
    const uint32_t rowStride = ((w * 4 + 255u) / 256u) * 256u / 4u;

    const uint32_t xyBuf = createBufferRaw(xy.size_bytes() + 16, 1 | 2);
    writeBufferRaw(xyBuf, 0, xy.data(), xy.size_bytes());
    const uint32_t densBuf = createBufferRaw(size_t(w) * h * 4 + 16, 2 | 16);
    const uint32_t packBuf = createBufferRaw(
        size_t(rowStride) * h * 4 + 16, 2 | 16);

    const uint32_t densTex = createTextureRaw(w, h, 2);   // r32float
    const uint32_t cmapTex = createTextureRaw(256, 1, 1); // rgba8 LUT
    std::vector<uint8_t> lut(256 * 4);
    for (uint32_t i = 0; i < 256; ++i) {
        auto c = cmap.sample(i / 255.0f);
        lut[i * 4 + 0] = uint8_t(c.r * 255.0f);
        lut[i * 4 + 1] = uint8_t(c.g * 255.0f);
        lut[i * 4 + 2] = uint8_t(c.b * 255.0f);
        lut[i * 4 + 3] = uint8_t(c.a * 255.0f);
    }
    writeTextureRaw(cmapTex, 0, 0, 256, 1, lut.data(), lut.size());

    PScatterSplat p{};
    p.xyBuf = xyBuf; p.densBuf = densBuf; p.packBuf = packBuf; p.n = n;
    p.W = w; p.H = h; p.rowStride = rowStride; p.tex = densTex;
    p.bx = bx; p.ax = ax; p.by = by; p.ay = ay;
    p.radius = radius; p.maxDensity = maxDensity;
    stream_.emit(Op::ScatterSplat, p);
    densTexOut = render::GpuTex(densTex);
    cmapTexOut = render::GpuTex(cmapTex);
    return true;
}

bool OpGpuServices::polyFillMask(
    std::span<const std::vector<plot::Point2D>> rings, plot::Color face,
    plot::Extent2D res, render::GpuTex& maskOut, plot::Rect2D& rectOut) {
    size_t nPts = 0;
    size_t nVerts = 0;
    for (const auto& r : rings) {
        if (r.size() < 3) continue;
        nPts += r.size();
        nVerts += r.size();
    }
    // Below the threshold the ear-clip is cheaper than a dispatch pair.
    if (nVerts <= 512 || !nPts) return false;

    float mnx = 1e30f, mny = 1e30f, mxx = -1e30f, mxy = -1e30f;
    for (const auto& r : rings) {
        if (r.size() < 3) continue;
        for (const auto& p : r) {
            if (!std::isfinite(p.x) || !std::isfinite(p.y)) return false;
            mnx = std::min(mnx, p.x); mxx = std::max(mxx, p.x);
            mny = std::min(mny, p.y); mxy = std::max(mxy, p.y);
        }
    }
    const int x0 = std::max(int(std::floor(mnx)) - 1, 0);
    const int y0 = std::max(int(std::floor(mny)) - 1, 0);
    const int x1 = std::min(int(std::ceil(mxx)) + 1, int(res.width));
    const int y1 = std::min(int(std::ceil(mxy)) + 1, int(res.height));
    const int W = x1 - x0, H = y1 - y0;
    if (W <= 0 || H <= 0) return false;
    if (uint64_t(W) * uint64_t(H) > (4u << 20)) return false;   // >4M texels

    // Rings in mask-local pixels; the edge pass walks each ring's
    // closing segment, so the offsets carry nRings+1 entries.
    std::vector<float> pts;
    std::vector<uint32_t> offs;
    pts.reserve(nPts * 2);
    offs.reserve(rings.size() + 1);
    for (const auto& r : rings) {
        if (r.size() < 3) continue;
        offs.push_back(uint32_t(pts.size() / 2));
        for (const auto& p : r)
            { pts.push_back(p.x - float(x0)); pts.push_back(p.y - float(y0)); }
    }
    offs.push_back(uint32_t(pts.size() / 2));
    const uint32_t nRings = uint32_t(offs.size() - 1);
    if (!nRings) return false;
    const uint32_t nRealPts = uint32_t(pts.size() / 2);

    // rgba8 rows must be 256-byte aligned for copyBufferToTexture.
    const uint32_t rowStride = (uint32_t(W) * 4u + 255u) & ~255u;
    const uint32_t tex = createTextureRaw(uint32_t(W), uint32_t(H), 1);

    auto stage = [&](const void* d, size_t bytes) {
        uint32_t h = createBufferRaw(bytes + 16, 1 | 2);
        writeBufferRaw(h, 0, d, bytes);
        return h;
    };
    const uint32_t ptsBuf = stage(pts.data(), pts.size() * 4);
    const uint32_t offBuf = stage(offs.data(), offs.size() * 4);
    // The scan pass writes every texel, so neither buffer needs seeding.
    const uint32_t deltaBuf = createBufferRaw(size_t(W) * H * 4 + 16, 2 | 16);
    const uint32_t maskBuf = createBufferRaw(
        size_t(rowStride) * H + 16, 2 | 16);

    PPolyFillMask p{};
    p.ringPts = ptsBuf; p.ringOffs = offBuf;
    p.deltaBuf = deltaBuf; p.maskBuf = maskBuf; p.tex = tex;
    p.nPts = nRealPts; p.nRings = nRings;
    p.W = uint32_t(W); p.H = uint32_t(H); p.rowStride = rowStride;
    p.r = face.r; p.g = face.g; p.b = face.b; p.a = face.a;
    stream_.emit(Op::PolyFillMask, p);
    maskOut = render::GpuTex(tex);
    rectOut = plot::Rect2D{int32_t(x0), int32_t(y0),
                           uint32_t(W), uint32_t(H)};
    return true;
}

bool OpGpuServices::drawImageTex(render::Cmd& cmd, plot::Rect2D rect,
                                 const void* t, render::GpuTex grid,
                                 render::GpuTex cmap,
                                 const float params[8]) {
    const auto& xf = *static_cast<const plot::Transform2D*>(t);
    PDrawImage p{toF(rect), makeTransformUBO(xf, rect, {}),
                 uint32_t(grid), uint32_t(cmap),
                 {params[0], params[1], params[2], params[3],
                  params[4], params[5], params[6], params[7]}};
    ops(cmd).emit(Op::DrawImage, p);
    return true;
}

} // namespace volcano::web

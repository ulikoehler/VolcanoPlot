// src/web/OpGpuServicesStream.cpp — GpuServices stream/vector-field ops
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
#include "OpGpuServicesInternal.hpp"

namespace volcano::web {

// ── GPU stream / vector-field ops ───────────────────────────────

bool OpGpuServices::streamlines(
    std::span<const float> gridU, std::span<const float> gridV,
    uint32_t w, uint32_t h, float xMin, float xSpan, float yMin,
    float ySpan, std::span<const float> seeds, float stepSize,
    uint32_t maxPoints, bool brokenStreamlines,
    std::vector<float>& outPts, std::vector<uint32_t>& outCnt) {
    const uint32_t nSeeds = uint32_t(seeds.size() / 2);
    if (nSeeds == 0 || w < 2 || h < 2 || !maxPoints ||
        gridU.size() < size_t(w) * h || gridV.size() < size_t(w) * h)
        return false;

    auto sameReq = [&] {
        return sl_.nSeeds == nSeeds && sl_.w == w && sl_.h == h &&
               sl_.maxPoints == maxPoints &&
               sl_.broken == brokenStreamlines &&
               sl_.stepSize == stepSize && sl_.xMin == xMin &&
               sl_.xSpan == xSpan && sl_.yMin == yMin && sl_.ySpan == ySpan &&
               sl_.seedFp == fpFloats(seeds);
    };
    if (sameReq() && sl_.slot && mailboxReady(sl_.slot)) {
        auto bytes = mailboxTake(sl_.slot);
        const size_t cntBytes = size_t(nSeeds) * 2 * sizeof(uint32_t);
        const size_t ptBytes =
            size_t(nSeeds) * 2 * maxPoints * 2 * sizeof(float);
        if (bytes.size() < cntBytes + ptBytes) return false;
        outCnt.resize(size_t(nSeeds) * 2);
        std::memcpy(outCnt.data(), bytes.data(), cntBytes);
        outPts.resize(size_t(nSeeds) * 2 * maxPoints * 2);
        std::memcpy(outPts.data(), bytes.data() + cntBytes, ptBytes);
        return true;
    }
    if (sameReq() && sl_.slot) return false;   // still in flight

    const uint32_t uBuf = createBufferRaw(gridU.size_bytes() + 16, 1 | 2);
    writeBufferRaw(uBuf, 0, gridU.data(), gridU.size_bytes());
    const uint32_t vBuf = createBufferRaw(gridV.size_bytes() + 16, 1 | 2);
    writeBufferRaw(vBuf, 0, gridV.data(), gridV.size_bytes());
    const uint32_t seedBuf = createBufferRaw(seeds.size_bytes() + 16, 1 | 2);
    writeBufferRaw(seedBuf, 0, seeds.data(), seeds.size_bytes());
    const uint32_t pts = createBufferRaw(
        size_t(nSeeds) * 2 * maxPoints * 2 * sizeof(float) + 16, 2 | 16);
    const uint32_t cnt = createBufferRaw(size_t(nSeeds) * 2 * 4 + 16,
                                         2 | 16);
    sl_ = StreamReq{nSeeds, w, h, maxPoints, brokenStreamlines, stepSize,
                    xMin, xSpan, yMin, ySpan, fpFloats(seeds),
                    allocMailbox()};
    stream_.emit(Op::Streamlines,
                 PStreamlines{uBuf, vBuf, seedBuf, pts, cnt, w, h,
                              maxPoints, brokenStreamlines ? 1u : 0u,
                              nSeeds, xMin, xSpan, yMin, ySpan, stepSize,
                              sl_.slot});
    return false;
}

bool OpGpuServices::fillBetweenTess(
    std::span<const float> x, std::span<const float> y1,
    std::span<const float> y2, std::span<const uint32_t> mask,
    bool interpolate, float bx, float ax, float by, float ay,
    plot::Color color, render::GpuBuf& soupOut, render::GpuBuf& countOut) {
    const size_t n = std::min({x.size(), y1.size(), y2.size()});
    if (n < 2 || mask.size() < n) return false;
    // One quad per segment, plus one boundary triangle per masked run
    // edge — 9 verts per segment is a safe upper bound.
    const uint64_t maxVerts = uint64_t(n - 1) * 9;
    if (maxVerts * 24 > (256ull << 20)) return false;

    auto stage = [&](const void* d, size_t bytes) {
        const uint32_t handle = createBufferRaw(bytes + 16, 1 | 2 | 16);
        writeBufferRaw(handle, 0, d, bytes);
        return handle;
    };
    const uint32_t xBuf = stage(x.data(), n * sizeof(float));
    const uint32_t y1Buf = stage(y1.data(), n * sizeof(float));
    const uint32_t y2Buf = stage(y2.data(), n * sizeof(float));
    const uint32_t maskBuf = stage(mask.data(), n * sizeof(uint32_t));
    const uint32_t soup = createBufferRaw(maxVerts * 24 + 16, 2 | 16);
    const uint32_t counter = createBufferRaw(16, 2 | 16 | 32);
    const uint32_t seed[4] = {0u, 1u, 0u, 0u};
    writeBufferRaw(counter, 0, seed, sizeof(seed));

    PFillBetweenTess p{};
    p.xBuf = xBuf; p.y1Buf = y1Buf; p.y2Buf = y2Buf; p.maskBuf = maskBuf;
    p.outBuf = soup; p.counterBuf = counter;
    p.n = uint32_t(n);
    p.flags = interpolate ? 1u : 0u;
    p.maxVerts = uint32_t(maxVerts);
    p.bx = bx; p.ax = ax; p.by = by; p.ay = ay;
    p.r = color.r; p.g = color.g; p.b = color.b; p.a = color.a;
    stream_.emit(Op::FillBetweenTess, p);
    soupOut = render::GpuBuf(soup);
    countOut = render::GpuBuf(counter);
    return true;
}

bool OpGpuServices::quiverHeads(
    std::span<const float> segsPx,
    uint32_t mode, float hw2, float hl, float hal, plot::Color color,
    render::GpuBuf& soupOut, render::GpuBuf& countOut) {
    const uint32_t n = uint32_t(segsPx.size() / 4);
    if (!n) return false;
    const uint32_t perArrow = mode == 1 ? 6u : 3u;
    const uint64_t maxVerts = uint64_t(n) * perArrow;
    if (maxVerts * 24 > (256ull << 20)) return false;

    const uint32_t segBuf = createBufferRaw(segsPx.size_bytes() + 16,
                                            1 | 2 | 16);
    writeBufferRaw(segBuf, 0, segsPx.data(), segsPx.size_bytes());
    const uint32_t soup = createBufferRaw(maxVerts * 24 + 16, 2 | 16);
    const uint32_t counter = createBufferRaw(16, 2 | 16 | 32);
    const uint32_t seed[4] = {0u, 1u, 0u, 0u};
    writeBufferRaw(counter, 0, seed, sizeof(seed));

    PQuiverTess p{};
    p.segBuf = segBuf; p.outBuf = soup; p.counterBuf = counter;
    p.n = n; p.mode = mode; p.maxVerts = uint32_t(maxVerts);
    p.hw2 = hw2; p.hl = hl; p.hal = hal;
    p.r = color.r; p.g = color.g; p.b = color.b; p.a = color.a;
    stream_.emit(Op::QuiverTess, p);
    soupOut = render::GpuBuf(soup);
    countOut = render::GpuBuf(counter);
    return true;
}

bool OpGpuServices::pcmTessellate(std::span<const float> x,
                                  std::span<const float> y,
                                  std::span<const float> t,
                                  std::span<const plot::Color> lut,
                                  uint32_t nCols, uint32_t nRows,
                                  bool gouraud, uint32_t flags,
                                  render::GpuBuf& posOut,
                                  render::GpuBuf& colOut) {
    const uint32_t cells = gouraud ? (nCols - 1) * (nRows - 1)
                                   : nCols * nRows;
    const uint32_t vertsPerCell = gouraud ? 12 : 6;
    const uint64_t nVerts = uint64_t(cells) * vertsPerCell;
    if (cells == 0 || nVerts > (1ull << 31)) return false;
    auto stage = [&](const void* d, size_t bytes) {
        uint32_t h = createBufferRaw(bytes + 16, 1 | 2);
        writeBufferRaw(h, 0, d, bytes);
        return h;
    };
    PPcmTess p{
        .xBuf = stage(x.data(), x.size_bytes()),
        .yBuf = stage(y.data(), y.size_bytes()),
        .tBuf = stage(t.data(), t.size_bytes()),
        .lutBuf = stage(lut.data(), lut.size_bytes()),
        .posBuf = createBufferRaw(nVerts * 8 + 16, 1 | 2),
        .colBuf = createBufferRaw(nVerts * 16 + 16, 1 | 2),
        .nCols = nCols, .nRows = nRows,
        .gouraud = uint32_t(gouraud), .flags = flags,
    };
    stream_.emit(Op::PcmTess, p);
    posOut = render::GpuBuf(p.posBuf);
    colOut = render::GpuBuf(p.colBuf);
    return true;
}

} // namespace volcano::web

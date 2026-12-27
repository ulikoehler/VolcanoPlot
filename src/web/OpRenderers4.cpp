// src/web/OpRenderers4.cpp — grid3D stub + op text renderer (v1 stub)
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include "OpGpuServices.hpp"
#include "OpCmd.hpp"
#include "OpPayloads.hpp"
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

#include <volcano/render/Grid3DRenderer.hpp>

#include <array>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <mutex>
#include <unordered_set>
#include <utility>
#include <vector>

// glyb headers don't include their own std deps — satisfy them first,
// in the same order as src/text/TextRenderer.cpp.
#include "binpack.h"
#include "utf8.h"
#include "image.h"
#include "draw.h"
#include "font.h"  // glyb font_face::font_id for glyph op records
#include "glyph.h" // font_atlas (loadedFromDisk/save) for atlas persist

namespace volcano::web {

using render::Cmd;
using namespace plot;

// ═══ OpGrid3DRenderer — ray-cast grid planes → DrawGrid3D op ════════
// The 44-float block mirrors Grid3DRendererVk::draw's push constants
// verbatim; the WGSL shader does the same plane-intersect math.

namespace {
/// 4x4 row-major inverse via Gauss-Jordan (same as Grid3DRenderer.cpp).
std::array<float, 16> mat4Inverse(const std::array<float, 16>& m) {
    std::array<float, 32> aug;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            aug[i * 8 + j] = m[i * 4 + j];
            aug[i * 8 + 4 + j] = (i == j) ? 1.0f : 0.0f;
        }
    for (int col = 0; col < 4; ++col) {
        int pivot = col;
        float maxVal = std::abs(aug[col * 8 + col]);
        for (int row = col + 1; row < 4; ++row)
            if (std::abs(aug[row * 8 + col]) > maxVal) {
                maxVal = std::abs(aug[row * 8 + col]); pivot = row;
            }
        if (maxVal < 1e-30f) return {};
        if (pivot != col)
            for (int j = 0; j < 8; ++j)
                std::swap(aug[col * 8 + j], aug[pivot * 8 + j]);
        const float piv = aug[col * 8 + col];
        for (int j = 0; j < 8; ++j) aug[col * 8 + j] /= piv;
        for (int row = 0; row < 4; ++row) {
            if (row == col) continue;
            const float f = aug[row * 8 + col];
            for (int j = 0; j < 8; ++j) aug[row * 8 + j] -= f * aug[col * 8 + j];
        }
    }
    std::array<float, 16> inv{};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) inv[i * 4 + j] = aug[i * 8 + 4 + j];
    return inv;
}
} // namespace

class OpGrid3DRenderer final : public render::Grid3DRenderer {
public:
    explicit OpGrid3DRenderer(OpGpuServices&) {}
    void draw(Cmd& cmd, Rect2D rect, const Viewport& viewport,
              const Camera3D& camera,
              const render::Grid3DStyle& style) const override {
        PDrawGrid3D p{};
        p.clip = toF(rect);
        float* pc = p.pc;
        pc[0] = float(rect.x); pc[1] = float(rect.y);
        pc[2] = float(rect.width); pc[3] = float(rect.height);
        pc[4] = viewport.x.min; pc[5] = viewport.x.min;
        pc[6] = viewport.x.span(); pc[7] = 0;
        pc[8] = viewport.y.min; pc[9] = viewport.y.min;
        pc[10] = viewport.y.span(); pc[11] = 0;
        pc[12] = viewport.z.min; pc[13] = viewport.z.min;
        pc[14] = viewport.z.span(); pc[15] = 0;
        pc[16] = style.color.r; pc[17] = style.color.g;
        pc[18] = style.color.b; pc[19] = style.color.a;
        pc[20] = style.floorXZ ? 1.f : 0.f;
        pc[21] = style.backWallXY ? 1.f : 0.f;
        pc[22] = style.sideWallYZ ? 1.f : 0.f;
        pc[23] = style.step;
        const auto inv = mat4Inverse(camera.viewProjection());
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                pc[24 + i * 4 + j] = inv[i * 4 + j];
        pc[40] = camera.eye.x; pc[41] = camera.eye.y;
        pc[42] = camera.eye.z; pc[43] = 0;
        ops(cmd).emit(Op::DrawGrid3D, p);
    }
};

// ═══ OpTextRenderer ══════════════════════════════════════════════════
// glyb CPU shaping/rasterization (shared base) → atlas bitmap via
// WriteTexture → triangle-soup quads via DrawTextQuads. The atlas is
// grayscale under Emscripten (depth 1 → r8unorm); lazy glyph growth
// re-uploads the bitmap, and dimension changes re-create the texture.

class OpTextRenderer final : public text::TextRenderer {
public:
    explicit OpTextRenderer(OpGpuServices& s) : s_(&s) {
        initFonts();
        // GlyphRun capture feeds the SVG-only DrawTextGlyphs op;
        // the quad path is unaffected.
        setCollectGlyphRuns(true);
    }

    void prepareAtlasGpu() override {
        prepareAtlasGlyphs();
        uploadAtlas();
        atlasDirty_ = false;
        // Persist a freshly generated MSDF atlas to the IDBFS cache so
        // the next session skips msdfgen entirely (native does the same
        // via $XDG_CACHE_HOME/glyb). Saved once per session; atlases
        // restored from the cache aren't re-saved.
        if (!atlasSaved_ && fontManager_->msdf_enabled && fontFace_) {
            atlasSaved_ = true;
            if (auto* atlas = fontManager_->getCurrentAtlas(fontFace_);
                atlas && !atlas->loadedFromDisk) {
                atlas->save(fontManager_.get(), fontFace_);
                // Flush the IDBFS mount to IndexedDB (no-op when the
                // cache isn't mounted).
                EM_ASM(if (typeof FS !== 'undefined') FS.syncfs(false, function(){}));
            }
        }
    }
    void resetScratch() override { emittedOutlines_.clear(); }
    void syncAtlas() override {
        if (!atlasDirty_) return;
        uploadAtlas();
        atlasDirty_ = false;
    }

    void draw(render::Cmd& cmd, Rect2D rect, std::string_view text,
              float x, float y, Color color, float scale, float rotation,
              HAlign lineAlign, font_face* face) override {
        uint32_t rgba = (uint32_t(color.r * 255) << 24) |
                        (uint32_t(color.g * 255) << 16) |
                        (uint32_t(color.b * 255) << 8)  |
                        (uint32_t(color.a * 255));
        if (!shapeText(text, x, y, rgba, lineAlign, face)) return;

        float cosR = std::cos(rotation) * scale;
        float sinR = std::sin(rotation) * scale;

        // Vector glyph records for SVG export — emitted even when the
        // raster atlas is missing (vector text needs no atlas).
        if (!glyphRuns_.empty()) emitGlyphOps(cmd, rect, x, y, cosR, sinR);

        // New glyphs leave atlasDirty_ set; Renderer::renderFrame calls
        // syncAtlas() and repaints (same protocol as the Vulkan impl).
        if (!atlasTex_) return;

        // Expand indexed quads → triangle soup of 32 B records
        // {x, y, u, v, r, g, b, a}, applying scale+rotation about (x, y).
        auto verts = batchVertices();
        auto idx = batchIndices();
        quads_.clear();
        quads_.reserve(idx.size() * 8);
        for (uint32_t i : idx) {
            const GlyphVert& sv = verts[i];
            float dx = sv.px - x, dy = sv.py - y;
            quads_.push_back(x + dx * cosR - dy * sinR);
            quads_.push_back(y + dx * sinR + dy * cosR);
            quads_.push_back(sv.u);
            quads_.push_back(sv.v);
            uint32_t c = sv.color;
            quads_.push_back(((c >> 24) & 0xff) / 255.0f);
            quads_.push_back(((c >> 16) & 0xff) / 255.0f);
            quads_.push_back(((c >> 8) & 0xff) / 255.0f);
            quads_.push_back((c & 0xff) / 255.0f);
        }

        PDrawTextQuads p{toF(rect), atlasTex_,
                         ops(cmd).arenaCopy(
                             std::span<const float>{quads_})};
        ops(cmd).emit(Op::DrawTextQuads, p);
    }

private:
    /// Emit GlyphOutlines (new unique outlines only, deduped per frame
    /// via resetScratch) + DrawTextGlyphs for the last shapeText().
    void emitGlyphOps(Cmd& cmd, Rect2D rect, float ax, float ay,
                      float cosR, float sinR) {
        // Collect outlines not yet emitted this frame.
        struct Pending { uint32_t fontId, glyph; font_face* face; };
        std::vector<Pending> pending;
        for (const auto& g : glyphRuns_) {
            uint32_t fid = g.face ? uint32_t(g.face->font_id) : 0;
            uint64_t key = (uint64_t(fid) << 32) | g.glyph;
            if (emittedOutlines_.insert(key).second)
                pending.push_back({fid, g.glyph, g.face});
        }
        if (!pending.empty()) {
            // Resolve path strings first so the blob count is exact.
            struct PathRec { uint32_t fontId, glyph; std::string d; };
            std::vector<PathRec> paths;
            paths.reserve(pending.size());
            std::string tmp;
            for (const auto& pd : pending)
                if (glyphOutlinePath(pd.face, pd.glyph, tmp) && !tmp.empty())
                    paths.push_back({pd.fontId, pd.glyph, tmp});
            if (!paths.empty()) {
                outlineBlob_.clear();
                auto put32 = [this](uint32_t v) {
                    for (int i = 0; i < 4; ++i)
                        outlineBlob_.push_back(char(v >> (8 * i)));
                };
                put32(uint32_t(paths.size()));
                for (const auto& pr : paths) {
                    put32(pr.fontId);
                    put32(pr.glyph);
                    put32(uint32_t(pr.d.size()));
                    outlineBlob_.append(pr.d);
                }
                PGlyphOutlines gp{ops(cmd).arenaCopy(
                    outlineBlob_.data(), outlineBlob_.size())};
                ops(cmd).emit(Op::GlyphOutlines, gp);
            }
        }

        glyphRunsOut_.clear();
        glyphRunsOut_.reserve(glyphRuns_.size());
        for (const auto& g : glyphRuns_)
            glyphRunsOut_.push_back(
                {g.ox, g.oy, g.face ? uint32_t(g.face->font_id) : 0,
                 g.glyph, g.rgba, 0});
        PDrawTextGlyphs p{toF(rect), ax, ay, cosR, sinR,
                          ops(cmd).arenaCopy(
                              std::span<const PGlyphRun>{glyphRunsOut_})};
        ops(cmd).emit(Op::DrawTextGlyphs, p);
    }

    void uploadAtlas() {
        int w, h, depth;
        const void* px = atlasPixels(w, h, depth);
        if (!px) return;
        if (atlasTex_ && (w != atlasW_ || h != atlasH_)) {
            s_->releaseTexture(atlasTex_);
            atlasTex_ = 0;
        }
        if (!atlasTex_) {
            // fmt: 0 = r8unorm gray, 1 = rgba8unorm color bitmap,
            // 3 = rgba8unorm MSDF (median-of-3 in the text shader).
            const uint8_t fmt = depth == 1 ? 0 :
                fontManager_->color_enabled ? 1 :
                fontManager_->msdf_enabled ? 3 : 1;
            atlasTex_ = s_->createTextureRaw(uint32_t(w), uint32_t(h), fmt);
            atlasW_ = w; atlasH_ = h;
        }
        s_->writeTextureRaw(atlasTex_, 0, 0, uint32_t(w), uint32_t(h),
                            px, size_t(w) * size_t(h) * size_t(depth));
    }

    OpGpuServices* s_;
    uint32_t atlasTex_ = 0;
    int atlasW_ = 0, atlasH_ = 0;
    bool atlasSaved_ = false;
    std::vector<float> quads_;
    std::vector<PGlyphRun> glyphRunsOut_;
    std::string outlineBlob_;
    /// (fontId << 32 | glyphIndex) outlines already emitted this frame.
    std::unordered_set<uint64_t> emittedOutlines_;
};

namespace op {
std::unique_ptr<render::Grid3DRenderer>
    makeGrid3D(OpGpuServices& s) {
    return std::make_unique<OpGrid3DRenderer>(s);
}
std::unique_ptr<text::TextRenderer>
    makeText(OpGpuServices& s) {
    return std::make_unique<OpTextRenderer>(s);
}
} // namespace op

} // namespace volcano::web

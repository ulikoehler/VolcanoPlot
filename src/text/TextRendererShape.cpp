// volcano/text/TextRenderer.cpp — glyb-based bitmap atlas text renderer
#include "volcano/text/TextRenderer.hpp"
#ifndef VOLCANO_WEB
#include "../render/VkFactory.hpp"
#include "../render/VulkanGpuServices.hpp"
#include <volcano/core/PipelineCache.hpp>
#include <volcano/core/DescriptorPool.hpp>
#include <volcano/core/Image.hpp>
#include <volcano/core/Buffer.hpp>
#include <volcano/core/ShaderModule.hpp>
#include <volcano/core/CommandBuffer.hpp>
#endif

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <format>
#include <string>
#include <vector>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H
#include FT_TRUETYPE_IDS_H
#include <hb.h>

// glyb headers (must be included in dependency order — glyb headers
// don't include their own dependencies)
#include "binpack.h"
#include "utf8.h"
#include "image.h"
#include "draw.h"
#include "font.h"
#include "glyph.h"

namespace volcano::text {

namespace {
/// Does `face` provide a glyph for `cp`?
bool faceCovers(font_face* face, uint32_t cp) {
    auto* ft = static_cast<font_face_ft*>(face);
    return ft && ft->ftface && FT_Get_Char_Index(ft->ftface, cp) != 0;
}

/// Pick the face covering `cp`: primary → fallback → primary (.notdef).
font_face* faceFor(font_face* primary, font_face* fallback, uint32_t cp) {
    if (faceCovers(primary, cp)) return primary;
    if (faceCovers(fallback, cp)) return fallback;
    return primary;
}
/// A maximal byte-range of text sharing one font face.
struct FontRun { size_t start; size_t len; font_face* face; };

/// Split a UTF-8 line into runs by covering face. Neutral codepoints
/// (space, ASCII punctuation) extend the current run rather than
/// splitting it — keeps "abc 中" to two runs instead of three.
std::vector<FontRun> splitFontRuns(std::string_view line,
                                   font_face* primary,
                                   font_face* fallback) {
    std::vector<FontRun> runs;
    size_t i = 0;
    while (i < line.size()) {
        auto uc = utf8_to_utf32_code(line.data() + i);
        if (uc.len <= 0) break;
        uint32_t cp = static_cast<uint32_t>(uc.code);
        font_face* f = faceFor(primary, fallback, cp);
        bool neutral = cp == ' ' ||
            (cp < 0x80 && std::ispunct(static_cast<unsigned char>(cp)));
        if (!runs.empty() && (neutral || f == runs.back().face)) {
            runs.back().len += size_t(uc.len);
        } else {
            runs.push_back({i, size_t(uc.len), f});
        }
        i += size_t(uc.len);
    }
    return runs;
}

/// Advance (in pixels) of a single-face run shaped at `fontSize`.
/// Positive even for RTL runs — direction only affects glyph order.
float runAdvance(text_shaper* shaper, font_face* face,
                 std::string_view text, int fontSize) {
    std::vector<glyph_shape> shapes;
    text_segment seg(std::string(text), "en", face, fontSize, 0, 0, 0);
    shaper->shape(shapes, seg);
    float adv = 0.0f;
    for (const auto& s : shapes) adv += s.x_advance / 64.0f;
    return std::abs(adv);
}

/// Shape `text` with `face` and render into `batch`. `penX` is the
/// run's left edge in screen pixels — for RTL runs (negative advance)
/// the glyph origin is placed at the run's right edge. Returns the
/// run's advance (always positive). When `runs` is non-null, one
/// GlyphRun per shaped glyph is appended (pen origin mirroring
/// text_renderer_ft::render's dx/dy accumulation).
float shapeAndRenderRun(text_shaper* shaper, text_renderer_ft* renderer,
                        draw_list& batch, font_face* face,
                        std::string_view text, int fontSize,
                        float penX, float y, uint32_t rgba,
                        std::vector<GlyphRun>* runs) {
    std::vector<glyph_shape> shapes;
    text_segment seg(std::string(text), "en", face, fontSize,
                     penX, y, rgba);
    shaper->shape(shapes, seg);
    float adv = 0.0f;
    for (const auto& s : shapes) adv += s.x_advance / 64.0f;
    if (adv < 0.0f) seg.x = penX - adv;  // RTL: origin at right edge
    if (runs) {
        float dx = 0.0f, dy = 0.0f;
        for (const auto& s : shapes) {
            runs->push_back({seg.x + dx + s.x_offset / 64.0f,
                             seg.y + dy + s.y_offset / 64.0f,
                             s.glyph, face, rgba});
            dx += s.x_advance / 64.0f;
            dy += s.y_advance / 64.0f;
        }
    }
    renderer->render(batch, shapes, seg);
    return std::abs(adv);
}
} // namespace

// The atlas always stores glyphs rasterized at this fixed reference size;
// draw()/measureText() scale vertex positions and metrics from it. This
// keeps every glyph valid at every render scale (the one atlas upload
// covers all sizes).
static constexpr int kRefFontSize = int(16.0f * 64.0f);  // 16px, 26.6

float TextRenderer::lineHeight(float scale) {
    if (!fontFace_) return 16.0f * scale;
    auto* ftface = static_cast<font_face_ft*>(fontFace_);
    auto* m = ftface->get_metrics(kRefFontSize);
    float h = m->height / 64.0f;
    return (h > 0.0f ? h : 19.2f) * scale;
}

std::pair<float, float>
TextRenderer::fontTypoExtents(float scale, font_face* face) {
    font_face* primary = face ? face : fontFace_;
    if (!primary) return {0.0f, 0.0f};
    auto* ftface = static_cast<font_face_ft*>(primary)->ftface;
    float asc = 0.0f, desc = 0.0f;
    if (auto* os2 = static_cast<const TT_OS2*>(
            FT_Get_Sfnt_Table(ftface, FT_SFNT_OS2))) {
        const float upem = float(ftface->units_per_EM);
        if (upem > 0.0f) {
            asc = float(os2->sTypoAscender) / upem;
            desc = -float(os2->sTypoDescender) / upem;
        }
    }
    if (asc <= 0.0f || desc <= 0.0f) {
        auto* m = static_cast<font_face_ft*>(primary)
                      ->get_metrics(kRefFontSize);
        asc = m->ascender / 64.0f / 16.0f;
        desc = -m->descender / 64.0f / 16.0f;
    }
    // Fractions of em → pixels at the 16px reference, then user scale.
    return {asc * 16.0f * scale, desc * 16.0f * scale};
}

TextRenderer::TextMetrics
TextRenderer::measureText(std::string_view text, float scale,
                          font_face* face) {
    font_face* primary = face ? face : fontFace_;
    if (!primary || text.empty()) return {0, 0, 0};
    auto* ftface = static_cast<font_face_ft*>(primary);
    auto* m = ftface->get_metrics(kRefFontSize);
    float ascent = m->ascender / 64.0f;
    float descent = -m->descender / 64.0f;  // descender is negative
    float lineH = lineHeight(1.0f);

    float maxWidth = 0.0f;
    int lines = 0;
    size_t start = 0;
    while (true) {
        size_t nl = text.find('\n', start);
        auto line = text.substr(start, nl == std::string_view::npos
                                        ? nl : nl - start);
        ++lines;
        if (!line.empty()) {
            float width = 0.0f;
            for (const auto& r : splitFontRuns(line, primary, fallbackFace_))
                width += runAdvance(shaper_.get(), r.face,
                                    line.substr(r.start, r.len), kRefFontSize);
            maxWidth = std::max(maxWidth, width);
        }
        if (nl == std::string_view::npos) break;
        start = nl + 1;
    }
    float height = ascent + descent + (lines - 1) * lineH;
    return {maxWidth * scale, height * scale, ascent * scale,
            (lines - 1) * lineH * scale};
}

/// Prerender the ASCII + math-symbol charset so common text is already
/// in the atlas before the first frame. Extended-script glyphs (CJK,
/// Arabic, …) are still rasterized lazily on first use — draw() marks
/// the atlas dirty and the renderer re-uploads between frames.
void TextRenderer::prepareAtlasGlyphs() {

    // Pre-render common characters to populate the atlas: ASCII plus the
    // Greek letters, math symbols, and combining accents emitted by the
    // MathText engine (the GPU atlas texture is uploaded once, so all
    // needed glyphs must be rasterized here).
    auto* batch = static_cast<draw_list*>(batch_);
    std::string charset;
    for (char c = 32; c < 127; ++c) charset.push_back(c);
    charset += "αβγδϵεζηθϑικλμνξπϖρϱσςτυϕφχψω"
               "ΓΔΘΛΞΠΣΥΦΨΩ"
               "×÷±∓⋅⋯…≤≥≠≈≃≅≡∼∝≪≫∈∉∋⊂⊃⊆⊇∪∩∖∅∀∃∄¬∧∨"
               "→←⇒⇐↔⇔↦↑↓∑∏∐∫∬∭∮⋃⋂⨁⨂⨀⨄⨆⋁⋀∂∇∞ℏℓℜℑ℘ℵıȷ"
               "°∘•⋆∗′⊕⊖⊗⊘⊙⊥∥∠△□■⋄⟨⟩⌈⌉⌊⌋∣⊤⊢⊣⊨∴∵√"
               "̂̃̄̇̈⃗̆̌́̀"
               "−–—";  // mpl unicode_minus + dashes used by tick labels

    int font_size = int(16.0f * 64.0f);  // 16px in 26.6 fixed-point
    std::string lang = "en";
    text_segment segment(charset, lang, fontFace_, font_size, 0, 0, 0xff000000);

    std::vector<glyph_shape> shapes;
    draw_list_clear(*batch);
    shaper_->shape(shapes, segment);
    textRenderer_->render(*batch, shapes, segment);
}

// Shared shaping: fills batch_ with quads for `text` positioned at
// (x, y) in pixel space (reference size; callers apply scale/rotation
// when converting vertices). Sets atlasDirty_ if glyphs were lazily
// rasterized. Compiled for all backends — glyb is CPU-side.
bool TextRenderer::shapeText(std::string_view text, float x, float y,
                             uint32_t rgba, plot::HAlign lineAlign,
                             font_face* face) {
    font_face* primary = face ? face : fontFace_;
    if (!batch_ || !primary || text.empty()) return false;

    constexpr int font_size = kRefFontSize;
    auto* batch = static_cast<draw_list*>(batch_);
    draw_list_clear(*batch);
    glyphRuns_.clear();

    // Split into lines; each line is shaped at its own offset so the
    // whole block rotates around (x, y).
    float lineH = lineHeight(1.0f);
    float blockW = lineAlign == plot::HAlign::Left
                       ? 0.0f : measureText(text, 1.0f, primary).width;
    float lineY = y;
    size_t start = 0;
    while (true) {
        size_t nl = text.find('\n', start);
        auto line = text.substr(start, nl == std::string_view::npos
                                        ? nl : nl - start);
        if (!line.empty()) {
            auto runs = splitFontRuns(line, primary, fallbackFace_);
            float lineX = x;
            if (lineAlign != plot::HAlign::Left) {
                float lw = 0.0f;
                for (const auto& r : runs)
                    lw += runAdvance(shaper_.get(), r.face,
                                     line.substr(r.start, r.len), font_size);
                lineX += lineAlign == plot::HAlign::Center
                             ? (blockW - lw) * 0.5f : (blockW - lw);
            }
            float pen = lineX;
            for (const auto& r : runs)
                pen += shapeAndRenderRun(shaper_.get(), textRenderer_.get(),
                                         *batch, r.face,
                                         line.substr(r.start, r.len),
                                         font_size, pen, lineY, rgba,
                                         collectGlyphRuns_
                                             ? &glyphRuns_ : nullptr);
        }
        if (nl == std::string_view::npos) break;
        start = nl + 1;
        lineY += lineH;
    }

    // Lazily-rasterized glyphs (CJK, fallback-face runs, …) grow the CPU
    // atlas — flag it so the renderer re-uploads before the next frame.
    if (fontManager_ && fontManager_->glyph_map.size() != shapedGlyphs_) {
        shapedGlyphs_ = fontManager_->glyph_map.size();
        atlasDirty_ = true;
    }
    return !batch->vertices.empty() && !batch->indices.empty();
}

std::span<const TextRenderer::GlyphVert>
TextRenderer::batchVertices() const {
    if (!batch_) return {};
    auto* batch = static_cast<const draw_list*>(batch_);
    return {reinterpret_cast<const GlyphVert*>(batch->vertices.data()),
            batch->vertices.size()};
}
std::span<const uint32_t> TextRenderer::batchIndices() const {
    if (!batch_) return {};
    auto* batch = static_cast<const draw_list*>(batch_);
    return {batch->indices.data(), batch->indices.size()};
}
const void* TextRenderer::atlasPixels(int& w, int& h, int& depth) const {
    w = h = depth = 0;
    if (!fontManager_ || !fontFace_) return nullptr;
    auto* atlas = fontManager_->getCurrentAtlas(fontFace_);
    if (!atlas || !atlas->pixels) return nullptr;
    w = int(atlas->width); h = int(atlas->height);
    depth = atlas->depth;
    return atlas->pixels;
}
size_t TextRenderer::glyphCount() const {
    return fontManager_ ? fontManager_->glyph_map.size() : 0;
}

namespace {

/// FT_Outline_Decompose emitters appending SVG path commands to a
/// string. Coordinates leave FreeType in 26.6 px, Y-up; they are
/// emitted as px, Y-down (screen space), glyph-origin-relative.
struct SvgPathSink {
    std::string* d;
    bool open = false;  // a contour is awaiting its closing Z

    static void emitPt(std::string& s, const FT_Vector* v) {
        s += std::format("{:.5g} {:.5g}", float(v->x) / 64.0f,
                         -float(v->y) / 64.0f);
    }
    void moveTo(const FT_Vector* to) {
        if (open) d->push_back('Z');
        open = true;
        d->push_back('M');
        emitPt(*d, to);
    }
    void lineTo(const FT_Vector* to) {
        d->push_back('L');
        emitPt(*d, to);
    }
    void conicTo(const FT_Vector* c, const FT_Vector* to) {
        d->push_back('Q');
        emitPt(*d, c);
        d->push_back(' ');
        emitPt(*d, to);
    }
    void cubicTo(const FT_Vector* c1, const FT_Vector* c2,
                 const FT_Vector* to) {
        d->push_back('C');
        emitPt(*d, c1);
        d->push_back(' ');
        emitPt(*d, c2);
        d->push_back(' ');
        emitPt(*d, to);
    }
    void finish() {
        if (open) { d->push_back('Z'); open = false; }
    }
};

int svgMoveTo(const FT_Vector* to, void* user) {
    static_cast<SvgPathSink*>(user)->moveTo(to);
    return 0;
}
int svgLineTo(const FT_Vector* to, void* user) {
    static_cast<SvgPathSink*>(user)->lineTo(to);
    return 0;
}
int svgConicTo(const FT_Vector* c, const FT_Vector* to, void* user) {
    static_cast<SvgPathSink*>(user)->conicTo(c, to);
    return 0;
}
int svgCubicTo(const FT_Vector* c1, const FT_Vector* c2,
               const FT_Vector* to, void* user) {
    static_cast<SvgPathSink*>(user)->cubicTo(c1, c2, to);
    return 0;
}

} // namespace

bool TextRenderer::glyphOutlinePath(font_face* face, uint32_t glyph,
                                    std::string& out) {
    out.clear();
    if (!face) return false;
    auto* fft = static_cast<font_face_ft*>(face);
    FT_Face ftface = fft ? fft->ftface : nullptr;
    if (!ftface) return false;
    // Same size the bitmap atlas rasterizes at → 16 px reference space.
    fft->get_metrics(kRefFontSize);
    if (FT_Load_Glyph(ftface, FT_UInt(glyph),
                      FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING))
        return false;
    if (ftface->glyph->format != FT_GLYPH_FORMAT_OUTLINE)
        return false;
    FT_Outline* o = &ftface->glyph->outline;
    if (o->n_points <= 0 || o->n_contours <= 0) return false;

    SvgPathSink sink{&out};
    FT_Outline_Funcs fns{};
    fns.move_to = svgMoveTo;
    fns.line_to = svgLineTo;
    fns.conic_to = svgConicTo;
    fns.cubic_to = svgCubicTo;
    fns.shift = 0;
    fns.delta = 0;
    if (FT_Outline_Decompose(o, &fns, &sink)) return false;
    sink.finish();
    return !out.empty();
}

} // namespace volcano::text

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
// Find a system font file (DejaVu Sans or similar).
std::string findSystemFontFile() {
    std::vector<std::filesystem::path> dirs = {
#ifdef __EMSCRIPTEN__
        "/fonts",
#else
        "/usr/share/fonts", "/usr/local/share/fonts",
        std::filesystem::path(getenv("HOME") ? getenv("HOME") : ".") / ".fonts",
        std::filesystem::path(getenv("HOME") ? getenv("HOME") : ".") / ".local/share/fonts",
#endif
    };
    // Filter out non-regular weights/styles.
    auto isRegular = [](const std::string& name) {
        std::string lower = name;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
        return lower.find("bold") == std::string::npos &&
               lower.find("italic") == std::string::npos &&
               lower.find("oblique") == std::string::npos &&
               lower.find("condensed") == std::string::npos &&
               lower.find("light") == std::string::npos &&
               lower.find("thin") == std::string::npos &&
               lower.find("black") == std::string::npos &&
               lower.find("heavy") == std::string::npos &&
               lower.find("medium") == std::string::npos &&
               lower.find("semibold") == std::string::npos &&
               lower.find("extralight") == std::string::npos &&
               lower.find("demi") == std::string::npos;
    };
    // First pass: look for exact "DejaVuSans.ttf" (the regular weight).
    for (const auto& d : dirs) {
        if (!std::filesystem::exists(d)) continue;
        for (auto& e : std::filesystem::recursive_directory_iterator(d)) {
            if (!e.is_regular_file()) continue;
            auto name = e.path().filename().string();
            // Exact match on "DejaVuSans.ttf" (case-insensitive).
            std::string lower = name;
            std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
            if (lower == "dejavusans.ttf")
                return e.path().string();
        }
    }
    // Second pass: any DejaVu Sans that passes the regular filter.
    for (const auto& d : dirs) {
        if (!std::filesystem::exists(d)) continue;
        for (auto& e : std::filesystem::recursive_directory_iterator(d)) {
            if (!e.is_regular_file()) continue;
            auto name = e.path().filename().string();
            if (name.find("DejaVuSans") != std::string::npos && isRegular(name))
                return e.path().string();
        }
    }
    // Third pass: any regular TTF/OTF.
    for (const auto& d : dirs) {
        if (!std::filesystem::exists(d)) continue;
        for (auto& e : std::filesystem::recursive_directory_iterator(d)) {
            if (!e.is_regular_file()) continue;
            auto name = e.path().filename().string();
            auto ext = e.path().extension().string();
            std::string extLower = ext;
            std::transform(extLower.begin(), extLower.end(), extLower.begin(), ::tolower);
            if ((extLower == ".ttf" || extLower == ".otf") && isRegular(name))
                return e.path().string();
        }
    }
    return {};
}

/// Codepoints probed when ranking fallback fonts: Latin, Greek,
/// Cyrillic, Hebrew, Arabic, CJK ideograph, hiragana, hangul.
constexpr uint32_t kCoverageProbes[] = {
    0x0041, 0x03B2, 0x0416, 0x05D0, 0x0627, 0x4E2D, 0x3042, 0xD55C};

/// Number of probe codepoints covered by the font at `path` (opened
/// transiently — not registered with the font manager).
int probeFontCoverage(FT_Library ftlib, const std::filesystem::path& path) {
    FT_Face probe = nullptr;
    if (FT_New_Face(ftlib, path.string().c_str(), 0, &probe)) return 0;
    int score = 0;
    for (uint32_t cp : kCoverageProbes)
        if (FT_Get_Char_Index(probe, cp) != 0) ++score;
    FT_Done_Face(probe);
    return score;
}

/// Scan system font directories for the regular font with the broadest
/// probe coverage. Returns {} when nothing beats `primaryPath`.
std::string findFallbackFontFile(FT_Library ftlib,
                                 const std::string& primaryPath) {
    std::vector<std::filesystem::path> dirs = {
#ifdef __EMSCRIPTEN__
        "/fonts",
#else
        "/usr/share/fonts", "/usr/local/share/fonts",
        std::filesystem::path(getenv("HOME") ? getenv("HOME") : ".") / ".fonts",
        std::filesystem::path(getenv("HOME") ? getenv("HOME") : ".") / ".local/share/fonts",
#endif
    };
    int bestScore = probeFontCoverage(ftlib, primaryPath);
    std::string best;
    for (const auto& d : dirs) {
        if (!std::filesystem::exists(d)) continue;
        for (auto& e : std::filesystem::recursive_directory_iterator(d)) {
            if (!e.is_regular_file()) continue;
            auto ext = e.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext != ".ttf" && ext != ".otf" && ext != ".ttc") continue;
            auto path = e.path().string();
            if (path == primaryPath) continue;
            int score = probeFontCoverage(ftlib, e.path());
            if (score > bestScore) { bestScore = score; best = path; }
        }
    }
    return best;
}

/// Web opt-in for MSDF glyph atlases. Off by default under Emscripten:
/// msdfgen generation is ~50-100 ms/glyph in wasm and there is no
/// persistent atlas cache, so a full prepareAtlasGlyphs() pass stalls
/// the page for seconds. Call setMsdfTextEnabled(true) before the
/// first render to switch the atlas to RGBA MSDF (fmt code 3).
static std::atomic<bool> g_msdfText{false};
/// Set by the web glue once the IDBFS-backed atlas cache has finished
/// populating from IndexedDB — gates msdf_autoload so a half-populated
/// mount can't be read. Native builds always autoload.
static std::atomic<bool> g_atlasCacheReady{false};

/// font_manager_ft subclass that shares ONE atlas across all faces —
/// fallback-face glyphs land in the same GPU texture (glyph entries are
/// keyed by font_id). Also fixes upstream's uninitialized defaulAtlas.
class FontManagerShared : public font_manager_ft {
public:
    static constexpr int kAtlasSize = 2048;  // headroom for CJK glyph sets

    FontManagerShared() {
        defaulAtlas = nullptr;
        // MSDF atlas: vector-crisp glyphs at any scale (median-of-3 in
        // the fragment shader) instead of the grayscale bitmap atlas.
#ifdef __EMSCRIPTEN__
        msdf_enabled = g_msdfText.load();
        // IDBFS-backed atlas cache: the web glue mounts IndexedDB at
        // /glyb-atlas-cache and flips g_atlasCacheReady once populated.
        // Until then autoload stays off — same as no cache.
        msdf_autoload = g_atlasCacheReady.load();
        setenv("GLYB_ATLAS_CACHE_DIR", "/glyb-atlas-cache", 0);
#else
        msdf_enabled = true;
        // Persist the MSDF atlas to the user cache dir — regenerating
        // ~350 glyphs through msdfgen costs ~8 s per process, which
        // dominates headless/test startup. The cache is keyed by font
        // path hash and lands in $XDG_CACHE_HOME/glyb (or
        // GLYB_ATLAS_CACHE_DIR).
        msdf_autoload = true;
#endif
    }

    font_atlas* getCurrentAtlas(font_face* face) override {
        if (!defaulAtlas) defaulAtlas = getNewAtlas(face);
        return defaulAtlas;
    }

    font_atlas* getNewAtlas(font_face* face) override {
        auto atlas = std::unique_ptr<font_atlas>(new font_atlas(0, 0, 0));
        auto ai = faceAtlasMap.find(face);
        if (ai == faceAtlasMap.end())
            ai = faceAtlasMap.insert(faceAtlasMap.end(),
                std::make_pair(face, std::vector<font_atlas*>()));
#ifdef __EMSCRIPTEN__
        // The IDBFS populate is async and finishes after this manager's
        // ctor ran — read readiness at atlas-creation time, not the
        // ctor-latched msdf_autoload member.
        const bool autoload = g_atlasCacheReady.load();
#else
        const bool autoload = msdf_autoload;
#endif
        if (face && msdf_enabled && autoload && ai->second.empty()) {
            atlas->load(this, face);
            importAtlas(atlas.get());
        }
        if (!atlas->pixels)
            atlas->reset(kAtlasSize, kAtlasSize,
                         color_enabled ? font_atlas::COLOR_DEPTH :
                         msdf_enabled  ? font_atlas::MSDF_DEPTH :
                                         font_atlas::GRAY_DEPTH);
        auto* atlasp = atlas.get();
        if (face) ai->second.push_back(atlasp);
        everyAtlas.push_back(std::move(atlas));
        return atlasp;
    }
};

/// text_shaper_hb subclass that guesses direction/script from content
/// instead of hardcoding LTR/Latin — enables RTL (Arabic/Hebrew) and
/// correct script-aware shaping. Adds no members: text_shaper_hb lacks
/// a virtual dtor, so this must stay stateless.
class ShaperGuess : public text_shaper_hb {
public:
    void shape(std::vector<glyph_shape>& shapes,
               text_segment& segment) override {
        auto* face = static_cast<font_face_ft*>(segment.face);
        face->get_metrics(segment.font_size);
        hb_font_t* hbfont = face->get_hbfont(segment.font_size);
        hb_language_t hblang = hb_language_from_string(
            segment.language.c_str(), (int)segment.language.size());
        hb_buffer_t* buf = hb_buffer_create();
        hb_buffer_set_language(buf, hblang);
        hb_buffer_add_utf8(buf, segment.text.c_str(),
                           (int)segment.text.size(), 0,
                           (int)segment.text.size());
        hb_buffer_guess_segment_properties(buf);
        hb_shape(hbfont, buf, nullptr, 0);
        unsigned n = 0;
        auto* info = hb_buffer_get_glyph_infos(buf, &n);
        auto* pos = hb_buffer_get_glyph_positions(buf, &n);
        for (unsigned i = 0; i < n; ++i)
            shapes.push_back({info[i].codepoint, info[i].cluster,
                              pos[i].x_offset, pos[i].y_offset,
                              pos[i].x_advance, pos[i].y_advance});
        hb_buffer_destroy(buf);
    }
};
} // namespace

void setMsdfTextEnabled(bool on) { g_msdfText = on; }
void atlasCacheReady() { g_atlasCacheReady = true; }

FontFileInfo fontFileInfo(const std::string& path) {
    FontFileInfo info;
    static FT_Library lib = [] {
        FT_Library l = nullptr;
        FT_Init_FreeType(&l);
        return l;
    }();
    if (!lib) return info;
    FT_Face face = nullptr;
    if (FT_New_Face(lib, path.c_str(), 0, &face) || !face) return info;
    if (face->family_name) info.familyName = face->family_name;
    if (face->style_name) info.styleName = face->style_name;
    info.bold = (face->style_flags & FT_STYLE_FLAG_BOLD) != 0;
    info.italic = (face->style_flags & FT_STYLE_FLAG_ITALIC) != 0;
    FT_Done_Face(face);
    return info;
}

TextRenderer::TextRenderer() = default;
TextRenderer::~TextRenderer() {
    delete static_cast<draw_list*>(batch_);
}

void TextRenderer::initFonts() {
    // --- glyb font manager, shaper, renderer ---
    fontManager_ = std::make_unique<FontManagerShared>();
    shaper_ = std::make_unique<ShaperGuess>();
    textRenderer_ = std::make_unique<text_renderer_ft>(fontManager_.get());
    batch_ = new draw_list();

    loadFont();
}

/// Find DejaVu Serif (regular) — the dejavuserif mathtext fontset face.
std::string findSerifFontFile() {
    std::vector<std::filesystem::path> dirs = {
#ifdef __EMSCRIPTEN__
        "/fonts",
#else
        "/usr/share/fonts", "/usr/local/share/fonts",
        std::filesystem::path(getenv("HOME") ? getenv("HOME") : ".") / ".fonts",
        std::filesystem::path(getenv("HOME") ? getenv("HOME") : ".") / ".local/share/fonts",
#endif
    };
    for (const auto& d : dirs) {
        if (!std::filesystem::exists(d)) continue;
        for (auto& e : std::filesystem::recursive_directory_iterator(d)) {
            if (!e.is_regular_file()) continue;
            auto name = e.path().filename().string();
            std::string lower = name;
            std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
            if (lower == "dejavuserif.ttf")
                return e.path().string();
        }
    }
    return {};
}

void TextRenderer::loadFont() {
    auto fontPath = findSystemFontFile();
    if (fontPath.empty()) return;
    fontManager_->scanFontPath(fontPath);
    fontFace_ = fontManager_->findFontByPath(fontPath);
    if (!fontFace_) return;

    // DejaVu Serif for the dejavuserif mathtext fontset — shares the
    // primary atlas, so its glyphs rasterize lazily like any other face.
    std::string serifPath = findSerifFontFile();
    if (!serifPath.empty()) {
        fontManager_->scanFontPath(serifPath);
        serifFace_ = fontManager_->findFontByPath(serifPath);
    }

    // Broad-coverage fallback face for scripts the primary font lacks
    // (CJK, Arabic, Hebrew, …). glyb shares one atlas across faces, so
    // fallback glyphs land in the same GPU texture.
    if (!std::getenv("VOLCANO_FONT")) {
        std::string fbPath = findFallbackFontFile(fontManager_->ftlib,
                                                  fontPath);
        if (!fbPath.empty()) {
            fontManager_->scanFontPath(fbPath);
            fallbackFace_ = fontManager_->findFontByPath(fbPath);
        }
    }
}

namespace {
/// CPU-only TextRenderer (metrics/measuring; no GPU).
class CpuTextRenderer final : public TextRenderer {
public:
    void prepareAtlasGpu() override {}
    void resetScratch() override {}
    void draw(render::Cmd&, plot::Rect2D, std::string_view, float, float,
              plot::Color, float, float, plot::HAlign,
              font_face*) override {}
    void syncAtlas() override {}
};
} // namespace

std::unique_ptr<TextRenderer> TextRenderer::createCpuOnly() {
    return std::make_unique<CpuTextRenderer>();
}

} // namespace volcano::text

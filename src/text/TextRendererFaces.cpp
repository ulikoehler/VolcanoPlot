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

/// mpl generic-family → file-name tags (mpl rcParams font.* lists lead
/// with the DejaVu set, which this renderer also ships against).
std::string familyTag(std::string_view family) {
    std::string f(family);
    std::string lower = f;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    if (lower == "sans-serif" || lower == "sans" || lower == "cursive" ||
        lower == "fantasy" || lower.empty())
        return "DejaVuSans";
    if (lower == "serif") return "DejaVuSerif";
    if (lower == "monospace" || lower == "mono") return "DejaVuSansMono";
    std::string tag;
    for (char c : f)
        if (!std::isspace(static_cast<unsigned char>(c))) tag += c;
    return tag;
}

/// mpl weight name/int → bold threshold (mpl weight_dict: bold=700,
/// semibold/demibold=600; faces commonly exist only for bold ≥600).
bool weightIsBold(std::string_view w) {
    static const std::set<std::string_view> bolds = {
        "bold", "heavy", "extra bold", "black", "semibold", "demibold",
        "demi"};
    if (bolds.contains(w)) return true;
    if (auto v = std::string(w); !v.empty() &&
        std::ranges::all_of(v, ::isdigit))
        return std::stoi(v) >= 600;
    return false;
}

bool styleIsItalic(std::string_view s) {
    return s == "italic" || s == "oblique";
}

/// Locate a font file for (family tag, bold, italic). DejaVu naming:
/// DejaVuSans-BoldOblique.ttf, DejaVuSerif-BoldItalic.ttf (Serif uses
/// "Italic", Sans/Mono use "Oblique").
std::string findFaceFile(const std::string& tag, bool bold, bool ital) {
    const bool serifTag = tag.find("Serif") != std::string::npos;
    std::string suffix;
    if (bold && ital) suffix = serifTag ? "-BoldItalic" : "-BoldOblique";
    else if (bold)     suffix = "-Bold";
    else if (ital)     suffix = serifTag ? "-Italic" : "-Oblique";
    std::vector<std::filesystem::path> dirs = {
#ifdef __EMSCRIPTEN__
        "/fonts",
#else
        "/usr/share/fonts", "/usr/local/share/fonts",
        std::filesystem::path(getenv("HOME") ? getenv("HOME") : ".") / ".fonts",
        std::filesystem::path(getenv("HOME") ? getenv("HOME") : ".") / ".local/share/fonts",
#endif
    };
    auto scan = [&](const std::string& want) -> std::string {
        for (const auto& d : dirs) {
            if (!std::filesystem::exists(d)) continue;
            for (auto& e :
                 std::filesystem::recursive_directory_iterator(d)) {
                if (!e.is_regular_file()) continue;
                auto name = e.path().filename().string();
                std::string lower = name;
                std::transform(lower.begin(), lower.end(), lower.begin(),
                               ::tolower);
                if (lower == want) return e.path().string();
            }
        }
        return {};
    };
    if (auto p = scan([&] {
            auto l = tag + suffix + ".ttf";
            std::transform(l.begin(), l.end(), l.begin(), ::tolower);
            return l;
        }()); !p.empty())
        return p;
    // Fallback: any TTF whose filename contains the family tag and the
    // requested style tokens.
    std::string ltag = tag;
    std::transform(ltag.begin(), ltag.end(), ltag.begin(), ::tolower);
    for (const auto& d : dirs) {
        if (!std::filesystem::exists(d)) continue;
        for (auto& e : std::filesystem::recursive_directory_iterator(d)) {
            if (!e.is_regular_file() ||
                e.path().extension() != ".ttf") continue;
            auto name = e.path().filename().string();
            std::string lower = name;
            std::transform(lower.begin(), lower.end(), lower.begin(),
                           ::tolower);
            if (lower.find(ltag) == std::string::npos) continue;
            bool hasBold = lower.find("bold") != std::string::npos;
            bool hasItal = lower.find("italic") != std::string::npos ||
                           lower.find("oblique") != std::string::npos;
            if (bold == hasBold && ital == hasItal)
                return e.path().string();
        }
    }
    return {};
}

TextRenderer::FaceMatch TextRenderer::faceFor(std::string_view family,
                                              std::string_view style,
                                              std::string_view weight) {
    std::string key = std::format("{}|{}|{}", family, style, weight);
    if (auto it = faceCache_.find(key); it != faceCache_.end())
        return it->second;
    bool bold = weightIsBold(weight);
    bool ital = styleIsItalic(style);
    std::string path = findFaceFile(familyTag(family), bold, ital);
    FaceMatch m{fontFace_, false, false};
    if (!path.empty()) {
        fontManager_->scanFontPath(path);
        if (auto* f = fontManager_->findFontByPath(path)) {
            m.face = f;
            m.bold = bold;
            m.italic = ital;
        }
    }
    faceCache_[key] = m;
    return m;
}

} // namespace volcano::text

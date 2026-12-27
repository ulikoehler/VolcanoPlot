// volcano/render/VectorWritersInternal.hpp — helpers shared by the
// VectorWriters*.cpp translation units (split out of VectorWriters.cpp).
// Originally file-local in VectorWriters.cpp; now inline so every TU
// sees identical copies.
#pragma once

#include "volcano/render/VectorWriters.hpp"
#include "volcano/encode/ImageEncoder.hpp"

#ifdef VOLCANO_HAS_ZLIB
#include <zlib.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <span>
#include <string>
#include <vector>

namespace volcano::render {

using plot::Color;
using plot::Point2D;
using plot::Rect2D;

// ─── shared helpers ─────────────────────────────────────────────────────────

inline std::string num(float v) {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%.3f", v);
    std::string s = buf;
    while (s.size() > 1 && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s == "-0") s = "0";
    return s;
}

inline std::string cssColor(const Color& c) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), "#%02x%02x%02x",
                  int(std::clamp(c.r, 0.f, 1.f) * 255 + 0.5f),
                  int(std::clamp(c.g, 0.f, 1.f) * 255 + 0.5f),
                  int(std::clamp(c.b, 0.f, 1.f) * 255 + 0.5f));
    return buf;
}

inline std::string pdfColor(const Color& c) {
    return std::format("{:.3f} {:.3f} {:.3f}", c.r, c.g, c.b);
}

/// XML-escape a string.
inline std::string xmlEscape(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '&': out += "&amp;"; break;
        case '"': out += "&quot;"; break;
        default: out += c;
        }
    }
    return out;
}

/// UTF-8 → Latin-1 best effort (PDF base-14 / PostScript text).
/// Unsupported codepoints become '?'.
inline std::string toLatin1(std::string_view utf8) {
    std::string out;
    for (size_t i = 0; i < utf8.size();) {
        auto c = static_cast<unsigned char>(utf8[i]);
        if (c < 0x80) { out += char(c); ++i; continue; }
        uint32_t cp = 0; int n = 0;
        if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; n = 1; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; n = 2; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; n = 3; }
        else { ++i; continue; }
        for (int k = 1; k <= n && i + k < utf8.size(); ++k)
            cp = (cp << 6) | (utf8[i + k] & 0x3F);
        i += n + 1;
        out += cp <= 0xFF ? char(cp) : '?';
    }
    return out;
}

/// Escape a string for a PDF/PS literal ( ... ).
inline std::string psEscape(std::string_view s) {
    std::string out;
    for (char c : s) {
        if (c == '(' || c == ')' || c == '\\') out += '\\';
        out += c;
    }
    return out;
}

/// Encode RGBA8 as PNG bytes via the CPU encoder.
inline std::vector<uint8_t> pngBytes(std::span<const uint8_t> rgba,
                                     uint32_t w, uint32_t h) {
    auto enc = encode::createCpuEncoder(encode::ImageFormat::Png);
    if (!enc) return {};
    return enc->encode(rgba, w, h).bytes;
}

inline std::vector<uint8_t> deflate(std::span<const uint8_t> in) {
#ifdef VOLCANO_HAS_ZLIB
    uLong bound = compressBound(uLong(in.size()));
    std::vector<uint8_t> out(bound);
    uLongf n = bound;
    if (compress2(out.data(), &n, in.data(), uLong(in.size()), 6) == Z_OK) {
        out.resize(n);
        return out;
    }
#endif
    return {in.begin(), in.end()};
}

inline bool zlibAvailable() {
#ifdef VOLCANO_HAS_ZLIB
    return true;
#else
    return false;
#endif
}

/// Write whole file, returns success.
inline bool writeFile(const std::filesystem::path& p, const std::string& s) {
    std::ofstream f(p, std::ios::binary);
    if (!f) return false;
    f.write(s.data(), std::streamsize(s.size()));
    return f.good();
}
inline bool writeFile(const std::filesystem::path& p,
                      const std::vector<uint8_t>& b) {
    std::ofstream f(p, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(b.data()),
            std::streamsize(b.size()));
    return f.good();
}

// ─── per-format canvas factories (defined in VectorWriters*.cpp) ───────────

std::unique_ptr<VectorCanvas>
makeSvgCanvas(float width, float height, const VectorOptions& opts);
std::unique_ptr<VectorCanvas>
makePdfCanvas(float width, float height, const VectorOptions& opts);
std::unique_ptr<VectorCanvas>
makeEpsCanvas(float width, float height, const VectorOptions& opts);
std::unique_ptr<VectorCanvas>
makePgfCanvas(float width, float height, const VectorOptions& opts);

} // namespace volcano::render

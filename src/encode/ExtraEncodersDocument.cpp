// volcano/encode/ExtraEncodersDocument.cpp — PDF/SVG/EPS encoders
#include "volcano/encode/ExtraEncoders.hpp"
#include "volcano/encode/PngEncoder.hpp"

#include "ExtraEncodersInternal.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <format>
#include <fstream>

#ifdef VOLCANO_HAS_JPEG
#include <jpeglib.h>
#endif
#ifdef VOLCANO_HAS_ZLIB
#include <zlib.h>
#endif

namespace volcano::encode {

namespace {

std::string base64(std::span<const uint8_t> data) {
    static const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);
    for (size_t i = 0; i < data.size(); i += 3) {
        uint32_t n = uint32_t(data[i]) << 16;
        if (i + 1 < data.size()) n |= uint32_t(data[i + 1]) << 8;
        if (i + 2 < data.size()) n |= uint32_t(data[i + 2]);
        out += k[(n >> 18) & 63];
        out += k[(n >> 12) & 63];
        out += i + 1 < data.size() ? k[(n >> 6) & 63] : '=';
        out += i + 2 < data.size() ? k[n & 63] : '=';
    }
    return out;
}

/// deflate-compress (zlib stream). Empty result when zlib unavailable.
std::vector<uint8_t> deflate(std::span<const uint8_t> data) {
#ifdef VOLCANO_HAS_ZLIB
    uLongf bound = compressBound(uLongf(data.size()));
    std::vector<uint8_t> out(bound);
    if (compress2(out.data(), &bound, data.data(), uLongf(data.size()),
                  Z_BEST_COMPRESSION) != Z_OK)
        return {};
    out.resize(bound);
    return out;
#else
    (void)data;
    return {};
#endif
}

/// gzip-compress (for svgz). Empty result when zlib unavailable.
std::vector<uint8_t> gzipCompress(std::span<const uint8_t> data) {
#ifdef VOLCANO_HAS_ZLIB
    z_stream zs{};
    if (deflateInit2(&zs, Z_BEST_COMPRESSION, Z_DEFLATED, 15 + 16, 8,
                     Z_DEFAULT_STRATEGY) != Z_OK)
        return {};
    std::vector<uint8_t> out(compressBound(uLongf(data.size())) + 64);
    zs.next_in = const_cast<Bytef*>(data.data());
    zs.avail_in = uInt(data.size());
    zs.next_out = out.data();
    zs.avail_out = uInt(out.size());
    int rc = deflate(&zs, Z_FINISH);
    deflateEnd(&zs);
    if (rc != Z_STREAM_END) return {};
    out.resize(zs.total_out);
    return out;
#else
    (void)data;
    return {};
#endif
}

std::string xmlEscape(std::string_view s) {
    std::string out;
    for (char c : s) {
        switch (c) {
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '&': out += "&amp;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            default: out += c;
        }
    }
    return out;
}

std::string psEscape(std::string_view s) {
    std::string out;
    for (char c : s) {
        if (c == '(' || c == ')' || c == '\\') out += '\\';
        if (c == '\n') continue;
        out += c;
    }
    return out;
}

} // namespace

// ─── PDF (raster image) ─────────────────────────────────────────────────────

EncodeResult CpuPdfEncoder::encode(std::span<const uint8_t> rgba,
                                   uint32_t width, uint32_t height) {
    auto rgb = toRgb(rgba, width, height);
    auto packed = deflate(rgb);
    std::string filter = "/FlateDecode";
    std::vector<uint8_t> imgData;
    if (!packed.empty()) {
        imgData = std::move(packed);
    } else {
        // ASCIIHexDecode fallback (no zlib).
        filter = "/ASCIIHexDecode";
        static const char* hex = "0123456789ABCDEF";
        imgData.reserve(rgb.size() * 2 + 1);
        for (uint8_t b : rgb) {
            imgData.push_back(uint8_t(hex[b >> 4]));
            imgData.push_back(uint8_t(hex[b & 15]));
        }
        imgData.push_back('>');
    }

    // Page size in points (72/inch): pixels * 72 / dpi.
    float wpt = width * 72.0f / dpi_, hpt = height * 72.0f / dpi_;
    std::string contents = std::format(
        "q\n{:.2f} 0 0 {:.2f} 0 0 cm\n/Im0 Do\nQ\n", wpt, hpt);

    // Assemble objects, tracking byte offsets for the xref table.
    std::vector<uint8_t> out;
    std::vector<uint32_t> offs;
    auto emit = [&](std::string_view s) {
        out.insert(out.end(), s.begin(), s.end());
    };
    auto obj = [&](int n) {
        offs.push_back(uint32_t(out.size()));
        emit(std::format("{} 0 obj\n", n));
    };
    emit("%PDF-1.4\n");
    obj(1); emit("<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    obj(2); emit("<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n");
    obj(3); emit(std::format(
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 {:.2f} {:.2f}] "
        "/Resources << /XObject << /Im0 4 0 R >> >> "
        "/Contents 5 0 R >>\nendobj\n", wpt, hpt));
    obj(4); emit(std::format(
        "<< /Type /XObject /Subtype /Image /Width {} /Height {} "
        "/ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter {} "
        "/Length {} >>\nstream\n", width, height, filter, imgData.size()));
    out.insert(out.end(), imgData.begin(), imgData.end());
    emit("\nendstream\nendobj\n");
    obj(5); emit(std::format("<< /Length {} >>\nstream\n", contents.size()));
    emit(contents);
    emit("endstream\nendobj\n");

    int nObj = 5;
    if (!metadata_.empty()) {
        obj(6);
        std::string info = "<<";
        auto entry = [&](const char* pdfKey, const char* metaKey) {
            auto it = metadata_.find(metaKey);
            if (it != metadata_.end())
                info += std::format(" /{} ({})", pdfKey, psEscape(it->second));
        };
        entry("Title", "Title"); entry("Author", "Author");
        entry("Subject", "Subject"); entry("Keywords", "Keywords");
        entry("Creator", "Creator");
        info += " /Producer (VolcanoPlot)";
        info += " >>";
        emit(info + "\nendobj\n");
        nObj = 6;
    }

    uint32_t xrefOff = uint32_t(out.size());
    emit(std::format("xref\n0 {}\n", nObj + 1));
    emit("0000000000 65535 f \n");
    for (auto o : offs)
        emit(std::format("{:010} 00000 n \n", o));
    emit(std::format("trailer\n<< /Size {} /Root 1 0 R", nObj + 1));
    if (!metadata_.empty()) emit(" /Info 6 0 R");
    emit(std::format(" >>\nstartxref\n{}\n%%EOF\n", xrefOff));

    EncodeResult res;
    res.success = true;
    res.bytes = std::move(out);
    return res;
}

bool CpuPdfEncoder::encodeToFile(std::span<const uint8_t> rgba,
                                 uint32_t w, uint32_t h,
                                 const std::filesystem::path& path) {
    auto res = encode(rgba, w, h);
    return res.success && writeFile(path, res.bytes);
}

// ─── SVG (PNG-embedded raster) ──────────────────────────────────────────────

EncodeResult CpuSvgEncoder::encode(std::span<const uint8_t> rgba,
                                   uint32_t width, uint32_t height) {
    CpuPngEncoder png;
    auto pngRes = png.encode(rgba, width, height);
    if (!pngRes.success)
        return {false, {}, "PNG embedding failed: " + pngRes.error};

    std::string svg = std::format(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<svg xmlns=\"http://www.w3.org/2000/svg\" "
        "xmlns:xlink=\"http://www.w3.org/1999/xlink\" "
        "xmlns:dc=\"http://purl.org/dc/elements/1.1/\" "
        "width=\"{}\" height=\"{}\" viewBox=\"0 0 {} {}\">\n",
        width, height, width, height);

    auto title = metadata_.find("Title");
    if (title != metadata_.end())
        svg += "<title>" + xmlEscape(title->second) + "</title>\n";
    auto desc = metadata_.find("Description");
    if (desc == metadata_.end()) desc = metadata_.find("Subject");
    if (desc != metadata_.end())
        svg += "<desc>" + xmlEscape(desc->second) + "</desc>\n";
    if (!metadata_.empty()) {
        svg += "<metadata>\n";
        for (auto& [k, v] : metadata_)
            svg += "  <dc:" + xmlEscape(k) + ">" + xmlEscape(v) +
                   "</dc:" + xmlEscape(k) + ">\n";
        svg += "</metadata>\n";
    }
    svg += std::format(
        "<image width=\"{}\" height=\"{}\" "
        "xlink:href=\"data:image/png;base64,{}\"/>\n</svg>\n",
        width, height, base64(pngRes.bytes));

    std::vector<uint8_t> bytes(svg.begin(), svg.end());
    if (compress) {
        auto gz = gzipCompress(bytes);
        if (gz.empty())
            return {false, {}, "svgz requires zlib (VOLCANO_HAS_ZLIB)"};
        bytes = std::move(gz);
    }
    return {true, std::move(bytes), {}};
}

bool CpuSvgEncoder::encodeToFile(std::span<const uint8_t> rgba,
                                 uint32_t w, uint32_t h,
                                 const std::filesystem::path& path) {
    if (path.extension() == ".svgz") compress = true;
    auto res = encode(rgba, w, h);
    return res.success && writeFile(path, res.bytes);
}

// ─── EPS / PS (hex RGB image) ───────────────────────────────────────────────

EncodeResult CpuEpsEncoder::encode(std::span<const uint8_t> rgba,
                                   uint32_t width, uint32_t height) {
    auto rgb = toRgb(rgba, width, height);

    std::string ps = "%!PS-Adobe-3.0 EPSF-3.0\n";
    ps += std::format("%%BoundingBox: 0 0 {} {}\n", width, height);
    ps += "%%Creator: VolcanoPlot\n";
    auto title = metadata_.find("Title");
    if (title != metadata_.end())
        ps += "%%Title: " + psEscape(title->second) + "\n";
    ps += "%%EndComments\n";
    ps += std::format(
        "/picstr {} 3 mul string def\n"
        "{} {} scale\n"
        "{} {} 8 [{} 0 0 -{} 0 {}]\n"
        "{{ currentfile picstr readhexstring pop }}\n"
        "false 3 colorimage\n", width * 3, width, height,
        width, height, width, height, height);
    static const char* hex = "0123456789ABCDEF";
    size_t col = 0;
    for (uint8_t b : rgb) {
        ps += hex[b >> 4]; ps += hex[b & 15];
        if (++col == 36) { ps += '\n'; col = 0; }
    }
    if (col) ps += '\n';
    ps += "showpage\n%%EOF\n";

    return {true, {ps.begin(), ps.end()}, {}};
}

bool CpuEpsEncoder::encodeToFile(std::span<const uint8_t> rgba,
                                 uint32_t w, uint32_t h,
                                 const std::filesystem::path& path) {
    auto res = encode(rgba, w, h);
    return res.success && writeFile(path, res.bytes);
}

} // namespace volcano::encode

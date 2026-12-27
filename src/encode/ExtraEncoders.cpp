// volcano/encode/ExtraEncoders.cpp — JPEG/TIFF encoders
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

// ─── JPEG ───────────────────────────────────────────────────────────────────

EncodeResult CpuJpegEncoder::encode(std::span<const uint8_t> rgba,
                                    uint32_t width, uint32_t height) {
#ifdef VOLCANO_HAS_JPEG
    auto rgb = toRgb(rgba, width, height);

    jpeg_compress_struct cinfo{};
    jpeg_error_mgr jerr{};
    cinfo.err = jpeg_std_error(&jerr);
    jpeg_create_compress(&cinfo);
    uint8_t* buf = nullptr;
    unsigned long bufSize = 0;
    jpeg_mem_dest(&cinfo, &buf, &bufSize);

    cinfo.image_width = width;
    cinfo.image_height = height;
    cinfo.input_components = 3;
    cinfo.in_color_space = JCS_RGB;
    jpeg_set_defaults(&cinfo);
    jpeg_set_quality(&cinfo, std::clamp(quality_, 1, 100), TRUE);
    jpeg_start_compress(&cinfo, TRUE);

    // Metadata as COM markers ("key=value").
    for (auto& [k, v] : metadata_) {
        std::string s = k + "=" + v;
        jpeg_write_marker(&cinfo, JPEG_COM,
                          reinterpret_cast<const JOCTET*>(s.data()),
                          unsigned(s.size()));
    }

    while (cinfo.next_scanline < cinfo.image_height) {
        JSAMPROW row = rgb.data() + size_t(cinfo.next_scanline) * width * 3;
        jpeg_write_scanlines(&cinfo, &row, 1);
    }
    jpeg_finish_compress(&cinfo);
    jpeg_destroy_compress(&cinfo);

    EncodeResult res;
    res.success = true;
    res.bytes.assign(buf, buf + bufSize);
    free(buf);
    return res;
#else
    (void)rgba; (void)width; (void)height;
    return {false, {}, "libjpeg not available; build with VOLCANO_HAS_JPEG=1"};
#endif
}

bool CpuJpegEncoder::encodeToFile(std::span<const uint8_t> rgba,
                                  uint32_t w, uint32_t h,
                                  const std::filesystem::path& path) {
    auto res = encode(rgba, w, h);
    return res.success && writeFile(path, res.bytes);
}

// ─── TIFF (uncompressed, little-endian) ─────────────────────────────────────

namespace {
struct TiffEntry { uint16_t tag, type; uint32_t count, value; };

void appendLE16(std::vector<uint8_t>& b, uint16_t v) {
    b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8));
}
void appendLE32(std::vector<uint8_t>& b, uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (i * 8)));
}
} // namespace

EncodeResult CpuTiffEncoder::encode(std::span<const uint8_t> rgba,
                                    uint32_t width, uint32_t height) {
    // ImageDescription: all metadata serialized as "key: value" lines.
    std::string desc;
    for (auto& [k, v] : metadata_)
        desc += k + ": " + v + "\n";
    static const char* kSoftware = "VolcanoPlot";

    // Layout: header(8) + IFD + extra data + pixels. Compute the entry
    // count first so every data offset is final.
    uint16_t count = 15 + (desc.empty() ? 0 : 1);
    uint32_t dataOff = 8 + 2 + count * 12 + 4;
    auto alloc = [&] (uint32_t n) { uint32_t o = dataOff; dataOff += n; return o; };
    uint32_t bpsOff = alloc(8);                       // SHORT[4]
    uint32_t xresOff = alloc(8), yresOff = alloc(8);  // RATIONAL ×2
    uint32_t descOff = desc.empty() ? 0 : alloc(uint32_t(desc.size() + 1));
    uint32_t swOff = alloc(uint32_t(std::strlen(kSoftware) + 1));
    uint32_t pixOff = alloc(width * height * 4);

    std::vector<TiffEntry> e = {
        {256, 4, 1, width},                 // ImageWidth
        {257, 4, 1, height},                // ImageLength
        {258, 3, 4, bpsOff},                // BitsPerSample 8,8,8,8
        {259, 3, 1, 1},                     // Compression: none
        {262, 3, 1, 2},                     // Photometric: RGB
        {273, 4, 1, pixOff},                // StripOffsets
        {277, 3, 1, 4},                     // SamplesPerPixel
        {278, 4, 1, height},                // RowsPerStrip
        {279, 4, 1, width * height * 4},    // StripByteCounts
        {282, 5, 1, xresOff},               // XResolution
        {283, 5, 1, yresOff},               // YResolution
        {296, 3, 1, 2},                     // ResolutionUnit: inch
        {305, 2, uint32_t(std::strlen(kSoftware) + 1), swOff},
        {338, 3, 1, 2},                     // ExtraSamples: unassociated alpha
    };
    if (!desc.empty())
        e.push_back({270, 2, uint32_t(desc.size() + 1), descOff});
    std::sort(e.begin(), e.end(),
              [](auto& a, auto& b) { return a.tag < b.tag; });

    std::vector<uint8_t> out;
    out.reserve(pixOff + width * height * 4);
    out.push_back('I'); out.push_back('I');
    appendLE16(out, 42);
    appendLE32(out, 8);
    appendLE16(out, count);
    for (auto& t : e) {
        appendLE16(out, t.tag);
        appendLE16(out, t.type);
        appendLE32(out, t.count);
        appendLE32(out, t.value);
    }
    appendLE32(out, 0); // next IFD

    // Extra data area (must be emitted in allocation order).
    for (int i = 0; i < 4; ++i) appendLE16(out, 8); // BitsPerSample
    uint32_t num = uint32_t(std::lround(dpi_ * 100.0f)); // dpi/1 as rational
    appendLE32(out, num); appendLE32(out, 100);     // XResolution
    appendLE32(out, num); appendLE32(out, 100);     // YResolution
    if (!desc.empty()) {
        out.insert(out.end(), desc.begin(), desc.end());
        out.push_back(0);
    }
    out.insert(out.end(), kSoftware, kSoftware + std::strlen(kSoftware) + 1);
    // Pixels (top-down RGBA).
    out.insert(out.end(), rgba.begin(), rgba.end());

    EncodeResult res;
    res.success = true;
    res.bytes = std::move(out);
    return res;
}

bool CpuTiffEncoder::encodeToFile(std::span<const uint8_t> rgba,
                                  uint32_t w, uint32_t h,
                                  const std::filesystem::path& path) {
    auto res = encode(rgba, w, h);
    return res.success && writeFile(path, res.bytes);
}

} // namespace volcano::encode

// volcano/encode/PngEncoder.cpp
#include "volcano/encode/PngEncoder.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <cmath>
#include <stdexcept>

#ifdef VOLCANO_HAS_LIBPNG
#include <png.h>
#endif

#ifdef VOLCANO_HAS_ZLIB
#include <zlib.h>
#include <thread>
#endif

namespace volcano::encode {

#ifdef VOLCANO_HAS_ZLIB
namespace {

// ---------------------------------------------------------------------------
// Striped parallel deflate PNG writer.
//
// PNG IDAT chunks carry a single zlib stream, but a deflate stream is just a
// sequence of independent blocks: each stripe is deflated by its own zlib
// state (raw deflate, no zlib wrapper), terminated with Z_SYNC_FLUSH
// (BFINAL=0, byte-aligned empty stored block) except the last stripe which
// uses Z_FINISH (BFINAL=1). Concatenating the per-stripe outputs in row
// order yields one valid deflate stream — back-references never cross a
// stripe boundary because each compressor only saw its own input. The zlib
// wrapper (2-byte header + big-endian adler32 of the filtered data) is added
// around the concatenation, and each stripe's payload becomes its own IDAT
// chunk. Row filtering (all five PNG filters, libpng's minimum-sum-of-
// absolute-differences heuristic) is also per-stripe parallel: every filter
// only references raw input rows, never filtered output.
// ---------------------------------------------------------------------------

inline int paethPredictor(uint8_t a, uint8_t b, uint8_t c) {
    int p = int(a) + int(b) - int(c);
    int pa = std::abs(p - int(a));
    int pb = std::abs(p - int(b));
    int pc = std::abs(p - int(c));
    return (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
}

/// Filter one RGBA8 scanline into `dst` (width*4 bytes, no filter byte).
/// Returns the chosen PNG filter type (0-4). `prev` may be nullptr.
uint8_t filterScanline(const uint8_t* cur, const uint8_t* prev,
                       uint32_t width, uint8_t* best, uint8_t* cand,
                       uint8_t* dst) {
    const size_t n = size_t(width) * 4;
    int64_t bestScore = INT64_MAX;
    uint8_t bestType = 0;
    for (uint8_t type = 0; type <= 4; ++type) {
        int64_t score = 0;
        for (size_t i = 0; i < n; ++i) {
            int x = cur[i];
            int a = i >= 4 ? cur[i - 4] : 0;
            int b = prev ? prev[i] : 0;
            int c = (prev && i >= 4) ? prev[i - 4] : 0;
            int f;
            switch (type) {
            case 0: f = x; break;
            case 1: f = x - a; break;
            case 2: f = x - b; break;
            case 3: f = x - ((a + b) >> 1); break;
            default: f = x - paethPredictor(uint8_t(a), uint8_t(b), uint8_t(c)); break;
            }
            uint8_t v = uint8_t(f & 0xff);
            cand[i] = v;
            // libpng heuristic: sum of absolute values of signed bytes.
            score += std::abs(int(int8_t(v)));
        }
        if (score < bestScore) {
            bestScore = score;
            bestType = type;
            std::swap(best, cand);
        }
    }
    std::memcpy(dst, best, n);
    return bestType;
}

struct StripeResult {
    std::vector<uint8_t> deflate;  // raw deflate payload for this stripe
    uLong adler = adler32(0L, Z_NULL, 0);
    size_t filteredLen = 0;
    bool ok = true;
};

/// Filter rows [y0, y1) and deflate them as an independent raw-deflate
/// stream. `last` selects Z_FINISH (BFINAL=1) vs Z_SYNC_FLUSH.
StripeResult runStripe(const uint8_t* rgba, uint32_t width,
                       uint32_t y0, uint32_t y1, int level, bool last) {
    const size_t rowbytes = size_t(width) * 4;
    const size_t stripeRows = size_t(y1 - y0);
    StripeResult res;

    z_stream zs{};
    int lvl = level < 0 ? Z_DEFAULT_COMPRESSION : level;
    if (deflateInit2(&zs, lvl, Z_DEFLATED, -15 /*raw*/, 8,
                     Z_DEFAULT_STRATEGY) != Z_OK) {
        res.ok = false;
        return res;
    }
    res.deflate.reserve(size_t(deflateBound(&zs, uLong((rowbytes + 1) * stripeRows))));

    std::vector<uint8_t> best(rowbytes), cand(rowbytes), line(1 + rowbytes);
    std::vector<uint8_t> outbuf(1 << 18);

    auto pump = [&](int flush, auto done) {
        for (;;) {
            zs.next_out = outbuf.data();
            zs.avail_out = uInt(outbuf.size());
            int ret = deflate(&zs, flush);
            size_t produced = outbuf.size() - zs.avail_out;
            res.deflate.insert(res.deflate.end(), outbuf.data(),
                               outbuf.data() + produced);
            if (done(ret, produced)) break;
            if (ret == Z_BUF_ERROR && produced == 0) break;
        }
    };
    auto feed = [&](const uint8_t* p, size_t n) {
        zs.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(p));
        zs.avail_in = uInt(n);
        pump(Z_NO_FLUSH, [&](int, size_t) { return zs.avail_in == 0; });
    };

    for (uint32_t y = y0; y < y1; ++y) {
        const uint8_t* cur = rgba + size_t(y) * rowbytes;
        const uint8_t* prev = y > 0 ? rgba + size_t(y - 1) * rowbytes : nullptr;
        line[0] = filterScanline(cur, prev, width, best.data(), cand.data(),
                                 line.data() + 1);
        res.adler = adler32(res.adler, line.data(), uInt(line.size()));
        res.filteredLen += line.size();
        feed(line.data(), line.size());
    }
    pump(last ? Z_FINISH : Z_SYNC_FLUSH,
         [&](int ret, size_t) {
             return last ? ret == Z_STREAM_END
                         : zs.avail_out > 0;
         });
    res.ok = !res.deflate.empty();
    deflateEnd(&zs);
    return res;
}

void putU32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(uint8_t(v >> 24));
    out.push_back(uint8_t(v >> 16));
    out.push_back(uint8_t(v >> 8));
    out.push_back(uint8_t(v));
}

void putChunk(std::vector<uint8_t>& out, const char type[4],
              std::span<const uint8_t> data) {
    putU32(out, uint32_t(data.size()));
    size_t crcStart = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, out.data() + crcStart, uInt(4 + data.size()));
    putU32(out, uint32_t(crc));
}

/// zlib header bytes for a compression level (CMF=0x78, FLEVEL mapped the
/// same way zlib does, FCHECK chosen so the header is a multiple of 31).
std::pair<uint8_t, uint8_t> zlibHeader(int level) {
    int lvl = level < 0 ? 6 : level;
    uint32_t flevel = lvl <= 1 ? 0 : lvl <= 5 ? 1 : lvl == 6 ? 2 : 3;
    uint32_t base = (0x78u << 8) | (flevel << 6);
    uint32_t flg = base;
    while (flg % 31 != 0) ++flg;
    return {uint8_t(base >> 8), uint8_t(flg)};
}

int pngThreadCount() {
    static const int cached = [] {
        const char* e = std::getenv("VOLCANO_PNG_THREADS");
        if (e) {
            int v = std::atoi(e);
            if (v == 0) return 1;  // explicit single-thread
            return std::max(1, v);
        }
        unsigned hw = std::thread::hardware_concurrency();
        return int(std::max(1u, hw ? hw : 4u));
    }();
    return cached;
}

/// Striped parallel PNG encode. Returns false when the image is too small
/// or threading is disabled — caller falls back to the libpng path.
bool encodeStriped(std::span<const uint8_t> rgba, uint32_t width,
                   uint32_t height, int level,
                   float dpi, const std::map<std::string, std::string>& meta,
                   EncodeResult& res) {
    const size_t rowbytes = size_t(width) * 4;
    const size_t total = (rowbytes + 1) * height;
    if (width == 0 || height == 0) return false;
    if (total < 256 * 1024) return false;

    int hw = pngThreadCount();
    if (hw <= 1) return false;
    int bySize = int(std::max<size_t>(1, total / (512 * 1024)));
    int n = std::min({hw, bySize, int(height)});
    if (n <= 1) return false;

    // Stripe boundaries in whole rows.
    std::vector<uint32_t> bounds;
    bounds.reserve(n + 1);
    for (int i = 0; i <= n; ++i)
        bounds.push_back(uint32_t((uint64_t(height) * i) / n));

    std::vector<StripeResult> stripes(n);
    std::vector<std::thread> threads;
    threads.reserve(n - 1);
    for (int i = 0; i < n; ++i) {
        auto work = [&, i, last = (i == n - 1), y0 = bounds[i],
                     y1 = bounds[i + 1]] {
            stripes[i] = runStripe(rgba.data(), width, y0, y1, level, last);
        };
        if (i + 1 == n) work();  // run last stripe on this thread
        else threads.emplace_back(work);
    }
    for (auto& t : threads) t.join();
    for (auto& s : stripes)
        if (!s.ok) return false;  // fall back to the libpng path

    // Assemble PNG: signature, IHDR, pHYs, tEXt, IDATs, IEND.
    std::vector<uint8_t> out;
    out.reserve(total / 2 + 4096);
    static const uint8_t kSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    out.insert(out.end(), kSig, kSig + 8);

    {
        std::vector<uint8_t> ihdr(13);
        ihdr[0] = uint8_t(width >> 24); ihdr[1] = uint8_t(width >> 16);
        ihdr[2] = uint8_t(width >> 8);  ihdr[3] = uint8_t(width);
        ihdr[4] = uint8_t(height >> 24); ihdr[5] = uint8_t(height >> 16);
        ihdr[6] = uint8_t(height >> 8); ihdr[7] = uint8_t(height);
        ihdr[8] = 8;   // bit depth
        ihdr[9] = 6;   // RGBA
        ihdr[10] = 0;  // deflate
        ihdr[11] = 0;  // adaptive filtering
        ihdr[12] = 0;  // no interlace
        putChunk(out, "IHDR", ihdr);
    }
    if (dpi > 0.0f) {
        uint32_t ppm = uint32_t(std::lround(dpi / 0.0254f));
        std::vector<uint8_t> phys(9);
        phys[0] = uint8_t(ppm >> 24); phys[1] = uint8_t(ppm >> 16);
        phys[2] = uint8_t(ppm >> 8);  phys[3] = uint8_t(ppm);
        phys[4] = uint8_t(ppm >> 24); phys[5] = uint8_t(ppm >> 16);
        phys[6] = uint8_t(ppm >> 8);  phys[7] = uint8_t(ppm);
        phys[8] = 1;
        putChunk(out, "pHYs", phys);
    }
    for (auto& [k, v] : meta) {
        std::vector<uint8_t> text;
        text.insert(text.end(), k.begin(), k.end());
        text.push_back(0);
        text.insert(text.end(), v.begin(), v.end());
        putChunk(out, "tEXt", text);
    }

    // Combine per-stripe adlers32 in row order → zlib trailer.
    uLong adler = adler32(0L, Z_NULL, 0);
    for (auto& s : stripes)
        adler = adler32_combine(adler, s.adler, uLong(s.filteredLen));

    auto [cmf, flg] = zlibHeader(level);
    for (size_t i = 0; i < stripes.size(); ++i) {
        std::vector<uint8_t> payload;
        payload.reserve(stripes[i].deflate.size() + 6);
        if (i == 0) payload.insert(payload.end(), {cmf, flg});
        payload.insert(payload.end(), stripes[i].deflate.begin(),
                       stripes[i].deflate.end());
        if (i + 1 == stripes.size())
            putU32(payload, uint32_t(adler));
        putChunk(out, "IDAT", payload);
    }
    putChunk(out, "IEND", {});

    res.success = true;
    res.bytes = std::move(out);
    return true;
}

} // namespace
#endif // VOLCANO_HAS_ZLIB

#ifdef VOLCANO_HAS_LIBPNG

namespace {
void pngWriteCb(png_structp png, png_bytep data, png_size_t len) {
    auto* v = static_cast<std::vector<uint8_t>*>(png_get_io_ptr(png));
    v->insert(v->end(), data, data + len);
}
} // namespace

EncodeResult CpuPngEncoder::encode(std::span<const uint8_t> rgba, uint32_t width, uint32_t height) {
    EncodeResult res;
#ifdef VOLCANO_HAS_ZLIB
    // Large images: striped parallel deflate (worker threads + per-stripe
    // IDAT chunks). Falls through to libpng for small images.
    if (encodeStriped(rgba, width, height, level_, dpi_, metadata_, res))
        return res;
#endif
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!png) { res.error = "png_create_write_struct failed"; return res; }
    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_write_struct(&png, nullptr); res.error = "png_create_info_struct failed"; return res; }

    std::vector<uint8_t> out;
    png_set_write_fn(png, &out, pngWriteCb, nullptr);
    // Suppress the warning about unused 'out' if libpng doesn't write
    (void)out;

    if (setjmp(png_jmpbuf(png))) {
        png_destroy_write_struct(&png, &info);
        res.error = "libpng error";
        return res;
    }

    if (level_ >= 0)
        png_set_compression_level(png, level_);

    png_set_IHDR(png, info, width, height, 8, PNG_COLOR_TYPE_RGBA,
                 PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT,
                 PNG_FILTER_TYPE_DEFAULT);

#ifdef PNG_WRITE_TEXT_SUPPORTED
    // Metadata → tEXt chunks (must precede png_write_info).
    std::vector<png_text> texts;
    texts.reserve(metadata_.size());
    for (auto& [k, v] : metadata_) {
        png_text t{};
        t.compression = PNG_TEXT_COMPRESSION_NONE;
        t.key = const_cast<char*>(k.c_str());
        t.text = const_cast<char*>(v.c_str());
        texts.push_back(t);
    }
    if (!texts.empty())
        png_set_text(png, info, texts.data(), int(texts.size()));
#endif

    if (dpi_ > 0.0f) {
        auto ppm = png_uint_32(std::lround(dpi_ / 0.0254f));
        png_set_pHYs(png, info, ppm, ppm, PNG_RESOLUTION_METER);
    }

    png_write_info(png, info);

    std::vector<png_bytep> rows(height);
    for (uint32_t y = 0; y < height; ++y)
        rows[y] = const_cast<png_bytep>(rgba.data() + y * width * 4);
    png_write_image(png, rows.data());
    png_write_end(png, nullptr);
    png_destroy_write_struct(&png, &info);

    res.success = true;
    res.bytes = std::move(out);
    return res;
}

#else

EncodeResult CpuPngEncoder::encode(std::span<const uint8_t> rgba, uint32_t width, uint32_t height) {
    EncodeResult res;
#ifdef VOLCANO_HAS_ZLIB
    if (encodeStriped(rgba, width, height, level_, dpi_, metadata_, res))
        return res;
#endif
    res.error = "libpng not available; build with VOLCANO_HAS_LIBPNG=1";
    return res;
}

#endif

bool CpuPngEncoder::encodeToFile(std::span<const uint8_t> rgba, uint32_t w, uint32_t h,
                                 const std::filesystem::path& path) {
    auto res = encode(rgba, w, h);
    if (!res.success) return false;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(res.bytes.data()), res.bytes.size());
    return true;
}

// ---- BMP ----

EncodeResult CpuBmpEncoder::encode(std::span<const uint8_t> rgba, uint32_t width, uint32_t height) {
    EncodeResult res;
    uint32_t rowSize = ((width * 3 + 3) / 4) * 4;
    uint32_t imageSize = rowSize * height;
    uint32_t fileSize = 54 + imageSize;
    res.bytes.resize(fileSize);
    // BMP header
    auto& b = res.bytes;
    b[0] = 'B'; b[1] = 'M';
    *reinterpret_cast<uint32_t*>(&b[2]) = fileSize;
    *reinterpret_cast<uint32_t*>(&b[10]) = 54;
    *reinterpret_cast<uint32_t*>(&b[14]) = 40;
    *reinterpret_cast<uint32_t*>(&b[18]) = width;
    *reinterpret_cast<uint32_t*>(&b[22]) = height;
    *reinterpret_cast<uint16_t*>(&b[26]) = 1;
    *reinterpret_cast<uint16_t*>(&b[28]) = 24;
    // Pixel data (bottom-up, BGR)
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            const uint8_t* px = rgba.data() + ((height - 1 - y) * width + x) * 4;
            uint32_t off = 54 + y * rowSize + x * 3;
            b[off] = px[2]; b[off+1] = px[1]; b[off+2] = px[0];
        }
    }
    res.success = true;
    return res;
}

bool CpuBmpEncoder::encodeToFile(std::span<const uint8_t> rgba, uint32_t w, uint32_t h,
                                 const std::filesystem::path& path) {
    auto res = encode(rgba, w, h);
    if (!res.success) return false;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(res.bytes.data()), res.bytes.size());
    return true;
}

// ---- Raw ----

EncodeResult RawEncoder::encode(std::span<const uint8_t> rgba, uint32_t, uint32_t) {
    return {true, {rgba.begin(), rgba.end()}, {}};
}

bool RawEncoder::encodeToFile(std::span<const uint8_t> rgba, uint32_t, uint32_t,
                              const std::filesystem::path& path) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(rgba.data()), rgba.size());
    return true;
}

} // namespace volcano::encode

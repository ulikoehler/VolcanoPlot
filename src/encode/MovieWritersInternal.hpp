// src/encode/MovieWritersInternal.hpp — pimpl Impl structs and pipe
// helpers shared by the MovieWriters*.cpp translation units (split from
// MovieWriters.cpp). The factory needs every Impl complete, so they live
// here rather than in a single TU.
#pragma once

#include "volcano/encode/MovieWriter.hpp"

#include <cstdio>
#include <string>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#define VOLCANO_HAS_POPEN 1
#include <cstdlib>
#endif

namespace volcano::encode {

struct ApngWriter::Impl {
    std::vector<uint8_t> header; // PNG sig + IHDR
    uint32_t w = 0, h = 0;
    double fps = 10.0;
    std::vector<std::vector<uint8_t>> frames; // deflated scanline streams
};

struct GifWriter::Impl {
    std::vector<uint8_t> out;
    uint32_t w = 0, h = 0;
    uint16_t delayCs = 10;
};

#if VOLCANO_HAS_POPEN

struct Pipe {
    FILE* f = nullptr;
    ~Pipe() { if (f) pclose(f); }
    bool write(std::span<const uint8_t> d) {
        return f && std::fwrite(d.data(), 1, d.size(), f) == d.size();
    }
};

inline bool cmdExists(const char* name) {
    return std::system(
        (std::string("command -v ") + name + " >/dev/null 2>&1").c_str()) == 0;
}

struct FFMpegWriter::Impl { Pipe pipe; std::filesystem::path path; };
struct ImageMagickWriter::Impl { Pipe pipe; std::filesystem::path path; };

#else // !VOLCANO_HAS_POPEN

struct FFMpegWriter::Impl {};
struct ImageMagickWriter::Impl {};

#endif

} // namespace volcano::encode

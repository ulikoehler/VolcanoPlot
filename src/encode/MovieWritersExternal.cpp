// volcano/encode/MovieWritersExternal.cpp — pipe writers, factory, HTML helpers
#include "volcano/encode/MovieWriter.hpp"
#include "MovieWritersInternal.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <format>
#include <unordered_map>

#ifdef VOLCANO_HAS_ZLIB
#include <zlib.h>
#endif

#if defined(__unix__) || defined(__APPLE__)
#define VOLCANO_HAS_POPEN 1
#include <cstdlib>
#endif

namespace volcano::encode {

// =============================================================== Pipe writers

#if VOLCANO_HAS_POPEN

FFMpegWriter::~FFMpegWriter() = default;
bool FFMpegWriter::available() { return cmdExists("ffmpeg"); }

bool FFMpegWriter::open(const std::filesystem::path& path, uint32_t w,
                        uint32_t h, double fps,
                        const std::map<std::string, std::string>&) {
    if (!available()) { error_ = "ffmpeg not found"; return false; }
    impl_ = std::make_unique<Impl>();
    impl_->path = path;
    auto cmd = std::format(
        "ffmpeg -y -f rawvideo -pix_fmt rgba -s {}x{} -r {:.3f} -i - "
        "-pix_fmt yuv420p -loglevel error '{}' 2>/dev/null",
        w, h, fps > 0 ? fps : 10.0, path.string());
    impl_->pipe.f = popen(cmd.c_str(), "w");
    if (!impl_->pipe.f) { error_ = "popen failed"; return false; }
    return true;
}

bool FFMpegWriter::writeFrame(std::span<const uint8_t> rgba) {
    if (!impl_ || !impl_->pipe.write(rgba)) { error_ = "pipe write failed"; return false; }
    return true;
}

bool FFMpegWriter::finish() {
    if (!impl_ || !impl_->pipe.f) { error_ = "not open"; return false; }
    int rc = pclose(impl_->pipe.f);
    impl_->pipe.f = nullptr;
    return rc == 0 && std::filesystem::exists(impl_->path);
}


ImageMagickWriter::~ImageMagickWriter() = default;
bool ImageMagickWriter::available() {
    return cmdExists("magick") || cmdExists("convert");
}

bool ImageMagickWriter::open(const std::filesystem::path& path, uint32_t w,
                             uint32_t h, double fps,
                             const std::map<std::string, std::string>&) {
    if (!available()) { error_ = "imagemagick not found"; return false; }
    impl_ = std::make_unique<Impl>();
    impl_->path = path;
    const char* exe = cmdExists("magick") ? "magick" : "convert";
    int delay = int(std::max(1.0, 100.0 / (fps > 0 ? fps : 10.0)));
    auto cmd = std::format(
        "{} -size {}x{} -depth 8 -delay {} rgba:- '{}' 2>/dev/null",
        exe, w, h, delay, path.string());
    impl_->pipe.f = popen(cmd.c_str(), "w");
    if (!impl_->pipe.f) { error_ = "popen failed"; return false; }
    return true;
}

bool ImageMagickWriter::writeFrame(std::span<const uint8_t> rgba) {
    if (!impl_ || !impl_->pipe.write(rgba)) { error_ = "pipe write failed"; return false; }
    return true;
}

bool ImageMagickWriter::finish() {
    if (!impl_ || !impl_->pipe.f) { error_ = "not open"; return false; }
    int rc = pclose(impl_->pipe.f);
    impl_->pipe.f = nullptr;
    return rc == 0 && std::filesystem::exists(impl_->path);
}

#else // !VOLCANO_HAS_POPEN

FFMpegWriter::~FFMpegWriter() = default;
bool FFMpegWriter::available() { return false; }
bool FFMpegWriter::open(const std::filesystem::path&, uint32_t, uint32_t,
                        double, const std::map<std::string, std::string>&) {
    error_ = "ffmpeg writer requires POSIX popen"; return false; }
bool FFMpegWriter::writeFrame(std::span<const uint8_t>) { return false; }
bool FFMpegWriter::finish() { return false; }

ImageMagickWriter::~ImageMagickWriter() = default;
bool ImageMagickWriter::available() { return false; }
bool ImageMagickWriter::open(const std::filesystem::path&, uint32_t, uint32_t,
                             double, const std::map<std::string, std::string>&) {
    error_ = "imagemagick writer requires POSIX popen"; return false; }
bool ImageMagickWriter::writeFrame(std::span<const uint8_t>) { return false; }
bool ImageMagickWriter::finish() { return false; }

#endif

// =============================================================== factory

std::unique_ptr<MovieWriter> createMovieWriter(
    std::string_view name, const std::filesystem::path& path) {
    std::string ext = path.extension().string();
    for (auto& c : ext) c = char(std::tolower(c));
    if (name == "apng" || (name.empty() && ext == ".apng"))
        return std::make_unique<ApngWriter>();
    if (name == "gif" || name == "pillow" ||
        (name.empty() && ext == ".gif"))
        return std::make_unique<GifWriter>();
    if (name == "ffmpeg" ||
        (name.empty() && (ext == ".mp4" || ext == ".avi" ||
                          ext == ".mkv" || ext == ".webm")))
        return std::make_unique<FFMpegWriter>();
    if (name == "imagemagick")
        return std::make_unique<ImageMagickWriter>();
    // PNG extension with multiple frames → APNG.
    if (name.empty() && ext == ".png")
        return std::make_unique<ApngWriter>();
    return nullptr;
}

std::vector<std::string> availableMovieWriters() {
    std::vector<std::string> out = {"pillow", "apng"};
    if (FFMpegWriter::available()) out.push_back("ffmpeg");
    if (ImageMagickWriter::available()) out.push_back("imagemagick");
    return out;
}

// =============================================================== HTML helpers

std::string base64Encode(std::span<const uint8_t> data) {
    static constexpr char tbl[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);
    for (size_t i = 0; i < data.size(); i += 3) {
        uint32_t v = uint32_t(data[i]) << 16;
        if (i + 1 < data.size()) v |= uint32_t(data[i + 1]) << 8;
        if (i + 2 < data.size()) v |= uint32_t(data[i + 2]);
        out += tbl[(v >> 18) & 63];
        out += tbl[(v >> 12) & 63];
        out += i + 1 < data.size() ? tbl[(v >> 6) & 63] : '=';
        out += i + 2 < data.size() ? tbl[v & 63] : '=';
    }
    return out;
}

std::string jsHtmlFromPngFrames(
    std::span<const std::vector<uint8_t>> pngFrames, double fps,
    uint32_t width, uint32_t height) {
    std::string html = R"HTML(<!DOCTYPE html>
<html><body>
<div id="fig"><img id="anim" width="W" height="H"></div>
<script>
var frames = [
)HTML";
    for (auto& f : pngFrames) {
        html += "  \"data:image/png;base64,";
        html += base64Encode(f);
        html += "\",\n";
    }
    html += R"HTML(];
var i = 0, el = document.getElementById('anim');
el.src = frames[0];
setInterval(function(){ i = (i + 1) % frames.length; el.src = frames[i]; },
            DELAY);
</script></body></html>
)HTML";
    // Substitute W/H/DELAY placeholders.
    auto replace = [&](const std::string& k, const std::string& v) {
        size_t pos = 0;
        while ((pos = html.find(k, pos)) != std::string::npos) {
            html.replace(pos, k.size(), v);
            pos += v.size();
        }
    };
    replace("W", std::to_string(width));
    replace("H", std::to_string(height));
    replace("DELAY", std::to_string(int(1000.0 / (fps > 0 ? fps : 10.0))));
    return html;
}

std::string html5VideoFromMovie(std::span<const uint8_t> movieBytes,
                                std::string_view mime) {
    return "<video controls autoplay loop><source src=\"data:" +
           std::string(mime) + ";base64," + base64Encode(movieBytes) +
           "\"></video>";
}

} // namespace volcano::encode

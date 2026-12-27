// volcano/encode/ExtraEncodersInternal.hpp — helpers shared across
// ExtraEncoders*.cpp translation units.
#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <vector>

namespace volcano::encode {

inline bool writeFile(const std::filesystem::path& path,
                      const std::vector<uint8_t>& bytes) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return f.good();
}

inline std::vector<uint8_t> toRgb(std::span<const uint8_t> rgba,
                                  uint32_t width, uint32_t height,
                                  uint8_t bgR = 255, uint8_t bgG = 255,
                                  uint8_t bgB = 255) {
    std::vector<uint8_t> rgb(size_t(width) * height * 3);
    for (size_t i = 0; i < size_t(width) * height; ++i) {
        uint8_t a = rgba[i * 4 + 3];
        for (int c = 0; c < 3; ++c) {
            uint8_t src = rgba[i * 4 + c];
            uint8_t bg = c == 0 ? bgR : (c == 1 ? bgG : bgB);
            // Composite over the background using the pixel alpha.
            rgb[i * 3 + c] = static_cast<uint8_t>(
                (src * a + bg * (255 - a)) / 255);
        }
    }
    return rgb;
}

} // namespace volcano::encode

// volcano/encode/GpuComputeJpegEncoder.hpp — baseline JPEG in a compute shader
//
// Port of the per-MCU parallel JPEG encoder from
// ~/dev/VulkanExamples/p51_gpujpeg: one invocation per 16x16 MCU does
// level-shift, float DCT, quantization, zigzag and Huffman coding into a
// byte-aligned segment; DRI=1 restart markers make MCUs independent. The
// CPU only writes the JFIF container and concatenates segments.
//
// Input is a GPU buffer of RGBA8 pixels (one uint per pixel, little
// endian R/G/B/A). Alpha is composited over white, matching the CPU
// encoder. Supports quality, DPI (JFIF density) and COM metadata.
#pragma once

#include "volcano/encode/ImageEncoder.hpp"

#include <vk_mem_alloc.h>
#include <vulkan/vulkan.hpp>

#include <memory>

namespace volcano::encode {

class GpuComputeJpegEncoder : public IImageEncoder {
public:
    GpuComputeJpegEncoder(vk::Device device, vk::Queue queue,
                          vk::CommandPool pool, VmaAllocator allocator);
    ~GpuComputeJpegEncoder() override;

    [[nodiscard]] EncodeResult encode(std::span<const uint8_t> rgba,
                                      uint32_t width, uint32_t height) override;
    [[nodiscard]] bool encodeToFile(std::span<const uint8_t> rgba,
                                    uint32_t width, uint32_t height,
                                    const std::filesystem::path& path) override;
    /// Encode directly from an existing GPU storage buffer of RGBA8 words
    /// (avoids a host upload for resized variants).
    [[nodiscard]] EncodeResult encodeBuffer(vk::Buffer rgbaBuffer,
                                            uint32_t width, uint32_t height);

    [[nodiscard]] ImageFormat format() const noexcept override {
        return ImageFormat::Jpeg;
    }
    void setQuality(int q) override { quality_ = q; }
    void setDpi(float dpi) override { dpi_ = dpi; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    vk::Device device_;
    vk::Queue queue_;
    vk::CommandPool pool_;
    VmaAllocator allocator_;
    int quality_ = 95;
    float dpi_ = 0.0f;
};

} // namespace volcano::encode

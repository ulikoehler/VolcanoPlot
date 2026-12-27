// volcano/encode/GpuVariantEncoder.hpp — compute-shader variant pipeline
//
// One master RGBA upload feeds a flexible list of variants. Each variant
// is resized on the GPU (separable Pillow-exact filters) when needed and
// encoded with the compute-shader JPEG / GPU-filtered PNG / GPU-YUV WebP
// path, falling back to the CPU encoders per variant.
#pragma once

#include "volcano/encode/ImageEncoder.hpp"
#include "volcano/encode/VariantEncoder.hpp"

#include <vk_mem_alloc.h>
#include <vulkan/vulkan.hpp>

#include <memory>
#include <span>
#include <vector>

namespace volcano::encode {

class GpuVariantEncoder {
public:
    GpuVariantEncoder(vk::Device device, vk::Queue queue, vk::CommandPool pool,
                      VmaAllocator allocator);
    ~GpuVariantEncoder();

    GpuVariantEncoder(const GpuVariantEncoder&) = delete;
    GpuVariantEncoder& operator=(const GpuVariantEncoder&) = delete;

    /// Encode all variants from an already prepared master image
    /// (tight/dpi/pad already applied). Variants with backend == Cpu are
    /// handled on the CPU; Auto/Gpu variants use compute shaders where
    /// available and fall back to the CPU on failure. When `toMemory` is
    /// set, encoded bytes are returned in VariantResult::data and nothing
    /// is written to disk.
    std::vector<VariantResult> encodePrepared(
        std::span<const uint8_t> masterRgba, uint32_t width, uint32_t height,
        std::span<const SaveVariant> variants, const SaveOptions& base,
        bool toMemory = false);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    vk::Device device_;
    vk::Queue queue_;
    vk::CommandPool pool_;
    VmaAllocator allocator_;
};

} // namespace volcano::encode

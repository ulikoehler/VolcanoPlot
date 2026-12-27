// volcano/encode/GpuComputeJpegEncoderHost.cpp — host encode()/encodeToFile() entry points
#include "volcano/encode/GpuComputeJpegEncoder.hpp"
#include "GpuComputeJpegEncoderInternal.hpp"

#include "volcano/core/Buffer.hpp"
#include "volcano/core/CommandBuffer.hpp"
#include "volcano/core/DescriptorPool.hpp"
#include "volcano/core/ShaderModule.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

namespace volcano::encode {

using namespace detail;

EncodeResult GpuComputeJpegEncoder::encode(std::span<const uint8_t> rgba,
                                           uint32_t width, uint32_t height) {
    if (width == 0 || height == 0 || rgba.size() < size_t(width) * height * 4)
        return {false, {}, "invalid input buffer"};
    const size_t bytes = size_t(width) * height * 4;
    core::BufferDesc desc{};
    desc.size = bytes;
    desc.usage = core::BufferUsage::Storage;
    desc.hostVisible = true;
    core::Buffer inBuf(allocator_, desc);
    std::memcpy(inBuf.mappedData(), rgba.data(), bytes);
    return encodeBuffer(inBuf.handle(), width, height);
}

bool GpuComputeJpegEncoder::encodeToFile(std::span<const uint8_t> rgba,
                                         uint32_t width, uint32_t height,
                                         const std::filesystem::path& path) {
    auto res = encode(rgba, width, height);
    return res.success && writeBytes(path, res.bytes);
}

} // namespace volcano::encode

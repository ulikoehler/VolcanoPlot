// volcano/encode/GpuVariantEncoder.cpp — compute-shader variant pipeline
#include "volcano/encode/GpuVariantEncoder.hpp"

#include "GpuVariantEncoderInternal.hpp"

namespace volcano::encode {

GpuVariantEncoder::GpuVariantEncoder(vk::Device device, vk::Queue queue,
                                     vk::CommandPool pool,
                                     VmaAllocator allocator)
    : impl_(std::make_unique<Impl>(device, queue, pool, allocator)),
      device_(device), queue_(queue), pool_(pool), allocator_(allocator) {}

GpuVariantEncoder::~GpuVariantEncoder() = default;

} // namespace volcano::encode

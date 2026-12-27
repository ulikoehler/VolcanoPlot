// volcano/core/Buffer.cpp
#include "volcano/core/Buffer.hpp"
#include "volcano/core/CommandBuffer.hpp"

#include <stdexcept>
#include <algorithm>
#include <format>

namespace volcano::core {

namespace {

vk::BufferUsageFlags usageToFlags(BufferUsage u) {
    switch (u) {
        case BufferUsage::Vertex:        return vk::BufferUsageFlagBits::eVertexBuffer | vk::BufferUsageFlagBits::eTransferDst;
        case BufferUsage::VertexStorage: return vk::BufferUsageFlagBits::eVertexBuffer | vk::BufferUsageFlagBits::eStorageBuffer | vk::BufferUsageFlagBits::eTransferDst;
        case BufferUsage::Index:    return vk::BufferUsageFlagBits::eIndexBuffer  | vk::BufferUsageFlagBits::eTransferDst;
        case BufferUsage::Storage:  return vk::BufferUsageFlagBits::eStorageBuffer | vk::BufferUsageFlagBits::eTransferDst | vk::BufferUsageFlagBits::eTransferSrc;
        case BufferUsage::Uniform:  return vk::BufferUsageFlagBits::eUniformBuffer;
        case BufferUsage::Staging:  return vk::BufferUsageFlagBits::eTransferSrc | vk::BufferUsageFlagBits::eTransferDst;
        case BufferUsage::Indirect: return vk::BufferUsageFlagBits::eIndirectBuffer | vk::BufferUsageFlagBits::eTransferDst;
    }
    return {};
}

} // namespace

Buffer::Buffer(VmaAllocator allocator, const BufferDesc& desc)
    : allocator_(allocator), size_(desc.size) {
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    // Vulkan requires VkBufferCreateInfo::size > 0 — a zero-size buffer
    // creation fails validation (and on some drivers crashes
    // vmaCreateBuffer). Empty datasets (e.g. a scatter with zero points)
    // are legitimate at the plot layer, so clamp the allocation to a
    // minimal footprint; the logical size_ stays 0 and nothing ever
    // draws or copies from it.
    bci.size = std::max<VkDeviceSize>(desc.size, 4);
    bci.usage = static_cast<VkBufferUsageFlags>(usageToFlags(desc.usage));
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO;
    if (desc.hostVisible) {
        if (desc.hostCached) {
            // Readback: random access, cached
            aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT |
                        VMA_ALLOCATION_CREATE_MAPPED_BIT;
        } else {
            // Upload: sequential write, write-combined
            aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                        VMA_ALLOCATION_CREATE_MAPPED_BIT;
        }
    }

    VkBuffer buf{};
    VmaAllocationInfo info{};
    VkResult res = vmaCreateBuffer(allocator_, &bci, &aci, &buf, &allocation_, &info);
    if (res != VK_SUCCESS) {
        throw std::runtime_error("vmaCreateBuffer failed");
    }
    buffer_ = buf;
    mapped_ = info.pMappedData;
}

Buffer::~Buffer() {
    if (allocator_ && allocation_) vmaDestroyBuffer(allocator_, buffer_, allocation_);
}

Buffer::Buffer(Buffer&& o) noexcept
    : allocator_(o.allocator_), allocation_(o.allocation_), buffer_(o.buffer_),
      size_(o.size_), mapped_(o.mapped_) {
    o.allocator_ = VK_NULL_HANDLE; o.allocation_ = VK_NULL_HANDLE;
    o.buffer_ = VK_NULL_HANDLE; o.size_ = 0; o.mapped_ = nullptr;
}

Buffer& Buffer::operator=(Buffer&& o) noexcept {
    if (this != &o) {
        if (allocator_ && allocation_) vmaDestroyBuffer(allocator_, buffer_, allocation_);
        allocator_ = o.allocator_; allocation_ = o.allocation_; buffer_ = o.buffer_;
        size_ = o.size_; mapped_ = o.mapped_;
        o.allocator_ = VK_NULL_HANDLE; o.allocation_ = VK_NULL_HANDLE;
        o.buffer_ = VK_NULL_HANDLE; o.size_ = 0; o.mapped_ = nullptr;
    }
    return *this;
}

void Buffer::upload(vk::Device device, vk::Queue queue, vk::CommandPool pool,
                    std::span<const std::byte> data) {
    if (data.size() > size_) {
        throw std::runtime_error(std::format(
            "Buffer::upload: {} bytes exceed buffer size {}", data.size(),
            size_));
    }
    // memcpy with a null/zero-length source is UB by the letter of the
    // standard; an empty upload is a no-op anyway.
    if (data.empty()) return;
    if (mapped_) {
        std::memcpy(mapped_, data.data(), data.size());
        return;
    }
    // Staging upload
    BufferDesc stagingDesc{};
    stagingDesc.size = data.size();
    stagingDesc.usage = BufferUsage::Staging;
    stagingDesc.hostVisible = true;
    Buffer staging(allocator_, stagingDesc);
    std::memcpy(staging.mappedData(), data.data(), data.size());

    OneTimeCommands cmd(device, pool, queue);
    vk::BufferCopy region{};
    region.setSize(data.size());
    cmd.handle().copyBuffer(staging.handle(), buffer_, region);
}

void Buffer::invalidate() {
    if (allocator_ && allocation_)
        vmaInvalidateAllocation(allocator_, allocation_, 0, VK_WHOLE_SIZE);
}

} // namespace volcano::core

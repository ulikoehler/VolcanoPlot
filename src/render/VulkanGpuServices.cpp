// src/render/VulkanGpuServices.cpp — Vulkan implementation of GpuServices
#include "VulkanGpuServices.hpp"
#include "VkFactory.hpp"
#include <volcano/render/primitives/SpineRenderer.hpp>
#include <volcano/render/primitives/PointRenderer.hpp>
#include <volcano/render/primitives/LineRenderer.hpp>
#include <volcano/render/primitives/LineSegmentRenderer.hpp>
#include <volcano/render/primitives/FillRenderer.hpp>
#include <volcano/render/primitives/EnvelopeRenderer.hpp>
#include <volcano/render/primitives/BarRenderer.hpp>
#include <volcano/render/primitives/PieRenderer.hpp>
#include <volcano/render/primitives/HeatmapRenderer.hpp>
#include <volcano/render/primitives/SurfaceRenderer.hpp>
#include <volcano/render/primitives/InstancedPathRenderer.hpp>
#include <volcano/render/primitives/GpuLineRenderer.hpp>
#include <volcano/render/primitives/ReduceRenderer.hpp>
#include <volcano/render/primitives/EvalRenderer.hpp>
#include <volcano/render/primitives/KdeEvalRenderer.hpp>
#include <volcano/render/Grid3DRenderer.hpp>

#include <volcano/core/ShaderModule.hpp>
#include <volcano/plot/Types.hpp>
#include <volcano/text/TextRenderer.hpp>

#include <algorithm>
#include <filesystem>
#include <cstring>
#include <mutex>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "VulkanGpuServicesInternal.hpp"

namespace volcano::render {

namespace {
/// vkPipelineCache blob path: $VOLCANO_CACHE_DIR, then
/// $XDG_CACHE_HOME/volcanoplot, then ~/.cache/volcanoplot. Empty = disabled.
/// Driver-specific blobs are validated by Vulkan on load, so stale or
/// foreign caches are safely ignored. Pipeline creation on lavapipe is
/// ~150 ms each — the cache pays for itself after the first run.
std::filesystem::path pipelineCacheFile() {
    std::filesystem::path dir;
    if (const char* d = std::getenv("VOLCANO_CACHE_DIR"); d && d[0]) {
        dir = d;
    } else if (const char* x = std::getenv("XDG_CACHE_HOME"); x && x[0]) {
        dir = std::filesystem::path(x) / "volcanoplot";
    } else if (const char* h = std::getenv("HOME"); h && h[0]) {
        dir = std::filesystem::path(h) / ".cache" / "volcanoplot";
    } else {
        return {};
    }
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return {};
    return dir / "pipeline-cache.bin";
}

} // namespace

VulkanGpuServices::VulkanGpuServices(backend::GpuContext& ctx,
                                     vk::RenderPass renderPass,
                                     vk::Format colorFormat,
                                     vk::Format depthFormat,
                                     vk::SampleCountFlagBits samples)
    : ctx_(ctx), renderPass_(renderPass), colorFormat_(colorFormat),
      depthFormat_(depthFormat), samples_(samples) {}

VulkanGpuServices::~VulkanGpuServices() = default;

core::PipelineCache& VulkanGpuServices::pipelineCache() {
    if (!pipelineCache_)
        pipelineCache_ = std::make_unique<core::PipelineCache>(
            device(), pipelineCacheFile());
    return *pipelineCache_;
}

core::DescriptorPool& VulkanGpuServices::descPool() {
    if (!descPool_) {
        std::vector<vk::DescriptorPoolSize> sizes = {
            { vk::DescriptorType::eUniformBuffer, 256 },
            { vk::DescriptorType::eStorageBuffer, 256 },
            { vk::DescriptorType::eCombinedImageSampler, 64 },
        };
        descPool_ = std::make_unique<core::DescriptorPool>(
            device(), sizes, 512,
            vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet);
    }
    return *descPool_;
}

// ── Buffer registry ─────────────────────────────────────────────────

vk::Buffer VulkanGpuServices::vkBufferOf(GpuBuf token) const {
    if (token == 0) return VK_NULL_HANDLE;
    if (token & (uint64_t(1) << 63)) {
        auto it = bufs_.find(token);
        return it == bufs_.end() ? VK_NULL_HANDLE
                                 : it->second.handle();
    }
    return vk::Buffer(VkBuffer(token));
}

core::Buffer* VulkanGpuServices::bufferOf(GpuBuf token) {
    auto it = bufs_.find(token);
    return it == bufs_.end() ? nullptr : &it->second;
}

GpuBuf VulkanGpuServices::adoptBuffer(core::Buffer&& buf) {
    const GpuBuf token = (nextBufToken_++) | (uint64_t(1) << 63);
    bufs_.emplace(token, std::move(buf));
    return token;
}

void VulkanGpuServices::hashPointSeries(
    std::span<const plot::Point2D> points, uint64_t& h1, uint64_t& h2) {
    static_assert(sizeof(plot::Point2D) <= sizeof(uint64_t));
    h1 = 0xcbf29ce484222325ull;
    h2 = 0x9e3779b97f4a7c15ull;
    for (const auto& p : points) {
        uint64_t v = 0;
        std::memcpy(&v, &p, sizeof(p));
        h1 ^= v + 0x9e3779b97f4a7c15ull + (h1 << 6) + (h1 >> 2);
        h1 *= 0x100000001b3ull;
        h2 += v * 0xbf58476d1ce4e5b9ull;
        h2 = (h2 << 31) | (h2 >> 33);
        h2 *= 0x94d049bb133111ebull;
    }
    const uint64_t n = uint64_t(points.size());
    h1 ^= n * 0x9e3779b97f4a7c15ull;
    h2 ^= n + 0x632be59bd9b4e019ull;
    h1 ^= h1 >> 29; h1 *= 0xbf58476d1ce4e5b9ull; h1 ^= h1 >> 32;
    h2 ^= h2 >> 29; h2 *= 0x94d049bb133111ebull; h2 ^= h2 >> 32;
}

VulkanGpuServices::SharedSeries VulkanGpuServices::sharedPointSeries(
    std::span<const plot::Point2D> points, uint64_t hash1, uint64_t hash2) {
    constexpr size_t kMaxEntries = 256;
    constexpr size_t kMaxBytes = size_t(512) << 20;
    std::lock_guard lk(seriesMutex_);

    if (auto it = seriesCache_.find(hash1);
        it != seriesCache_.end() && it->second.hash2 == hash2 &&
        it->second.buf->size() == points.size_bytes()) {
        it->second.stamp = ++seriesStamp_;
        ++seriesCacheHits_;
        return {GpuBuf(VkBuffer(it->second.buf->handle())),
                it->second.count, it->second.buf, hash1, hash2};
    }
    ++seriesCacheUploads_;

    core::BufferDesc d;
    d.size = points.size_bytes();
    d.usage = core::BufferUsage::VertexStorage;
    d.hostVisible = true;   // dynamic data — in-place memcpy updates
    auto buf = std::make_shared<core::Buffer>(allocator(), d);
    buf->upload(device(), graphicsQueue(), graphicsPool(),
                std::as_bytes(std::span{points.data(), points.size()}));

    // Bound the cache: evict entries no renderer references
    // (use_count()==1 → only this map holds them), oldest first.
    auto evictable = [&] {
        std::vector<uint64_t> dead;
        for (const auto& [k, e] : seriesCache_)
            if (e.buf.use_count() == 1) dead.push_back(k);
        std::sort(dead.begin(), dead.end(), [&](uint64_t a, uint64_t b) {
            return seriesCache_[a].stamp < seriesCache_[b].stamp;
        });
        for (uint64_t k : dead) {
            if (seriesCache_.size() <= kMaxEntries &&
                seriesCacheBytes_ <= kMaxBytes) break;
            seriesCacheBytes_ -= seriesCache_[k].buf->size();
            seriesCache_.erase(k);
        }
    };
    evictable();

    const uint32_t count = uint32_t(points.size());
    auto [it, inserted] = seriesCache_.try_emplace(hash1);
    if (!inserted) seriesCacheBytes_ -= it->second.buf->size();
    it->second = SeriesCacheEntry{buf, count, hash2, ++seriesStamp_};
    seriesCacheBytes_ += d.size;
    return {GpuBuf(VkBuffer(buf->handle())), count, buf, hash1, hash2};
}

SeriesCacheStats VulkanGpuServices::seriesCacheStats() {
    std::lock_guard lk(seriesMutex_);
    return {seriesCacheHits_, seriesCacheUploads_};
}

void VulkanGpuServices::oneTimeSubmit(std::function<void(vk::CommandBuffer)> fn) {
    core::OneTimeCommands c(device(), graphicsPool(), graphicsQueue());
    fn(c.handle());
}

GpuBuf VulkanGpuServices::createBuffer(const GpuBufferDesc& desc) {
    core::BufferDesc d{};
    d.size = desc.size;
    if (desc.vertex && desc.storage) d.usage = core::BufferUsage::VertexStorage;
    else if (desc.vertex)  d.usage = core::BufferUsage::Vertex;
    else if (desc.index)   d.usage = core::BufferUsage::Index;
    else if (desc.uniform) d.usage = core::BufferUsage::Uniform;
    else                   d.usage = core::BufferUsage::Storage;
    d.hostVisible = desc.hostVisible;
    return adoptBuffer(core::Buffer(allocator(), d));
}

void VulkanGpuServices::writeBuffer(GpuBuf buf, uint64_t offset,
                                    std::span<const std::byte> data) {
    if (auto* b = bufferOf(buf); b && b->mappedData()) {
        std::memcpy(static_cast<char*>(b->mappedData()) + offset,
                    data.data(), data.size());
        return;
    }
    // Device-local: stage + copy via one-time submit.
    core::BufferDesc sd{};
    sd.size = data.size();
    sd.usage = core::BufferUsage::Staging;
    sd.hostVisible = true;
    core::Buffer staging(allocator(), sd);
    std::memcpy(staging.mappedData(), data.data(), data.size());
    const vk::Buffer dst = vkBufferOf(buf);
    oneTimeSubmit([&](vk::CommandBuffer c) {
        vk::BufferCopy region{0, offset, data.size()};
        c.copyBuffer(staging.handle(), dst, region);
    });
}

void VulkanGpuServices::destroyBuffer(GpuBuf buf) {
    bufs_.erase(buf);
}

// ── Frame lifecycle ─────────────────────────────────────────────────

void VulkanGpuServices::beginFrameScratch() {
    if (spine_) spine_->resetScratch();
    if (instancedPath_) instancedPath_->resetScratch();
    if (points_) points_->resetScratch();
    if (gpuLine_) gpuLine_->resetScratch();
    if (text_) text_->resetScratch();
}

std::unique_ptr<Cmd> VulkanGpuServices::beginPrePass() {
    preCmd_.emplace(device(), graphicsPool());
    preCmd_->begin();
    return std::make_unique<VkCmd>(preCmd_->handle());
}

void VulkanGpuServices::submitPrePass(std::unique_ptr<Cmd> /*cmd*/) {
    if (!preCmd_) return;
    preCmd_->end();
    vk::SubmitInfo submit{};
    vk::CommandBuffer pcb = preCmd_->handle();
    submit.setCommandBuffers(pcb);
    graphicsQueue().submit(submit);
    graphicsQueue().waitIdle();
    preCmd_.reset();
}

} // namespace volcano::render

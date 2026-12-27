// src/compute/Context.cpp — Vulkan compute context implementation.
#include <volcano/compute/Context.hpp>

#include <volcano/core/CommandBuffer.hpp>
#include <volcano/core/ShaderModule.hpp>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string_view>
#include <stdexcept>

namespace volcano::compute {

namespace {

/// Same cache-file policy as the render path: $VOLCANO_CACHE_DIR,
/// then $XDG_CACHE_HOME/volcanoplot, then ~/.cache/volcanoplot.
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

Backend parseBackend(const char* s) {
    if (!s) return Backend::Auto;
    if (std::string_view(s) == "gpu")  return Backend::Gpu;
    if (std::string_view(s) == "cpu")  return Backend::Cpu;
    return Backend::Auto;
}

} // namespace

Backend envBackend() {
    static const Backend b = [] {
        if (const char* v = std::getenv("VOLCANO_COMPUTE"))
            return parseBackend(v);
        return Backend::Auto;
    }();
    return b;
}

Context::Context(const backend::GpuContext& gpu)
    : gpu_(gpu.share()), backend_(envBackend()) {
    if (!gpu_.device.handle()) return;
    fp64_ = gpu_.physical.handle().getFeatures().shaderFloat64;
    vk::DescriptorPoolSize ps{};
    ps.setType(vk::DescriptorType::eStorageBuffer).setDescriptorCount(4096);
    descPool_ = core::DescriptorPool(gpu_.device.handle(), {ps}, 1024,
        vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet);
    pipeCache_ = std::make_unique<core::PipelineCache>(
        gpu_.device.handle(), pipelineCacheFile());
}

Context::~Context() = default;
Context::Context(Context&&) noexcept = default;
Context& Context::operator=(Context&&) noexcept = default;

std::shared_ptr<Context> Context::shared() {
    static std::mutex mu;
    static std::weak_ptr<Context> weak;
    std::lock_guard lk(mu);
    if (auto c = weak.lock()) return c;
    auto gpu = backend::sharedGpuContext();
    if (!gpu) return nullptr;
    auto c = std::shared_ptr<Context>(new Context(*gpu));
    weak = c;
    return c;
}

bool Context::valid() const noexcept {
    return gpu_.device.handle() != vk::Device{};
}

vk::Device Context::device() const noexcept { return gpu_.device.handle(); }
VmaAllocator Context::allocator() const noexcept { return gpu_.allocator.handle(); }
vk::Queue Context::queue() const noexcept { return gpu_.device.computeQueue(); }
vk::CommandPool Context::pool() const noexcept { return gpu_.computePool.handle(); }
bool Context::fp64Supported() const noexcept { return fp64_; }
bool Context::fp64Atomics() const noexcept {
    return fp64_ && gpu_.fp64Atomics;
}

core::Buffer Context::makeBuffer(vk::DeviceSize bytes,
                                 core::BufferUsage usage,
                                 bool hostVisible, bool hostCached) const {
    core::BufferDesc d{};
    d.size = bytes;
    d.usage = usage;
    d.hostVisible = hostVisible;
    d.hostCached = hostCached;
    return core::Buffer(gpu_.allocator.handle(), d);
}

core::Buffer makeBuffer(Context& ctx, vk::DeviceSize bytes,
                        bool hostVisible, bool hostCached) {
    return ctx.makeBuffer(bytes, core::BufferUsage::Storage,
                          hostVisible, hostCached);
}

const Kernel* Context::kernel(std::string_view key, std::string_view glsl,
                              uint32_t nBindings, uint32_t pcBytes) {
    if (!valid()) return nullptr;
    auto it = kernels_.find(std::string(key));
    if (it != kernels_.end()) return it->second.get();

    std::vector<uint32_t> spv;
    try {
        spv = core::ShaderModule::compileGlsl(glsl, "comp");
    } catch (...) { return nullptr; }
    if (spv.empty()) return nullptr;
    core::ShaderModule shader(device(), spv);
    if (!shader.handle()) return nullptr;

    auto k = std::make_unique<Kernel>();
    k->nBindings = nBindings;
    k->pcBytes = pcBytes;
    try {
        std::vector<vk::DescriptorSetLayoutBinding> b(nBindings);
        for (uint32_t i = 0; i < nBindings; ++i)
            b[i].setBinding(i)
               .setDescriptorType(vk::DescriptorType::eStorageBuffer)
               .setDescriptorCount(1)
               .setStageFlags(vk::ShaderStageFlagBits::eCompute);
        vk::DescriptorSetLayoutCreateInfo dlci{};
        dlci.setBindings(b);
        k->descLayout = device().createDescriptorSetLayoutUnique(dlci);

        vk::PushConstantRange pcr{};
        pcr.setStageFlags(vk::ShaderStageFlagBits::eCompute)
           .setOffset(0).setSize(pcBytes);
        vk::PipelineLayoutCreateInfo plci{};
        plci.setSetLayouts(k->descLayout.get())
            .setPushConstantRanges(pcr);
        k->pipeLayout = device().createPipelineLayoutUnique(plci);
    } catch (...) { return nullptr; }

    vk::ComputePipelineCreateInfo ci{};
    ci.stage.setStage(vk::ShaderStageFlagBits::eCompute)
        .setModule(shader.handle()).setPName("main");
    ci.setLayout(k->pipeLayout.get());
    vk::UniquePipeline pipe;
    try {
        auto res = device().createComputePipelineUnique(
            pipeCache_ ? pipeCache_->handle() : vk::PipelineCache{}, ci);
        if (res.result != vk::Result::eSuccess) return nullptr;
        pipe = std::move(res.value);
    } catch (...) { return nullptr; }
    k->pipe = std::move(pipe);
    return kernels_.emplace(std::string(key), std::move(k)).first->second.get();
}

bool Context::dispatch(const Kernel& k,
                       std::span<const vk::Buffer> buffers,
                       const void* pc, uint32_t pcBytes,
                       uint32_t groupsX, uint32_t groupsY,
                       uint32_t groupsZ) {
    if (!valid() || buffers.size() < k.nBindings) return false;
    vk::DescriptorSet set{};
    bool ok = false;
    try {
    set = descPool_.allocate(k.descLayout.get());
    {
        const size_t nb = std::min(buffers.size(), size_t(k.nBindings));
        std::vector<vk::DescriptorBufferInfo> infos(nb);
        std::vector<vk::WriteDescriptorSet> writes(nb);
        for (size_t i = 0; i < nb; ++i) {
            infos[i].setBuffer(buffers[i]).setOffset(0)
                   .setRange(VK_WHOLE_SIZE);
            writes[i].setDstSet(set).setDstBinding(uint32_t(i))
                .setDescriptorType(vk::DescriptorType::eStorageBuffer)
                .setBufferInfo(infos[i]);
        }
        device().updateDescriptorSets(writes, {});

        core::OneTimeCommands cmd(device(), pool(), queue());
        auto c = cmd.handle();
        c.bindPipeline(vk::PipelineBindPoint::eCompute, k.pipe.get());
        c.bindDescriptorSets(vk::PipelineBindPoint::eCompute,
                             k.pipeLayout.get(), 0, set, {});
        if (pc && pcBytes)
            c.pushConstants(k.pipeLayout.get(),
                            vk::ShaderStageFlagBits::eCompute, 0,
                            pcBytes, pc);
        c.dispatch(groupsX, groupsY, groupsZ);
        ok = true;
    }
    } catch (...) { ok = false; }
    if (set) device().freeDescriptorSets(descPool_.handle(), set);
    return ok;
}

bool upload(Context& ctx, core::Buffer& buf,
            std::span<const std::byte> data) {
    if (!ctx.valid() || data.empty()) return data.empty();
    if (buf.mappedData()) {
        if (data.size() > buf.size()) return false;
        std::memcpy(buf.mappedData(), data.data(), data.size());
        return true;
    }
    buf.upload(ctx.device(), ctx.queue(), ctx.pool(), data);
    return true;
}

bool download(Context& ctx, core::Buffer& buf,
              std::span<std::byte> dst) {
    if (!ctx.valid() || dst.size() < buf.size()) return false;
    if (buf.mappedData()) {
        buf.invalidate();
        std::memcpy(dst.data(), buf.mappedData(), buf.size());
        return true;
    }
    // Device-local: staging copy back. Storage buffers carry
    // eTransferSrc (see BufferUsage::Storage).
    core::BufferDesc sd{};
    sd.size = buf.size();
    sd.usage = core::BufferUsage::Staging;
    sd.hostVisible = true;
    sd.hostCached = true;
    core::Buffer staging(ctx.allocator(), sd);
    {
        core::OneTimeCommands cmd(ctx.device(), ctx.pool(), ctx.queue());
        vk::BufferCopy region{0, 0, buf.size()};
        cmd.handle().copyBuffer(buf.handle(), staging.handle(), region);
    }
    staging.invalidate();
    std::memcpy(dst.data(), staging.mappedData(), buf.size());
    return true;
}

bool gpuReady(const Context& ctx) noexcept {
    return ctx.valid() && ctx.backend() != Backend::Cpu;
}

} // namespace volcano::compute

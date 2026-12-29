// volcano/compute/Context.hpp — Vulkan compute context for data transforms
//
// NATIVE BUILDS ONLY (never compiled into the WASM target). Provides a
// reusable compute-kernel layer on top of the shared GPU context:
// compiled-pipeline cache, descriptor management, and blocking dispatch
// on the compute queue.
//
// Two usage models:
//   * Device-resident: allocate `core::Buffer`s once, run kernels over
//     them repeatedly (the fast path for pipelines that keep columns on
//     the GPU — see compute/Ops.hpp).
//   * Host-span: the `compute::<op>` convenience wrappers upload into
//     host-visible buffers, dispatch once, and read back — bounded VRAM
//     by construction, CPU fallback per the offload policy.
#pragma once

#ifndef VOLCANO_WEB

#include <volcano/backend/Backend.hpp>
#include <volcano/core/Buffer.hpp>
#include <volcano/core/CommandPool.hpp>
#include <volcano/core/DescriptorPool.hpp>
#include <volcano/core/PipelineCache.hpp>

#include <vulkan/vulkan.hpp>
#include <vk_mem_alloc.h>

#include <cstdint>
#include <initializer_list>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>

namespace volcano::compute {

/// Offload policy for the span-level convenience ops. `Auto` uses the
/// GPU when a device is available and the kernel succeeds, otherwise
/// falls back to the CPU reference. `Gpu` never falls back;
/// `Cpu` never touches the GPU. Default comes from $VOLCANO_COMPUTE
/// ("gpu" | "cpu" | "auto", default "auto").
enum class Backend { Auto, Gpu, Cpu };

/// Backend selected by $VOLCANO_COMPUTE (or Auto when unset/invalid).
[[nodiscard]] Backend envBackend();

/// A compiled compute pipeline: layout + pipeline + descriptor layout.
struct Kernel {
    vk::UniqueDescriptorSetLayout descLayout;
    vk::UniquePipelineLayout pipeLayout;
    vk::UniquePipeline pipe;
    uint32_t nBindings = 0;
    uint32_t pcBytes = 0;
};

/// Compute context: shares the device/allocator/queues of a
/// `backend::GpuContext` (typically `backend::sharedGpuContext()`, the
/// same device headless backends use) and adds a kernel cache,
/// descriptor pool and pipeline cache.
///
/// Cheap to construct; share via std::shared_ptr. Not thread-safe —
/// serialize dispatches externally (same rule as the render path).
class Context {
public:
    /// Process-wide context on the shared headless GPU context.
    /// Returns nullptr when no headless backend is built or no Vulkan
    /// device can be created.
    [[nodiscard]] static std::shared_ptr<Context> shared();

    /// Wrap an existing GPU context (shares device/allocator/pools).
    explicit Context(const backend::GpuContext& gpu);
    ~Context();

    Context(Context&&) noexcept;
    Context& operator=(Context&&) noexcept;
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    /// False when the wrapped GpuContext has no device.
    [[nodiscard]] bool valid() const noexcept;

    [[nodiscard]] vk::Device device() const noexcept;
    [[nodiscard]] VmaAllocator allocator() const noexcept;
    /// Compute queue (falls back to graphics when the device has a
    /// single queue family).
    [[nodiscard]] vk::Queue queue() const noexcept;
    [[nodiscard]] vk::CommandPool pool() const noexcept;
    /// True when the physical device supports shaderFloat64 (necessary
    /// but not sufficient — the feature must also have been enabled at
    /// device creation; f64 kernels simply fail to build otherwise and
    /// callers fall back).
    [[nodiscard]] bool fp64Supported() const noexcept;
    /// True when the device was created with shaderBufferFloat64Atomics
    /// (fp64 SSBO atomics — required by bucketStatsF64).
    [[nodiscard]] bool fp64Atomics() const noexcept;

    [[nodiscard]] Backend backend() const noexcept { return backend_; }
    void setBackend(Backend b) noexcept { backend_ = b; }

    /// Allocate a VMA buffer. `usage` defaults to Storage; pass
    /// VertexStorage/Index/Uniform when the buffer feeds render work.
    /// hostVisible => persistently mapped (CPU writes, GPU reads).
    /// hostCached  => readback path (GPU writes, CPU reads; call
    ///                Buffer::invalidate() before reading).
    [[nodiscard]] core::Buffer makeBuffer(
        vk::DeviceSize bytes,
        core::BufferUsage usage = core::BufferUsage::Storage,
        bool hostVisible = false, bool hostCached = false) const;

    /// Compile `glsl` as a compute shader once and cache the pipeline
    /// under `key`. `nBindings` storage-buffer bindings at set 0
    /// (binding i), `pcBytes` push-constant size (≤128). Returns nullptr
    /// on compile/device failure — callers should treat as "GPU path
    /// unavailable" and fall back per policy.
    [[nodiscard]] const Kernel* kernel(std::string_view key,
                                       std::string_view glsl,
                                       uint32_t nBindings,
                                       uint32_t pcBytes);

    /// Record, submit and wait for one dispatch.
    /// `buffers` are bound to consecutive storage-buffer bindings in
    /// order; each must be at least as large as the shader expects.
    /// `pc`/`pcBytes` are the push-constant payload (may be nullptr/0).
    /// Returns false on validation/device failure.
    bool dispatch(const Kernel& k,
                  std::span<const vk::Buffer> buffers,
                  const void* pc, uint32_t pcBytes,
                  uint32_t groupsX, uint32_t groupsY = 1,
                  uint32_t groupsZ = 1);
    /// Convenience overload for braced buffer lists.
    bool dispatch(const Kernel& k,
                  std::initializer_list<vk::Buffer> buffers,
                  const void* pc, uint32_t pcBytes,
                  uint32_t groupsX, uint32_t groupsY = 1,
                  uint32_t groupsZ = 1) {
        return dispatch(k,
            std::span<const vk::Buffer>(buffers.begin(), buffers.size()),
            pc, pcBytes, groupsX, groupsY, groupsZ);
    }

private:
    backend::GpuContext gpu_{};
    Backend backend_ = Backend::Auto;
    bool fp64_ = false;

    core::DescriptorPool descPool_;
    std::shared_ptr<core::PipelineCache> pipeCache_;
    std::unordered_map<std::string, std::unique_ptr<Kernel>> kernels_;
};

/// Allocate a Storage buffer of `bytes` (hostVisible/hostCached per
/// args) — shorthand for Context::makeBuffer.
[[nodiscard]] core::Buffer makeBuffer(
    Context& ctx, vk::DeviceSize bytes,
    bool hostVisible = false, bool hostCached = false);

/// Stage `data` into `buf` (memcpy when mapped, staging copy otherwise).
/// `buf` must have been created with at least `data.size()` bytes.
bool upload(Context& ctx, core::Buffer& buf, std::span<const std::byte> data);

/// Copy `buf` into `dst` (requires eTransferSrc on buf; invalidates
/// host-cached mappings first). Waits for completion; `dst.size()`
/// must be ≥ buf.size().
bool download(Context& ctx, core::Buffer& buf,
              std::span<std::byte> dst);

/// True when the GPU path may be attempted for this context.
[[nodiscard]] bool gpuReady(const Context& ctx) noexcept;

} // namespace volcano::compute

#endif // !VOLCANO_WEB

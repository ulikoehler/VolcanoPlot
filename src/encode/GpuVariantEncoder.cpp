// volcano/encode/GpuVariantEncoder.cpp — compute-shader variant pipeline
#include "volcano/encode/GpuVariantEncoder.hpp"

#include "ResizeInternal.hpp"
#include "volcano/encode/GpuComputeJpegEncoder.hpp"
#include "volcano/encode/GpuPngEncoder.hpp"
#include "volcano/encode/GpuYuvEncoder.hpp"

#include "volcano/core/Buffer.hpp"
#include "volcano/core/CommandBuffer.hpp"
#include "volcano/core/DescriptorPool.hpp"
#include "volcano/core/ShaderModule.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>

namespace volcano::encode {

namespace {

constexpr const char* kResizeGlsl = R"GLSL(
#version 460
layout(local_size_x = 8, local_size_y = 8) in;

// axis 0 (horizontal): src = master RGBA u32, out = temp RGBA u32
// axis 1 (vertical):   src = temp RGBA u32,   out = final RGBA u32
layout(set = 0, binding = 0) readonly buffer In  { uint inBuf[]; };
layout(set = 0, binding = 1) readonly buffer Bnd { ivec2 bnd[]; };
layout(set = 0, binding = 2) readonly buffer Cfs { int cf[]; };
layout(set = 0, binding = 3) writeonly buffer Out { uint outBuf[]; };

layout(push_constant) uniform P {
    uint inW, inH, outW, outH, ksize, axis;
};

void main() {
    uint ox = gl_GlobalInvocationID.x;
    uint oy = gl_GlobalInvocationID.y;
    if (ox >= outW || oy >= outH) return;
    uint o = (axis == 0u) ? ox : oy;
    ivec2 b = bnd[o];
    // PRECISION_BITS=22, rounding bias 1<<(21) per channel.
    ivec4 ss = ivec4(1 << 21);
    for (int i = 0; i < b.y; ++i) {
        int k = cf[o * ksize + uint(i)];
        uint src = uint(b.x + i);
        uint px = (axis == 0u) ? inBuf[oy * inW + src]
                               : inBuf[src * inW + ox];
        ss += ivec4(int(px & 0xFFu), int((px >> 8) & 0xFFu),
                    int((px >> 16) & 0xFFu), int((px >> 24) & 0xFFu)) * k;
    }
    uint r = uint(clamp(ss.r >> 22, 0, 255));
    uint g = uint(clamp(ss.g >> 22, 0, 255));
    uint bch = uint(clamp(ss.b >> 22, 0, 255));
    uint a = uint(clamp(ss.a >> 22, 0, 255));
    outBuf[oy * outW + ox] = r | (g << 8) | (bch << 16) | (a << 24);
}
)GLSL";

std::string lowerAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

ImageFormat resolveFormat(const SaveVariant& v, const SaveOptions& base) {
    if (v.format) return *v.format;
    if (auto f = formatFromPath(v.path)) return *f;
    return base.format.value_or(ImageFormat::Png);
}

bool writeBytes(const std::filesystem::path& path,
                const std::vector<uint8_t>& bytes) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(bytes.data()),
            std::streamsize(bytes.size()));
    return f.good();
}

bool autoGpuEnabled() {
    static const bool v = [] {
        const char* e = std::getenv("VOLCANO_VARIANT_GPU");
        return !(e && e[0] == '0');
    }();
    return v;
}

size_t autoGpuMinPixels() {
    static const size_t v = [] {
        const char* e = std::getenv("VOLCANO_VARIANT_GPU_MIN_PIXELS");
        if (!e || !e[0]) return size_t(0);
        return size_t(std::strtoull(e, nullptr, 10));
    }();
    return v;
}

bool gpuFormat(ImageFormat fmt) {
    return fmt == ImageFormat::Png || fmt == ImageFormat::Jpeg ||
           fmt == ImageFormat::Webp;
}

bool shouldUseGpu(const SaveVariant& v, ImageFormat fmt, size_t pixels) {
    if (v.backend == VariantBackend::Cpu) return false;
    if (v.backend == VariantBackend::Gpu) return true;
    // Auto: compute-shader resize helps any format; compute encoders are
    // used for formats that have them (gpuFormat checked at encode time).
    (void)fmt;
    return autoGpuEnabled() && pixels >= autoGpuMinPixels();
}

void updateFourBuffers(vk::Device device, vk::DescriptorSet set,
                       vk::Buffer b0, vk::DeviceSize s0,
                       vk::Buffer b1, vk::DeviceSize s1,
                       vk::Buffer b2, vk::DeviceSize s2,
                       vk::Buffer b3, vk::DeviceSize s3) {
    vk::DescriptorBufferInfo info[4];
    info[0].setBuffer(b0).setOffset(0).setRange(s0);
    info[1].setBuffer(b1).setOffset(0).setRange(s1);
    info[2].setBuffer(b2).setOffset(0).setRange(s2);
    info[3].setBuffer(b3).setOffset(0).setRange(s3);
    vk::WriteDescriptorSet writes[4];
    for (int i = 0; i < 4; ++i)
        writes[i].setDstSet(set).setDstBinding(i)
                 .setDescriptorType(vk::DescriptorType::eStorageBuffer)
                 .setBufferInfo(info[i]);
    device.updateDescriptorSets(writes, {});
}

} // namespace

struct GpuVariantEncoder::Impl {
    vk::Device device;
    vk::Queue queue;
    vk::CommandPool pool;
    VmaAllocator allocator;
    vk::UniqueDescriptorSetLayout resizeDescLayout;
    vk::UniquePipelineLayout resizePipelineLayout;
    vk::UniquePipeline resizePipeline;
    core::ShaderModule resizeShader;
    bool ready = false;
    std::unique_ptr<GpuComputeJpegEncoder> jpeg;
    std::unique_ptr<GpuPngEncoder> png;
    std::unique_ptr<GpuWebpEncoder> webp;

    Impl(vk::Device d, vk::Queue q, vk::CommandPool p, VmaAllocator a)
        : device(d), queue(q), pool(p), allocator(a) {
        auto spv = core::ShaderModule::compileGlsl(kResizeGlsl, "comp");
        resizeShader = core::ShaderModule(device, spv);

        vk::DescriptorSetLayoutBinding bindings[4];
        for (int i = 0; i < 4; ++i)
            bindings[i].setBinding(i)
                       .setDescriptorType(vk::DescriptorType::eStorageBuffer)
                       .setDescriptorCount(1)
                       .setStageFlags(vk::ShaderStageFlagBits::eCompute);
        vk::DescriptorSetLayoutCreateInfo dlci{};
        dlci.setBindings(bindings);
        resizeDescLayout = device.createDescriptorSetLayoutUnique(dlci);

        vk::PushConstantRange pc{};
        pc.setStageFlags(vk::ShaderStageFlagBits::eCompute).setOffset(0)
          .setSize(6 * sizeof(uint32_t));
        vk::PipelineLayoutCreateInfo plci{};
        plci.setSetLayouts(resizeDescLayout.get())
            .setPushConstantRanges(pc);
        resizePipelineLayout = device.createPipelineLayoutUnique(plci);

        vk::ComputePipelineCreateInfo ci{};
        ci.stage.setStage(vk::ShaderStageFlagBits::eCompute)
            .setModule(resizeShader.handle()).setPName("main");
        ci.setLayout(resizePipelineLayout.get());
        auto res = device.createComputePipelineUnique(nullptr, ci);
        if (res.result != vk::Result::eSuccess)
            throw std::runtime_error("GpuVariantEncoder resize pipeline failed");
        resizePipeline = std::move(res.value);

        jpeg = std::make_unique<GpuComputeJpegEncoder>(device, queue, pool,
                                                       allocator);
        png = std::make_unique<GpuPngEncoder>(device, queue, pool, allocator);
        webp = std::make_unique<GpuWebpEncoder>(device, queue, pool, allocator);
        ready = true;
    }

    /// Resize `src` (srcW x srcH) to outW x outH on the GPU. Returns a
    /// host-visible buffer holding the result (empty on failure).
    core::Buffer resize(const core::Buffer& src, uint32_t srcW,
                        uint32_t srcH, uint32_t outW, uint32_t outH,
                        ResizeFilter filter, bool& usedGpu) {
        auto ax = detail::computeResizeAxis(srcW, outW, filter);
        auto ay = detail::computeResizeAxis(srcH, outH, filter);
        if (ax.ksize == 0 || ay.ksize == 0) return {};

        const bool needH = (outW != srcW);
        const bool needV = (outH != srcH);
        if (!needH && !needV) return {};

        auto mkHostBuf = [&](size_t bytes) {
            core::BufferDesc d{};
            d.size = std::max<size_t>(bytes, 4);
            d.usage = core::BufferUsage::Storage;
            d.hostVisible = true;
            return core::Buffer(allocator, d);
        };

        std::optional<core::Buffer> hBuf;
        core::Buffer vBuf;
        core::Buffer bndX, cfX, bndY, cfY;
        if (needH) {
            hBuf.emplace(mkHostBuf(size_t(outW) * srcH * 4));
            bndX = mkHostBuf(ax.bounds.size() * 4);
            cfX = mkHostBuf(ax.coefs.size() * 4);
            std::memcpy(bndX.mappedData(), ax.bounds.data(),
                        ax.bounds.size() * 4);
            std::memcpy(cfX.mappedData(), ax.coefs.data(),
                        ax.coefs.size() * 4);
        }
        if (needV) {
            vBuf = mkHostBuf(size_t(outW) * outH * 4);
            bndY = mkHostBuf(ay.bounds.size() * 4);
            cfY = mkHostBuf(ay.coefs.size() * 4);
            std::memcpy(bndY.mappedData(), ay.bounds.data(),
                        ay.bounds.size() * 4);
            std::memcpy(cfY.mappedData(), ay.coefs.data(),
                        ay.coefs.size() * 4);
        }

        vk::DescriptorPoolSize ps{};
        ps.setType(vk::DescriptorType::eStorageBuffer).setDescriptorCount(8);
        core::DescriptorPool descPool(device, {ps}, 2);
        vk::DescriptorSet setH{}, setV{};
        if (needH) {
            setH = descPool.allocate(resizeDescLayout.get());
            updateFourBuffers(device, setH, src.handle(),
                              size_t(srcW) * srcH * 4, bndX.handle(),
                              bndX.size(), cfX.handle(), cfX.size(),
                              hBuf->handle(), hBuf->size());
        }
        if (needV) {
            vk::Buffer vIn = needH ? hBuf->handle() : src.handle();
            vk::DeviceSize vInSize = needH
                ? size_t(outW) * srcH * 4
                : size_t(srcW) * srcH * 4;
            setV = descPool.allocate(resizeDescLayout.get());
            updateFourBuffers(device, setV, vIn, vInSize, bndY.handle(),
                              bndY.size(), cfY.handle(), cfY.size(),
                              vBuf.handle(), vBuf.size());
        }

        {
            core::OneTimeCommands cmd(device, pool, queue);
            auto c = cmd.handle();
            c.bindPipeline(vk::PipelineBindPoint::eCompute,
                           resizePipeline.get());
            if (needH) {
                c.bindDescriptorSets(vk::PipelineBindPoint::eCompute,
                                     resizePipelineLayout.get(), 0, setH, {});
                uint32_t pcv[6] = {srcW, srcH, outW, srcH, ax.ksize, 0u};
                c.pushConstants(resizePipelineLayout.get(),
                                vk::ShaderStageFlagBits::eCompute, 0,
                                uint32_t(sizeof(pcv)), pcv);
                c.dispatch((outW + 7) / 8, (srcH + 7) / 8, 1);
            }
            if (needV) {
                if (needH) {
                    vk::MemoryBarrier mb{vk::AccessFlagBits::eShaderWrite,
                                         vk::AccessFlagBits::eShaderRead};
                    c.pipelineBarrier(
                        vk::PipelineStageFlagBits::eComputeShader,
                        vk::PipelineStageFlagBits::eComputeShader, {}, mb,
                        {}, {});
                }
                c.bindDescriptorSets(vk::PipelineBindPoint::eCompute,
                                     resizePipelineLayout.get(), 0, setV, {});
                uint32_t pcv[6] = {outW, srcH, outW, outH, ay.ksize, 1u};
                c.pushConstants(resizePipelineLayout.get(),
                                vk::ShaderStageFlagBits::eCompute, 0,
                                uint32_t(sizeof(pcv)), pcv);
                c.dispatch((outW + 7) / 8, (outH + 7) / 8, 1);
            }
        }
        usedGpu = true;
        if (needV) return std::move(vBuf);
        return std::move(*hBuf);
    }
};

GpuVariantEncoder::GpuVariantEncoder(vk::Device device, vk::Queue queue,
                                     vk::CommandPool pool,
                                     VmaAllocator allocator)
    : impl_(std::make_unique<Impl>(device, queue, pool, allocator)),
      device_(device), queue_(queue), pool_(pool), allocator_(allocator) {}

GpuVariantEncoder::~GpuVariantEncoder() = default;

std::vector<VariantResult> GpuVariantEncoder::encodePrepared(
    std::span<const uint8_t> masterRgba, uint32_t width, uint32_t height,
    std::span<const SaveVariant> variants, const SaveOptions& base,
    bool toMemory) {
    std::vector<VariantResult> results;
    results.reserve(variants.size());
    if (!impl_ || !impl_->ready || width == 0 || height == 0 ||
        masterRgba.size() < size_t(width) * height * 4) {
        for (const auto& v : variants) {
            VariantResult r;
            r.path = v.path;
            r.error = "GPU variant pipeline unavailable";
            results.push_back(std::move(r));
        }
        return results;
    }

    bool anyGpu = false;
    for (const auto& v : variants) {
        auto [tw, th] = variantTargetSize(v, width, height);
        if (shouldUseGpu(v, resolveFormat(v, base), size_t(tw) * th)) {
            anyGpu = true;
            break;
        }
    }

    // CPU-only fast path: don't upload the master to the GPU at all.
    if (!anyGpu) {
        for (const auto& v : variants) {
            auto [tw, th] = variantTargetSize(v, width, height);
            if (tw != width || th != height) {
                auto resized = resizeRgba(masterRgba, width, height, tw, th,
                                          v.filter);
                results.push_back(toMemory
                    ? encodeVariantBytes(resized, tw, th, v, base)
                    : encodeVariantCpu(resized, tw, th, v, base));
            } else {
                results.push_back(toMemory
                    ? encodeVariantBytes(masterRgba, width, height, v, base)
                    : encodeVariantCpu(masterRgba, width, height, v, base));
            }
        }
        return results;
    }

    core::BufferDesc masterDesc{};
    masterDesc.size = size_t(width) * height * 4;
    masterDesc.usage = core::BufferUsage::Storage;
    masterDesc.hostVisible = true;
    core::Buffer masterBuf(allocator_, masterDesc);
    std::memcpy(masterBuf.mappedData(), masterRgba.data(),
                size_t(width) * height * 4);

    for (const auto& v : variants) {
        VariantResult r;
        r.path = v.path;
        auto [tw, th] = variantTargetSize(v, width, height);
        r.width = tw;
        r.height = th;
        if (tw == 0 || th == 0) {
            r.error = "invalid target size";
            results.push_back(std::move(r));
            continue;
        }
        ImageFormat fmt = resolveFormat(v, base);
        const bool wantGpu =
            shouldUseGpu(v, fmt, size_t(tw) * th);

        std::optional<core::Buffer> resizedBuf;
        core::Buffer* currentBuf = &masterBuf;
        std::vector<uint8_t> hostCopy;
        std::span<const uint8_t> hostSpan = masterRgba;
        bool haveHost = (tw == width && th == height);
        bool gpuResized = false;

        if (tw != width || th != height) {
            if (wantGpu) {
                core::Buffer rb = impl_->resize(masterBuf, width, height, tw,
                                                th, v.filter, gpuResized);
                if (rb.size() > 0) {
                    resizedBuf.emplace(std::move(rb));
                    currentBuf = &*resizedBuf;
                    haveHost = false;
                }
            }
            if (!resizedBuf) {
                hostCopy = resizeRgba(masterRgba, width, height, tw, th,
                                      v.filter);
                hostSpan = hostCopy;
                haveHost = true;
                currentBuf = nullptr;
            }
        }

        // Try the compute-shader encoders first when requested.
        if (wantGpu && gpuFormat(fmt) && currentBuf) {
            EncodeResult encRes;
            bool attempted = false;
            const auto meta = v.metadata.empty() ? base.metadata : v.metadata;
            const int quality =
                v.quality >= 0 ? v.quality : base.quality;
            const int level = v.compressionLevel >= 0
                ? v.compressionLevel : base.compressionLevel;
            if (fmt == ImageFormat::Jpeg) {
                attempted = true;
                impl_->jpeg->setMetadata(meta);
                impl_->jpeg->setQuality(quality);
                impl_->jpeg->setDpi(base.dpi);
                encRes = impl_->jpeg->encodeBuffer(currentBuf->handle(), tw,
                                                   th);
            } else if (fmt == ImageFormat::Png) {
                attempted = true;
                impl_->png->setMetadata(meta);
                impl_->png->setDpi(base.dpi);
                if (level >= 0) impl_->png->setCompressionLevel(level);
                encRes = impl_->png->encodeFromBuffer(currentBuf->handle(),
                                                      tw, th);
            } else if (fmt == ImageFormat::Webp) {
                attempted = true;
                if (!haveHost) {
                    currentBuf->invalidate();
                    hostCopy.resize(size_t(tw) * th * 4);
                    std::memcpy(hostCopy.data(), currentBuf->mappedData(),
                                hostCopy.size());
                    hostSpan = hostCopy;
                    haveHost = true;
                }
                impl_->webp->setQuality(quality);
                encRes = impl_->webp->encode(hostSpan, tw, th);
            }
            if (attempted && encRes.success) {
                if (toMemory) {
                    r.success = true;
                    r.bytes = encRes.bytes.size();
                    r.usedGpu = true;
                    r.data = std::move(encRes.bytes);
                } else if (!writeBytes(v.path, encRes.bytes)) {
                    r.error = "cannot write output file";
                } else {
                    r.success = true;
                    r.bytes = encRes.bytes.size();
                    r.usedGpu = true;
                }
                results.push_back(std::move(r));
                continue;
            }
            // Fall through to CPU on GPU failure.
        }

        if (!haveHost) {
            currentBuf->invalidate();
            hostCopy.resize(size_t(tw) * th * 4);
            std::memcpy(hostCopy.data(), currentBuf->mappedData(),
                        hostCopy.size());
            hostSpan = hostCopy;
            haveHost = true;
        }
        VariantResult cr = toMemory
            ? encodeVariantBytes(hostSpan, tw, th, v, base)
            : encodeVariantCpu(hostSpan, tw, th, v, base);
        cr.usedGpu = cr.usedGpu || gpuResized;
        results.push_back(std::move(cr));
    }
    return results;
}

std::vector<VariantResult> savePreparedVariantsGpu(
    GpuVariantEncoder& gpu, std::span<const uint8_t> masterRgba,
    uint32_t width, uint32_t height,
    std::span<const SaveVariant> variants, const SaveOptions& base,
    bool toMemory) {
    return gpu.encodePrepared(masterRgba, width, height, variants, base,
                              toMemory);
}

} // namespace volcano::encode

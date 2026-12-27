// volcano/encode/GpuVariantEncoderInternal.hpp — helpers + Impl shared
// across the GpuVariantEncoder*.cpp translation units.
#pragma once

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

inline void updateFourBuffers(vk::Device device, vk::DescriptorSet set,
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

} // namespace volcano::encode

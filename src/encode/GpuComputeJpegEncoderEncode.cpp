// volcano/encode/GpuComputeJpegEncoderEncode.cpp — GPU JPEG pipeline + encodeBuffer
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

struct GpuComputeJpegEncoder::Impl {
    vk::UniqueDescriptorSetLayout descLayout;
    vk::UniquePipelineLayout pipelineLayout;
    vk::UniquePipeline pipeline;
    core::ShaderModule shader;
    bool ready = false;
};

GpuComputeJpegEncoder::GpuComputeJpegEncoder(vk::Device device, vk::Queue queue,
                                             vk::CommandPool pool,
                                             VmaAllocator allocator)
    : impl_(std::make_unique<Impl>()), device_(device), queue_(queue),
      pool_(pool), allocator_(allocator) {
    auto spv = core::ShaderModule::compileGlsl(makeShader(), "comp");
    impl_->shader = core::ShaderModule(device, spv);

    vk::DescriptorSetLayoutBinding bindings[3];
    for (int i = 0; i < 3; ++i)
        bindings[i].setBinding(i)
                   .setDescriptorType(vk::DescriptorType::eStorageBuffer)
                   .setDescriptorCount(1)
                   .setStageFlags(vk::ShaderStageFlagBits::eCompute);
    vk::DescriptorSetLayoutCreateInfo dlci{};
    dlci.setBindings(bindings);
    impl_->descLayout = device.createDescriptorSetLayoutUnique(dlci);

    vk::PushConstantRange pc{};
    pc.setStageFlags(vk::ShaderStageFlagBits::eCompute).setOffset(0)
      .setSize(7 * sizeof(uint32_t));
    vk::PipelineLayoutCreateInfo plci{};
    plci.setSetLayouts(impl_->descLayout.get()).setPushConstantRanges(pc);
    impl_->pipelineLayout = device.createPipelineLayoutUnique(plci);

    vk::ComputePipelineCreateInfo ci{};
    ci.stage.setStage(vk::ShaderStageFlagBits::eCompute)
        .setModule(impl_->shader.handle()).setPName("main");
    ci.setLayout(impl_->pipelineLayout.get());
    auto res = device.createComputePipelineUnique(nullptr, ci);
    if (res.result != vk::Result::eSuccess)
        throw std::runtime_error("GpuComputeJpegEncoder pipeline failed");
    impl_->pipeline = std::move(res.value);
    impl_->ready = true;
}

GpuComputeJpegEncoder::~GpuComputeJpegEncoder() = default;

EncodeResult GpuComputeJpegEncoder::encodeBuffer(vk::Buffer rgbaBuffer,
                                                 uint32_t width,
                                                 uint32_t height) {
    EncodeResult res;
    if (!impl_ || !impl_->ready) {
        res.error = "GPU JPEG pipeline unavailable";
        return res;
    }
    if (width == 0 || height == 0) {
        res.error = "invalid image dimensions";
        return res;
    }
    if (width > 65535 || height > 65535) {
        res.error = "image too large for baseline JPEG";
        return res;
    }

    // Tables: qY[64] qC[64] dcY[16] acY[256] dcC[16] acC[256] = 672.
    // buildHuff zero-fills 256 words per table, so the order below is
    // intentional (later tables overwrite the unused tails, matching
    // p51_gpujpeg).
    std::vector<uint32_t> tables(672, 0);
    scaleQ(kLumaQ, quality_, tables.data());
    scaleQ(kChromaQ, quality_, tables.data() + 64);
    buildHuff(kDcLB, kDcLV, 12, tables.data() + 128);
    buildHuff(kAcLB, kAcLV, 162, tables.data() + 144);
    buildHuff(kDcCB, kDcCV, 12, tables.data() + 400);
    buildHuff(kAcCB, kAcCV, 162, tables.data() + 416);

    const size_t tableBytes = tables.size() * sizeof(uint32_t);
    core::BufferDesc tabDesc{};
    tabDesc.size = tableBytes;
    tabDesc.usage = core::BufferUsage::Storage;
    tabDesc.hostVisible = true;
    core::Buffer tabBuf(allocator_, tabDesc);
    std::memcpy(tabBuf.mappedData(), tables.data(), tableBytes);

    const uint32_t mcusX = (width + 15) / 16;
    const uint32_t mcusY = (height + 15) / 16;
    const uint64_t totalMcus64 = uint64_t(mcusX) * mcusY;
    if (totalMcus64 > 0x7fffffffULL) {
        res.error = "too many JPEG MCUs";
        return res;
    }
    const uint32_t totalMcus = uint32_t(totalMcus64);
    // 4 KiB per MCU is a safe worst-case Huffman segment (6 blocks x
    // ~420 bytes incl. 0xFF stuffing). Segments are chunked to bound VRAM.
    constexpr uint32_t kSegWords = 1024;
    constexpr uint32_t kSegBytes = kSegWords * 4;
    constexpr size_t kMaxChunkBytes = 64ull << 20;
    const size_t bytesPerMcu = size_t(kSegWords + 1) * 4;
    const uint32_t maxChunkMcus =
        uint32_t(std::max<size_t>(1, kMaxChunkBytes / bytesPerMcu));

    // Container header.
    std::vector<uint8_t> out;
    out.reserve(size_t(width) * height / 2 + 4096);
    marker(out, 0xd8); // SOI
    marker(out, 0xe0); // APP0 JFIF
    u16be(out, 16);
    for (char c : {'J', 'F', 'I', 'F', '\0'}) u8(out, uint8_t(c));
    u8(out, 1); u8(out, 1);
    const bool hasDpi = dpi_ > 0.0f;
    u8(out, hasDpi ? 1 : 0);
    const uint32_t dens = hasDpi
        ? uint32_t(std::clamp(std::lround(dpi_), 1l, 65535l)) : 1u;
    u16be(out, dens);
    u16be(out, dens);
    u8(out, 0); u8(out, 0);
    for (auto& [k, v] : metadata_)
        appendCom(out, k + "=" + v);
    dqt(out, 0, tables.data());
    dqt(out, 1, tables.data() + 64);
    marker(out, 0xc0); // SOF0
    u16be(out, 17);
    u8(out, 8);
    u16be(out, height);
    u16be(out, width);
    u8(out, 3);
    u8(out, 1); u8(out, 0x22); u8(out, 0);
    u8(out, 2); u8(out, 0x11); u8(out, 1);
    u8(out, 3); u8(out, 0x11); u8(out, 1);
    dht(out, 0x00, kDcLB, kDcLV, 12);
    dht(out, 0x10, kAcLB, kAcLV, 162);
    dht(out, 0x01, kDcCB, kDcCV, 12);
    dht(out, 0x11, kAcCB, kAcCV, 162);
    marker(out, 0xdd); // DRI: restart every MCU
    u16be(out, 4);
    u16be(out, 1);
    marker(out, 0xda); // SOS
    u16be(out, 12);
    u8(out, 3);
    u8(out, 1); u8(out, 0x00);
    u8(out, 2); u8(out, 0x11);
    u8(out, 3); u8(out, 0x11);
    u8(out, 0); u8(out, 63); u8(out, 0);

    const uint32_t srcBytes = width * height * 4;
    for (uint32_t base = 0; base < totalMcus; base += maxChunkMcus) {
        const uint32_t chunkTotal =
            std::min<uint32_t>(maxChunkMcus, totalMcus - base);
        const size_t outBytes = size_t(chunkTotal) * bytesPerMcu;

        core::BufferDesc outDesc{};
        outDesc.size = outBytes;
        outDesc.usage = core::BufferUsage::Storage;
        outDesc.hostVisible = true;
        outDesc.hostCached = true;
        core::Buffer outBuf(allocator_, outDesc);

        vk::DescriptorPoolSize ps{};
        ps.setType(vk::DescriptorType::eStorageBuffer).setDescriptorCount(3);
        core::DescriptorPool descPool(device_, {ps}, 1);
        vk::DescriptorSet set = descPool.allocate(impl_->descLayout.get());
        vk::DescriptorBufferInfo infos[3];
        infos[0].setBuffer(rgbaBuffer).setOffset(0).setRange(srcBytes);
        infos[1].setBuffer(outBuf.handle()).setOffset(0).setRange(outBytes);
        infos[2].setBuffer(tabBuf.handle()).setOffset(0).setRange(tableBytes);
        vk::WriteDescriptorSet writes[3];
        for (int i = 0; i < 3; ++i)
            writes[i].setDstSet(set).setDstBinding(i)
                     .setDescriptorType(vk::DescriptorType::eStorageBuffer)
                     .setBufferInfo(infos[i]);
        device_.updateDescriptorSets(writes, {});

        {
            core::OneTimeCommands cmd(device_, pool_, queue_);
            // Ensure a previous resize submit's shader writes are visible.
            vk::MemoryBarrier mb{
                vk::AccessFlagBits::eShaderWrite,
                vk::AccessFlagBits::eShaderRead};
            cmd.handle().pipelineBarrier(
                vk::PipelineStageFlagBits::eComputeShader,
                vk::PipelineStageFlagBits::eComputeShader,
                {}, mb, {}, {});
            cmd.handle().bindPipeline(vk::PipelineBindPoint::eCompute,
                                      impl_->pipeline.get());
            cmd.handle().bindDescriptorSets(
                vk::PipelineBindPoint::eCompute, impl_->pipelineLayout.get(),
                0, set, {});
            uint32_t pcv[7] = {width, height, mcusX, mcusY, kSegWords,
                               chunkTotal, base};
            cmd.handle().pushConstants(impl_->pipelineLayout.get(),
                                       vk::ShaderStageFlagBits::eCompute, 0,
                                       uint32_t(sizeof(pcv)), pcv);
            cmd.handle().dispatch((chunkTotal + 63) / 64, 1, 1);
        }

        outBuf.invalidate();
        const uint32_t* words =
            static_cast<const uint32_t*>(outBuf.mappedData());
        bool overflow = false;
        for (uint32_t i = 0; i < chunkTotal; ++i) {
            if (words[i] > kSegBytes) { overflow = true; break; }
        }
        if (overflow) {
            res.error = "JPEG compute segment overflow";
            return res;
        }
        for (uint32_t i = 0; i < chunkTotal; ++i) {
            const uint8_t* seg = reinterpret_cast<const uint8_t*>(
                words + chunkTotal + size_t(i) * kSegWords);
            out.insert(out.end(), seg, seg + words[i]);
            if (base + i + 1 < totalMcus) {
                marker(out, 0xd0 + ((base + i) % 8));
            }
        }
    }
    marker(out, 0xd9); // EOI
    res.success = true;
    res.bytes = std::move(out);
    return res;
}

} // namespace volcano::encode

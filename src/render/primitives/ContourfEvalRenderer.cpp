// volcano/render/primitives/ContourfEvalRenderer.cpp
//
// Per-pixel contourf: the scalar field is uploaded as an R32F texture
// and each fragment bilinearly samples it, classifies the value into a
// level band, and fetches the precomputed band colour — no CPU polygon
// tessellation, no readback. Mirrors HeatmapRendererVk's structure.
#include "volcano/render/primitives/ContourfEvalRenderer.hpp"
#include "../VkFactory.hpp"
#include "../VulkanGpuServices.hpp"
#include <volcano/core/DescriptorPool.hpp>
#include <volcano/core/CommandBuffer.hpp>
#include <volcano/core/Buffer.hpp>
#include <volcano/plot/Transform.hpp>
#include <volcano/plot/Colormap.hpp>
#include "../shaders/TransformGlsl.hpp"
#include "../shaders/QuadVertGlsl.hpp"
#include <array>
#include <cstring>
#include <format>
#include <stdexcept>
#include <volcano/core/Image.hpp>

namespace volcano::render::primitives {

namespace {

/// Hard cap on contour levels — the fragment loop fetches one texel per
/// boundary; 64 covers every realistic level count.
constexpr uint32_t kMaxLevels = 64;

[[nodiscard]] inline vk::Rect2D vkScissor2(plot::Rect2D r) noexcept {
    return {vk::Offset2D{r.x, r.y}, vk::Extent2D{r.width, r.height}};
}

/// One staging upload for all textures: images are created up front,
/// staged into a single host-visible buffer, then copied in one command
/// buffer — a single queue submit + waitIdle for the whole upload()
/// instead of three serial round-trips.
struct PendingImage {
    core::Image* img;
    vk::Format fmt;
    uint32_t w, h;
    vk::DeviceSize offset;   // into the shared staging buffer
};

void uploadImages(vk::Device device, vk::Queue queue,
                  vk::CommandPool pool, VmaAllocator allocator,
                  std::span<const PendingImage> pending,
                  std::span<const std::byte> stagingData) {
    for (const auto& p : pending) {
        core::ImageDesc idesc{};
        idesc.format = p.fmt;
        idesc.extent = vk::Extent2D{p.w, p.h};
        idesc.usage = vk::ImageUsageFlagBits::eSampled |
                      vk::ImageUsageFlagBits::eTransferDst;
        idesc.tiling = vk::ImageTiling::eOptimal;
        *p.img = core::Image(allocator, idesc);
    }

    core::BufferDesc bdesc{};
    bdesc.size = stagingData.size();
    bdesc.usage = core::BufferUsage::Staging;
    bdesc.hostVisible = true;
    core::Buffer staging(allocator, bdesc);
    std::memcpy(staging.mappedData(), stagingData.data(), stagingData.size());

    core::OneTimeCommands cmd(device, pool, queue);
    for (const auto& p : pending) {
        vk::BufferImageCopy region{};
        region.setBufferOffset(p.offset)
              .setBufferRowLength(p.w)
              .setBufferImageHeight(p.h)
              .setImageSubresource(vk::ImageSubresourceLayers{}
                  .setAspectMask(vk::ImageAspectFlagBits::eColor)
                  .setMipLevel(0).setBaseArrayLayer(0).setLayerCount(1))
              .setImageOffset({0, 0, 0})
              .setImageExtent({p.w, p.h, 1});
        core::Image::transitionLayout(cmd.handle(), p.img->handle(),
            p.fmt, vk::ImageLayout::eUndefined,
            vk::ImageLayout::eTransferDstOptimal);
        cmd.handle().copyBufferToImage(staging.handle(), p.img->handle(),
            vk::ImageLayout::eTransferDstOptimal, region);
        core::Image::transitionLayout(cmd.handle(), p.img->handle(),
            p.fmt, vk::ImageLayout::eTransferDstOptimal,
            vk::ImageLayout::eShaderReadOnlyOptimal);
    }
}

vk::UniqueImageView makeView(vk::Device device, vk::Image img,
                             vk::Format fmt) {
    vk::ImageViewCreateInfo vci{};
    vci.setImage(img).setViewType(vk::ImageViewType::e2D)
       .setFormat(fmt)
       .setSubresourceRange(vk::ImageSubresourceRange{}
           .setAspectMask(vk::ImageAspectFlagBits::eColor)
           .setBaseMipLevel(0).setLevelCount(1)
           .setBaseArrayLayer(0).setLayerCount(1));
    return device.createImageViewUnique(vci);
}

} // namespace

class ContourfEvalRendererVk final : public ContourfEvalRenderer {
public:
    explicit ContourfEvalRendererVk(VulkanGpuServices& svcs) : svcs_(&svcs) {}

    bool upload(std::span<const float> grid, uint32_t w, uint32_t h,
                plot::Range xRange, plot::Range yRange,
                std::span<const float> levels,
                std::span<const plot::Color> bandColors,
                bool originLower) override;
    void draw(Cmd& cmd, plot::Rect2D rect,
              const plot::Transform2D& transform) const override;
    [[nodiscard]] bool ready() const noexcept override { return inited_; }

private:
    void init();

    VulkanGpuServices* svcs_;
    vk::Device device_;
    const VulkanGpuServices::ContourfShared* shared_ = nullptr;
    core::Image gridImage_, bandImage_, levelImage_;
    vk::UniqueImageView gridView_, bandView_, levelView_;
    vk::DescriptorSet descSet_;
    core::Buffer quadBuffer_;
    plot::Range gridXRange_{0, 1}, gridYRange_{0, 1};
    uint32_t numLevels_ = 0, numBands_ = 0;
    bool originLower_ = true;
    bool inited_ = false;
};

void ContourfEvalRendererVk::init() {
    device_ = svcs_->device();
    // Pipeline objects are shared per backend (VulkanGpuServices) —
    // identical for every contourf figure, so they are built once.
    auto& shared = svcs_->contourfShared();
    shared_ = &shared;

    descSet_ = svcs_->descPool().allocate(shared.descLayout.get());

    {
        // Host-visible vertex buffer: the 48-byte quad is memcpy'd once,
        // no staging submit needed.
        core::BufferDesc bdesc{};
        bdesc.size = sizeof(shaders::kQuadVerts);
        bdesc.usage = core::BufferUsage::Vertex;
        bdesc.hostVisible = true;
        quadBuffer_ = core::Buffer(svcs_->allocator(), bdesc);
        std::memcpy(quadBuffer_.mappedData(), shaders::kQuadVerts,
                    sizeof(shaders::kQuadVerts));
    }
    inited_ = true;
}

bool ContourfEvalRendererVk::upload(
    std::span<const float> grid, uint32_t w, uint32_t h,
    plot::Range xRange, plot::Range yRange,
    std::span<const float> levels,
    std::span<const plot::Color> bandColors,
    bool originLower) {
    if (!inited_) init();
    const vk::Device device = svcs_->device();
    const vk::Queue queue = svcs_->graphicsQueue();
    const vk::CommandPool pool = svcs_->graphicsPool();
    const VmaAllocator allocator = svcs_->allocator();

    if (w < 2 || h < 2 || grid.size() < size_t(w) * h ||
        levels.empty() || levels.size() > kMaxLevels ||
        bandColors.size() != levels.size())
        return false;

    // Pack all three textures into one staging buffer: field (R32F),
    // band colours (RGBA8 LUT), level boundaries (R32F 1×N).
    const uint32_t nb = uint32_t(bandColors.size());
    std::vector<uint8_t> lut(nb * 4);
    for (uint32_t i = 0; i < nb; ++i) {
        const auto& c = bandColors[i];
        lut[i * 4 + 0] = uint8_t(std::clamp(c.r, 0.0f, 1.0f) * 255.0f);
        lut[i * 4 + 1] = uint8_t(std::clamp(c.g, 0.0f, 1.0f) * 255.0f);
        lut[i * 4 + 2] = uint8_t(std::clamp(c.b, 0.0f, 1.0f) * 255.0f);
        lut[i * 4 + 3] = uint8_t(std::clamp(c.a, 0.0f, 1.0f) * 255.0f);
    }
    const vk::DeviceSize gridBytes =
        vk::DeviceSize(size_t(w) * h * sizeof(float));
    const vk::DeviceSize bandBytes = vk::DeviceSize(nb * 4);
    std::vector<std::byte> stagingData;
    stagingData.reserve(size_t(gridBytes + bandBytes +
                               levels.size() * sizeof(float)));
    auto append = [&](std::span<const std::byte> b) {
        stagingData.insert(stagingData.end(), b.begin(), b.end());
    };
    append(std::as_bytes(grid.first(size_t(w) * h)));
    append(std::as_bytes(std::span{lut}));
    append(std::as_bytes(levels));

    const PendingImage pending[3] = {
        {&gridImage_, vk::Format::eR32Sfloat, w, h, 0},
        {&bandImage_, vk::Format::eR8G8B8A8Unorm, nb, 1, gridBytes},
        {&levelImage_, vk::Format::eR32Sfloat, uint32_t(levels.size()), 1,
         gridBytes + bandBytes},
    };
    uploadImages(device, queue, pool, allocator, pending, stagingData);

    gridView_ = makeView(device, gridImage_.handle(), vk::Format::eR32Sfloat);
    bandView_ = makeView(device, bandImage_.handle(),
                         vk::Format::eR8G8B8A8Unorm);
    levelView_ = makeView(device, levelImage_.handle(),
                          vk::Format::eR32Sfloat);

    // Bind all three textures.
    vk::DescriptorImageInfo infos[3];
    for (uint32_t i = 0; i < 3; ++i) {
        infos[i].setSampler(shared_->sampler.get())
               .setImageView(i == 0 ? gridView_.get()
                                    : i == 1 ? bandView_.get()
                                             : levelView_.get())
               .setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);
    }
    vk::WriteDescriptorSet writes[3];
    for (uint32_t i = 0; i < 3; ++i) {
        writes[i].setDstSet(descSet_).setDstBinding(i)
            .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
            .setImageInfo(infos[i]);
    }
    device.updateDescriptorSets(writes, {});

    gridXRange_ = xRange;
    gridYRange_ = yRange;
    numLevels_ = uint32_t(levels.size());
    numBands_ = numLevels_ - 1;
    originLower_ = originLower;
    return true;
}

void ContourfEvalRendererVk::draw(Cmd& cmdRef, plot::Rect2D rect,
                                  const plot::Transform2D& transform) const {
    const auto cmd = vkCmd(cmdRef);
    if (!inited_ || !quadBuffer_.handle()) return;

    struct PC {
        float viewMinX, viewMinY, viewSpanX, viewSpanY;
        float gridXMin, gridXMax, gridYMin, gridYMax;
        float sxCode, sxP1, sxP2, sxPad;
        float syCode, syP1, syP2, syPad;
        float prCode, thetaOff, thetaDir, prPad;
        float valueMin, valueMax;
        float interp, rgba;
        float pad0, pad1;
    } pc;
    pc.viewMinX = transform.view.x.min;
    pc.viewMinY = transform.view.y.min;
    pc.viewSpanX = transform.view.x.span();
    pc.viewSpanY = transform.view.y.span();
    pc.gridXMin = gridXRange_.min;
    pc.gridXMax = gridXRange_.max;
    pc.gridYMin = gridYRange_.min;
    pc.gridYMax = gridYRange_.max;
    pc.sxCode = static_cast<float>(static_cast<int>(transform.codeX()));
    pc.sxP1 = transform.scaleX.param1;
    pc.sxP2 = transform.scaleX.param2;
    pc.sxPad = transform.scaleX.param3;
    pc.syCode = static_cast<float>(static_cast<int>(transform.codeY()));
    pc.syP1 = transform.scaleY.param1;
    pc.syP2 = transform.scaleY.param2;
    pc.syPad = transform.scaleY.param3;
    pc.prCode = static_cast<float>(static_cast<int>(transform.projection.kind));
    pc.thetaOff = transform.projection.thetaOffset;
    pc.thetaDir = transform.projection.thetaDir;
    pc.prPad = originLower_ ? 1.0f : 0.0f;
    pc.valueMin = 0.0f;
    pc.valueMax = 1.0f;
    pc.interp = 0.0f;
    pc.rgba = 0.0f;
    pc.pad0 = static_cast<float>(numLevels_);
    pc.pad1 = static_cast<float>(numBands_);

    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, shared_->pipeline.get());
    cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
                           shared_->pipelineLayout.get(), 0, descSet_, {});
    cmd.pushConstants(shared_->pipelineLayout.get(),
                      vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment,
                      0, sizeof(PC), &pc);

    vk::Viewport vp;
    vp.setX(static_cast<float>(rect.x))
       .setY(static_cast<float>(rect.y))
       .setWidth(static_cast<float>(rect.width))
       .setHeight(static_cast<float>(rect.height))
       .setMinDepth(0.0f).setMaxDepth(1.0f);
    cmd.setViewport(0, vp);
    cmd.setScissor(0, vkScissor2(rect));

    std::array<vk::Buffer, 1> buf = {quadBuffer_.handle()};
    std::array<vk::DeviceSize, 1> off = {0};
    cmd.bindVertexBuffers(0, buf, off);
    cmd.draw(6, 1, 0, 0);
}

std::unique_ptr<ContourfEvalRenderer> makeContourfEvalVk(VulkanGpuServices& svcs) {
    return std::make_unique<ContourfEvalRendererVk>(svcs);
}

} // namespace volcano::render::primitives

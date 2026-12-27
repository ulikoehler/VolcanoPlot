// volcano/render/primitives/HeatmapRendererDraw.cpp — heatmap quad draw
#include "volcano/render/primitives/HeatmapRenderer.hpp"
#include "../VkFactory.hpp"
#include "../VulkanGpuServices.hpp"
#include <volcano/core/PipelineCache.hpp>
#include <volcano/core/DescriptorPool.hpp>
#include <volcano/core/CommandBuffer.hpp>
#include <volcano/plot/Transform.hpp>
#include <volcano/plot/Colormap.hpp>
#include "../shaders/TransformGlsl.hpp"
#include <array>
#include <format>
#include <stdexcept>
#include <string>
#include <volcano/core/ShaderModule.hpp>
#include <volcano/core/Image.hpp>

#include "HeatmapRendererInternal.hpp"

namespace volcano::render::primitives {

void HeatmapRendererVk::draw(Cmd& cmdRef, plot::Rect2D rect,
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
    pc.valueMin = valueMin_;
    pc.valueMax = valueMax_;
    pc.interp = static_cast<float>(interpMode_);
    pc.rgba = rgbaMode_ ? 1.0f : 0.0f;
    pc.pad0 = nanTransparent_ ? 1.0f : 0.0f;
    pc.pad1 = 0.0f;

    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline_.get());
    cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, pipelineLayout_.get(), 0, descSet_, {});
    cmd.pushConstants(pipelineLayout_.get(),
                      vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment,
                      0, sizeof(PC), &pc);

    vk::Viewport vp;
    vp.setX(static_cast<float>(rect.x))
       .setY(static_cast<float>(rect.y))
       .setWidth(static_cast<float>(rect.width))
       .setHeight(static_cast<float>(rect.height))
       .setMinDepth(0.0f).setMaxDepth(1.0f);
    cmd.setViewport(0, vp);
    cmd.setScissor(0, vkScissor(rect));

    std::array<vk::Buffer, 1> buf = { quadBuffer_.handle() };
    std::array<vk::DeviceSize, 1> off = {0};
    cmd.bindVertexBuffers(0, buf, off);
    cmd.draw(6, 1, 0, 0);
}

} // namespace volcano::render::primitives

# Component: volcano_render
# Render passes, pipelines, MSAA, frame orchestration.

set(VOLCANO_RENDER_SOURCES
    ${VOLCANO_ROOT}/src/render/RenderPass.cpp
    ${VOLCANO_ROOT}/src/render/Frame.cpp
    ${VOLCANO_ROOT}/src/render/Renderer.cpp
    ${VOLCANO_ROOT}/src/render/RendererFrame.cpp
    ${VOLCANO_ROOT}/src/render/RendererText.cpp
    ${VOLCANO_ROOT}/src/render/RendererTextTicks.cpp
    ${VOLCANO_ROOT}/src/render/RendererTextLayout.cpp
    ${VOLCANO_ROOT}/src/render/RendererAxesDecor.cpp
    ${VOLCANO_ROOT}/src/render/RendererPolar.cpp
    ${VOLCANO_ROOT}/src/render/RendererGeo.cpp
    ${VOLCANO_ROOT}/src/render/RendererLegend.cpp
    ${VOLCANO_ROOT}/src/render/RendererLegendPaint.cpp
    ${VOLCANO_ROOT}/src/render/RendererColorbar.cpp
    ${VOLCANO_ROOT}/src/render/RendererAnnotations.cpp
    ${VOLCANO_ROOT}/src/render/RendererSave.cpp
    ${VOLCANO_ROOT}/src/render/RendererExport.cpp
    ${VOLCANO_ROOT}/src/render/Offload.cpp
    ${VOLCANO_ROOT}/src/render/VulkanGpuServices.cpp
    ${VOLCANO_ROOT}/src/render/VulkanGpuServicesRenderers.cpp
    ${VOLCANO_ROOT}/src/render/VulkanGpuServicesCompute.cpp
    ${VOLCANO_ROOT}/src/render/VulkanGpuServicesTess.cpp
    ${VOLCANO_ROOT}/src/render/MplCanvas.cpp
    ${VOLCANO_ROOT}/src/render/MplCanvasReplay.cpp
    ${VOLCANO_ROOT}/src/render/MplCanvasExecPath.cpp
    ${VOLCANO_ROOT}/src/render/MplCanvasExecText.cpp
    ${VOLCANO_ROOT}/src/render/MplCanvasExecInstances.cpp
    ${VOLCANO_ROOT}/src/render/primitives/PointRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/LineRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/BarRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/FillRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/EnvelopeRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/LineSegmentRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/PieRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/HeatmapRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/ContourfEvalRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/HeatmapRendererDraw.cpp
    ${VOLCANO_ROOT}/src/render/primitives/SurfaceRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/SpineRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/SpineRendererDraw.cpp
    ${VOLCANO_ROOT}/src/render/primitives/SpineRendererBase.cpp
    ${VOLCANO_ROOT}/src/render/primitives/InstancedPathRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/GpuLineRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/GpuLineRendererEnvelope.cpp
    ${VOLCANO_ROOT}/src/render/primitives/GpuLineRendererTess.cpp
    ${VOLCANO_ROOT}/src/render/primitives/ReduceRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/EvalRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/KdeEvalRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/Grid3DRenderer.cpp
    ${VOLCANO_ROOT}/src/render/TickLayout.cpp
    ${VOLCANO_ROOT}/src/render/VectorWriters.cpp
    ${VOLCANO_ROOT}/src/render/VectorWritersSvg.cpp
    ${VOLCANO_ROOT}/src/render/VectorWritersPdf.cpp
    ${VOLCANO_ROOT}/src/render/VectorWritersEps.cpp
    ${VOLCANO_ROOT}/src/render/VectorWritersPgf.cpp
    ${VOLCANO_ROOT}/src/render/VectorRenderer.cpp
    ${VOLCANO_ROOT}/src/render/VectorRendererAxes.cpp
    ${VOLCANO_ROOT}/src/render/VectorRendererLabels.cpp
    ${VOLCANO_ROOT}/src/render/VectorRendererAnnotations.cpp
    ${VOLCANO_ROOT}/src/render/VectorRendererLegend.cpp
    ${VOLCANO_ROOT}/src/render/VectorRendererLegendBox.cpp
    ${VOLCANO_ROOT}/src/render/VectorRendererColorbar.cpp
)

volcano_add_component(volcano_render
    SOURCES ${VOLCANO_RENDER_SOURCES}
    PUBLIC_LINK volcano_core volcano_plot volcano_text volcano_encode
    PUBLIC_INC include/volcano/render
)

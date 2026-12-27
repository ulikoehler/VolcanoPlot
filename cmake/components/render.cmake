# Component: volcano_render
# Render passes, pipelines, MSAA, frame orchestration.

set(VOLCANO_RENDER_SOURCES
    ${VOLCANO_ROOT}/src/render/RenderPass.cpp
    ${VOLCANO_ROOT}/src/render/Frame.cpp
    ${VOLCANO_ROOT}/src/render/Renderer.cpp
    ${VOLCANO_ROOT}/src/render/Offload.cpp
    ${VOLCANO_ROOT}/src/render/VulkanGpuServices.cpp
    ${VOLCANO_ROOT}/src/render/MplCanvas.cpp
    ${VOLCANO_ROOT}/src/render/primitives/PointRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/LineRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/BarRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/FillRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/EnvelopeRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/LineSegmentRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/PieRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/HeatmapRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/ContourfEvalRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/SurfaceRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/SpineRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/SpineRendererBase.cpp
    ${VOLCANO_ROOT}/src/render/primitives/InstancedPathRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/GpuLineRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/ReduceRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/EvalRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/KdeEvalRenderer.cpp
    ${VOLCANO_ROOT}/src/render/primitives/Grid3DRenderer.cpp
    ${VOLCANO_ROOT}/src/render/TickLayout.cpp
    ${VOLCANO_ROOT}/src/render/VectorWriters.cpp
    ${VOLCANO_ROOT}/src/render/VectorRenderer.cpp
)

volcano_add_component(volcano_render
    SOURCES ${VOLCANO_RENDER_SOURCES}
    PUBLIC_LINK volcano_core volcano_plot volcano_text volcano_encode
    PUBLIC_INC include/volcano/render
)

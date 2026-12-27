# Component: volcano_compute
# Vulkan compute kernel layer for data-parallel column transforms
# (median/mask/reductions/scan/searchsorted) — see issue #10.
# Native builds only; links the backend for the shared GpuContext.

set(VOLCANO_COMPUTE_SOURCES
    ${VOLCANO_ROOT}/src/compute/Context.cpp
    ${VOLCANO_ROOT}/src/compute/Kernels.cpp
    ${VOLCANO_ROOT}/src/compute/Ops.cpp
    ${VOLCANO_ROOT}/src/compute/CpuOps.cpp
)

volcano_add_component(volcano_compute
    SOURCES ${VOLCANO_COMPUTE_SOURCES}
    PUBLIC_LINK volcano_backend
    PUBLIC_INC include/volcano/compute
    PRIVATE_INC src/compute
)

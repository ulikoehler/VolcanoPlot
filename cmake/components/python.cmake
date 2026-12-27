# python.cmake — pybind11 `volcanoplot` Python module
#
# Builds a `volcanoplot` extension module exposing the headless rendering
# path (Figure/Axes/plot/scatter/bar/imshow/savefig).
# Requires Python3 development headers; pybind11 comes from FetchContent.

find_package(Python3 COMPONENTS Interpreter Development.Module QUIET)
if(NOT Python3_Development.Module_FOUND)
    message(WARNING
        "VOLCANO_BUILD_PYTHON: Python3 development files not found — "
        "skipping the volcanoplot module")
    return()
endif()

FetchContent_Declare(
    pybind11
    GIT_REPOSITORY https://github.com/pybind/pybind11.git
    GIT_TAG        v3.1.0
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(pybind11)

pybind11_add_module(volcanoplot
    ${CMAKE_CURRENT_SOURCE_DIR}/python/volcanoplot.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/animation.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/artist_api.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/axes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/axis.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/cm.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/collections_mod.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/colorbar_class.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/colorbar_submod.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/compute.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/colors.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/containers.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/contour.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/dates.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/events.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/figure.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/image.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/layout.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/legend.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/misc.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/offsetbox.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/patch_collection.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/patches_mod.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/path.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/patheffects.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/pyplot.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/sankey.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/scale.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/spines.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/submodules_b.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/table.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/text_artists.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/tick_artists.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/ticker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/transforms.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/tri.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/python/bindings/groups/units.cpp
)

target_link_libraries(volcanoplot PRIVATE
    volcano_backend volcano_render volcano_plot volcano_text volcano_encode
    volcano_compute
)

set_target_properties(volcanoplot PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/python"
)

message(STATUS "volcanoplot Python module: ${Python3_VERSION} -> build/python/")

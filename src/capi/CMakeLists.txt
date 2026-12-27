# src/capi/CMakeLists.txt — stable C ABI shared library (libvolcanocapi)
#
# Wraps the headless render path for non-C++ consumers (Rust, C, Go…).
# Requires the headless backend; links the same static component
# libraries as the volcano_headless CLI.

if(NOT VOLCANO_BUILD_HEADLESS_BACKEND)
    return()
endif()

add_library(volcanocapi SHARED Capi.cpp)
target_include_directories(volcanocapi PUBLIC
    ${VOLCANO_ROOT}/include)
target_link_libraries(volcanocapi PRIVATE
    volcano_backend volcano_render volcano_plot volcano_text
    volcano_encode volcano_compute)
if(VOLCANO_RUNTIME_SHADER_COMPILE)
    target_link_libraries(volcanocapi PRIVATE ${VOLCANO_SHADERC_LINK})
    target_compile_definitions(volcanocapi PRIVATE
        VOLCANO_RUNTIME_SHADER_COMPILE=1)
endif()
set_target_properties(volcanocapi PROPERTIES
    OUTPUT_NAME volcanocapi
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR})

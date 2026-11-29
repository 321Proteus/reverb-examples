set(RVX_VST2_SDK "${RVX_SDK_ROOT}/vstsdk2.4")

set(RVX_VST2_SDK_SOURCES
    "${RVX_VST2_SDK}/public.sdk/source/vst2.x/audioeffect.cpp"
    "${RVX_VST2_SDK}/public.sdk/source/vst2.x/audioeffectx.cpp"
)
rvx_sdk_sources(${RVX_VST2_SDK_SOURCES})

# Steinberg C++ wrapper (the editor bridge and entry points are compiled into each
# plugin, so rvx_ui is linked once, in the order rvx_add_plugin sets up).
add_library(rvx_vst2 STATIC)
target_sources(rvx_vst2 PRIVATE
    ${RVX_VST2_SDK_SOURCES}
)
target_include_directories(rvx_vst2 PUBLIC
    common
    "${RVX_VST2_SDK}"
    "${RVX_VST2_SDK}/public.sdk/source/vst2.x"
)
target_include_directories(rvx_vst2 PUBLIC "$<TARGET_PROPERTY:rvx_ui,INTERFACE_INCLUDE_DIRECTORIES>")
set_target_properties(rvx_vst2 PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
# The 2006 SDK narrows int to char in a braced initializer (audioeffect.cpp)
# and uses strncpy/strncat (flagged by the Windows CRT headers).
target_compile_options(rvx_vst2 PRIVATE "$<$<CXX_COMPILER_ID:Clang,AppleClang>:-Wno-c++11-narrowing>")
target_compile_definitions(rvx_vst2 PUBLIC _CRT_SECURE_NO_WARNINGS)
if(UNIX AND NOT APPLE)
    # aeffect.h defines VSTCALLBACK as __cdecl for every GCC that is not Apple's.
    target_compile_definitions(rvx_vst2 PUBLIC "__cdecl=")
endif()

# Glue compiled into each plugin: module entry points (so the exports are never
# dropped from a static library) and the AEffEditor bridge.
set(RVX_VST2_GLUE
    "${CMAKE_CURRENT_SOURCE_DIR}/common/entry.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/common/editor_bridge.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/common/rvx_vst2.h"
)

add_subdirectory(buzz)
add_subdirectory(fuzz)

cmake_minimum_required(VERSION 3.25)

if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "")
endif()
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

project(reverb_examples C CXX)
if(APPLE)
    enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

set(RVX_SDK_ROOT "$ENV{HOME}/Downloads/rv_sdks" CACHE PATH "Directory holding vstsdk2.4, vst3sdk and clap")
foreach(sdk vstsdk2.4 vst3sdk clap)
    if(NOT EXISTS "${RVX_SDK_ROOT}/${sdk}")
        message(FATAL_ERROR "RVX_SDK_ROOT=${RVX_SDK_ROOT} has no ${sdk}")
    endif()
endforeach()
set(RVX_LV2_ROOT "${RVX_SDK_ROOT}/lv2" CACHE PATH "The LV2 headers: a checkout of the lv2/lv2 repository (include/lv2/...)")
if(NOT EXISTS "${RVX_LV2_ROOT}/include/lv2/core/lv2.h")
    message(FATAL_ERROR "RVX_LV2_ROOT=${RVX_LV2_ROOT} has no include/lv2/core/lv2.h")
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(rvx)
include(rvx_lv2)

add_subdirectory(common)    # shared UI (software canvas + per-OS views) and DSP helpers
add_subdirectory(vst2)      # Fuzz (effect), Buzz (instrument)
add_subdirectory(vst3)      # Crush (effect), Brush (instrument)
add_subdirectory(clap)      # Tremble (effect), Treble (instrument)
add_subdirectory(lv2)       # Pump (effect), Thump (instrument)

rvx_add_preview()           # rvx_ui_preview: every editor rendered offscreen

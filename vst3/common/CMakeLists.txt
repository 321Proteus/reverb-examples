# The SDK's cmake/ and vstgui4/ submodules are empty here, so the few SDK
# sources a plugin needs are compiled by hand instead of smtg_add_vst3plugin.
set(SDK "${RVX_SDK_ROOT}/vst3sdk")

set(SDK_SOURCES
    base/source/baseiids.cpp
    base/source/fbuffer.cpp
    base/source/fdebug.cpp
    base/source/fobject.cpp
    base/source/fstreamer.cpp
    base/source/fstring.cpp
    base/source/updatehandler.cpp
    base/thread/source/flock.cpp
    pluginterfaces/base/conststringtable.cpp
    pluginterfaces/base/coreiids.cpp
    pluginterfaces/base/funknown.cpp
    pluginterfaces/base/ustring.cpp
    public.sdk/source/common/pluginview.cpp
    public.sdk/source/main/pluginfactoryvst3.cpp
    public.sdk/source/vst/vstaudioeffect.cpp
    public.sdk/source/vst/vstbus.cpp
    public.sdk/source/vst/vstcomponent.cpp
    public.sdk/source/vst/vstcomponentbase.cpp
    public.sdk/source/vst/vsteditcontroller.cpp
    public.sdk/source/vst/vstinitiids.cpp
    public.sdk/source/vst/vstparameters.cpp
)
list(TRANSFORM SDK_SOURCES PREPEND "${SDK}/")

if(APPLE)
    set(ENTRY_SOURCE public.sdk/source/main/macmain.cpp)
elseif(WIN32)
    set(ENTRY_SOURCE public.sdk/source/main/dllmain.cpp)
else()
    set(ENTRY_SOURCE public.sdk/source/main/linuxmain.cpp)
endif()

add_library(rvx_vst3sdk STATIC)
target_sources(rvx_vst3sdk PRIVATE ${SDK_SOURCES})
# SYSTEM: the 3.6.8 headers warn under -Wextra / -Wpragma-pack in our own sources.
target_include_directories(rvx_vst3sdk SYSTEM PUBLIC "${SDK}")
# 3.6.8 predates current compilers: no warnings from it, and no deprecation noise.
target_compile_definitions(rvx_vst3sdk PUBLIC
    "$<IF:$<CONFIG:Debug>,DEVELOPMENT=1,RELEASE=1>"
    _CRT_SECURE_NO_WARNINGS _SILENCE_ALL_CXX17_DEPRECATION_WARNINGS)
set_target_properties(rvx_vst3sdk PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
rvx_sdk_sources(${SDK_SOURCES})

# bundleEntry/bundleExit, InitDll/ExitDll or ModuleEntry/ModuleExit. Linked as
# objects (not an archive) so the exported entry points are never dropped.
add_library(rvx_vst3_entry OBJECT "${SDK}/${ENTRY_SOURCE}")
target_link_libraries(rvx_vst3_entry PRIVATE rvx_vst3sdk)
set_target_properties(rvx_vst3_entry PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
rvx_sdk_sources("${SDK}/${ENTRY_SOURCE}")

add_library(rvx_vst3_glue STATIC)
target_sources(rvx_vst3_glue PRIVATE
    rvx/vst3.h
    controller.cpp
    view.cpp
)
target_include_directories(rvx_vst3_glue PUBLIC .)
target_link_libraries(rvx_vst3_glue PUBLIC rvx_vst3sdk rvx_ui)
set_target_properties(rvx_vst3_glue PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
rvx_enable_warnings(rvx_vst3_glue)
if(APPLE)
    # rvx_ui is needed both before (by the plugin) and after the glue in link order.
    target_link_options(rvx_vst3_glue INTERFACE "LINKER:-no_warn_duplicate_libraries")
endif()

# Everything a plugin module needs besides its own sources.
function(rvx_vst3_plugin target)
    target_sources(${target} PRIVATE $<TARGET_OBJECTS:rvx_vst3_entry>)
    target_link_libraries(${target} PRIVATE rvx_vst3_glue)
endfunction()

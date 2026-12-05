# LV2 bundles: a DSP binary, a separate UI binary and their Turtle.
#
#   rvx_add_lv2(<Name> ENTRY lv2_descriptor|lv2_lib_descriptor
#               DSP_SOURCES <files...> UI_SOURCES <files...> SKIN <skin.cpp>
#               TTL <files...>)
#
# Lays out ${RVX_OUT_DIR}/lv2/<Name>.lv2/:
#
#   manifest.ttl     configured at configure time from manifest.ttl.in (current
#                    source dir), which can use
#                      @RVX_LV2_EXT@       .dylib / .dll / .so
#                      @RVX_LV2_UI_CLASS@  CocoaUI / WindowsUI / X11UI
#   <TTL files>      copied as they are (the rdfs:seeAlso targets)
#   <Name><ext>      DSP, target rvx_<name>, exports ENTRY only; no GUI code
#   <Name>_ui<ext>   UI, target rvx_<name>_ui, exports lv2ui_descriptor only;
#                    links rvx_ui and the SKIN
#
# LV2 bundles are plain directories on every OS (no CFBundle on macOS). With
# RVX_STRIPPED_COPIES the same bundle goes to <build>/stripped/lv2/ with
# stripped binaries.

if(APPLE)
    set(RVX_LV2_EXT ".dylib")
    set(RVX_LV2_UI_CLASS "CocoaUI")
elseif(WIN32)
    set(RVX_LV2_EXT ".dll")
    set(RVX_LV2_UI_CLASS "WindowsUI")
else()
    set(RVX_LV2_EXT ".so")
    set(RVX_LV2_UI_CLASS "X11UI")
endif()

# The Turtle of a bundle, into <dir>: manifest.ttl configured, the rest copied
function(rvx_lv2_turtle dir)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/manifest.ttl.in" "${dir}/manifest.ttl" @ONLY)
    foreach(ttl ${ARGN})
        configure_file("${CMAKE_CURRENT_SOURCE_DIR}/${ttl}" "${dir}/${ttl}" COPYONLY)
    endforeach()
endfunction()

# One binary of a bundle: output name and place, exports, signature, stripped copy
function(rvx_lv2_binary target name bundle entry)
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "${name}"
        PREFIX ""
        SUFFIX "${RVX_LV2_EXT}"
        LIBRARY_OUTPUT_DIRECTORY "${RVX_OUT_DIR}/lv2/${bundle}"
        CXX_VISIBILITY_PRESET hidden
        C_VISIBILITY_PRESET hidden
        OBJCXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON)
    target_link_libraries(${target} PRIVATE rvx_lv2_glue rvx_dsp)
    rvx_enable_warnings(${target})
    rvx_limit_exports(${target} ${entry})

    if(APPLE)
        # The linker only ad-hoc signs the arm64 slice
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND codesign --force --sign - "$<TARGET_FILE:${target}>"
            VERBATIM)
    endif()

    if(NOT RVX_STRIPPED_COPIES)
        return()
    endif()
    set(copy "${CMAKE_BINARY_DIR}/stripped/lv2/${bundle}/$<TARGET_FILE_NAME:${target}>")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:${target}>" "${copy}"
        VERBATIM)
    if(APPLE)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND strip -x "${copy}"
            COMMAND codesign --force --sign - "${copy}"
            COMMENT "Stripped copy of ${name}"
            VERBATIM)
    elseif(NOT WIN32)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_STRIP} --strip-all "${copy}"
            COMMENT "Stripped copy of ${name}"
            VERBATIM)
    endif()
endfunction()

function(rvx_add_lv2 name)
    cmake_parse_arguments(P "" "ENTRY;SKIN" "DSP_SOURCES;UI_SOURCES;TTL" ${ARGN})
    string(TOLOWER "${name}" lower)
    set(bundle "${name}.lv2")

    rvx_lv2_turtle("${RVX_OUT_DIR}/lv2/${bundle}" ${P_TTL})
    if(RVX_STRIPPED_COPIES)
        rvx_lv2_turtle("${CMAKE_BINARY_DIR}/stripped/lv2/${bundle}" ${P_TTL})
    endif()

    add_library(rvx_${lower} MODULE ${P_DSP_SOURCES} ${P_TTL} manifest.ttl.in)
    rvx_lv2_binary(rvx_${lower} "${name}" "${bundle}" ${P_ENTRY})

    get_filename_component(skin "${P_SKIN}" ABSOLUTE)
    add_library(rvx_${lower}_ui MODULE ${P_UI_SOURCES} "${skin}")
    target_link_libraries(rvx_${lower}_ui PRIVATE rvx_ui)
    rvx_lv2_binary(rvx_${lower}_ui "${name}_ui" "${bundle}" lv2ui_descriptor)
    set_property(GLOBAL APPEND PROPERTY RVX_SKINS "${lower}=${skin}")
    # The skin includes the SDK-free rvx/lv2_range.h
    set_property(GLOBAL APPEND PROPERTY RVX_SKIN_INCLUDES "${PROJECT_SOURCE_DIR}/lv2/common")
endfunction()

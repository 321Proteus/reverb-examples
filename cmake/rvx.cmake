# Helpers shared by every example plugin.
#
#   rvx_add_plugin(<target> FORMAT vst2|vst3|clap NAME <display name>
#                  BUNDLE_ID <reverse dns> SKIN <skin.cpp> SOURCES <files...>)
#
# SKIN is the plugin's editor (see common/ui/rvx/ui.h): it is compiled into
# the plugin and also into rvx_ui_preview, so it must not use the SDK.
#
# Builds a MODULE library laid out the way hosts (and REverb's minihost) expect:
#
#   format  macOS                              Windows                                  Linux
#   vst2    <Name>.vst/Contents/MacOS/<Name>   <Name>.dll                               <Name>.so
#   vst3    <Name>.vst3/Contents/MacOS/<Name>  <Name>.vst3/Contents/x86_64-win/<Name>.vst3  <Name>.vst3/Contents/x86_64-linux/<Name>.so
#   clap    <Name>.clap/Contents/MacOS/<Name>  <Name>.clap                              <Name>.clap
#
# Output lands in ${CMAKE_BINARY_DIR}/out/<format>/. Only the format's entry
# points are exported (exported-symbols list, .def file or version script).
#
# With RVX_STRIPPED_COPIES (ON), a stripped copy of each plugin also goes to
# ${CMAKE_BINARY_DIR}/stripped/<format>/, laid out the same way. The normal
# builds keep their symbols, which IDA prefers over the names REverb gives;
# the stripped copies show REverb's labelling.

option(RVX_STRIPPED_COPIES "Also write stripped copies of the plugins to <build>/stripped" ON)

set(RVX_OUT_DIR "${CMAKE_BINARY_DIR}/out")

function(rvx_exports format out_var)
    if(format STREQUAL "vst2")
        set(syms VSTPluginMain)
        if(APPLE)
            list(APPEND syms main_macho)
        elseif(WIN32)
            list(APPEND syms main=VSTPluginMain)    # legacy name, as a .def alias
        endif()
    elseif(format STREQUAL "vst3")
        set(syms GetPluginFactory)
        if(APPLE)
            list(APPEND syms bundleEntry bundleExit)
        elseif(WIN32)
            list(APPEND syms InitDll ExitDll)
        else()
            list(APPEND syms ModuleEntry ModuleExit)
        endif()
    elseif(format STREQUAL "clap")
        set(syms clap_entry)
    else()
        message(FATAL_ERROR "rvx: unknown format ${format}")
    endif()
    set(${out_var} ${syms} PARENT_SCOPE)
endfunction()

# Exports only the given C symbols from <target>: an exported-symbols list
# (macOS), a .def file (Windows, NAME=OTHER aliases allowed) or a version
# script (Linux, which also links with --no-undefined).
function(rvx_limit_exports target)
    set(syms ${ARGN})
    set(gen "${CMAKE_CURRENT_BINARY_DIR}/${target}_exports")
    if(APPLE)
        list(TRANSFORM syms PREPEND "_")    # Mach-O C symbols carry a leading underscore
        list(JOIN syms "\n" text)
        file(WRITE "${gen}.txt" "${text}\n")
        target_link_options(${target} PRIVATE "LINKER:-exported_symbols_list,${gen}.txt")
    elseif(WIN32)
        list(JOIN syms "\n    " text)
        file(WRITE "${gen}.def" "EXPORTS\n    ${text}\n")
        target_sources(${target} PRIVATE "${gen}.def")
    else()
        list(JOIN syms "; " text)
        file(WRITE "${gen}.map" "{\n    global: ${text};\n    local: *;\n};\n")
        target_link_options(${target} PRIVATE "LINKER:--version-script=${gen}.map" "LINKER:--no-undefined")
    endif()
endfunction()

function(rvx_add_plugin target)
    cmake_parse_arguments(P "" "FORMAT;NAME;BUNDLE_ID;SKIN" "SOURCES" ${ARGN})
    if(NOT P_NAME)
        set(P_NAME ${target})
    endif()

    add_library(${target} MODULE ${P_SOURCES})
    if(P_SKIN)
        get_filename_component(skin "${P_SKIN}" ABSOLUTE)
        target_sources(${target} PRIVATE "${skin}")
        string(TOLOWER "${P_NAME}" spec)
        set_property(GLOBAL APPEND PROPERTY RVX_SKINS "${spec}=${skin}")
    endif()
    target_link_libraries(${target} PRIVATE rvx_ui rvx_dsp)
    rvx_enable_warnings(${target})
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "${P_NAME}"
        PREFIX ""
        CXX_VISIBILITY_PRESET hidden
        C_VISIBILITY_PRESET hidden
        OBJCXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON)

    rvx_exports(${P_FORMAT} syms)
    rvx_limit_exports(${target} ${syms})
    set(gen "${CMAKE_CURRENT_BINARY_DIR}/${target}_exports")

    if(APPLE)
        set(ext ${P_FORMAT})
        if(P_FORMAT STREQUAL "vst2")
            set(ext vst)
        endif()
        set(RVX_EXECUTABLE "${P_NAME}")
        set(RVX_BUNDLE_ID "${P_BUNDLE_ID}")
        set(RVX_NAME "${P_NAME}")
        configure_file("${PROJECT_SOURCE_DIR}/cmake/Info.plist.in" "${gen}.plist" @ONLY)
        set_target_properties(${target} PROPERTIES
            BUNDLE TRUE
            BUNDLE_EXTENSION ${ext}
            MACOSX_BUNDLE_INFO_PLIST "${gen}.plist"
            LIBRARY_OUTPUT_DIRECTORY "${RVX_OUT_DIR}/${P_FORMAT}")
        target_link_libraries(${target} PRIVATE "-framework CoreFoundation")
        # The linker only ad-hoc signs the arm64 slice, and not the bundle;
        # sign the whole bundle (both slices + Info.plist) so it verifies
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:${target}>"
            VERBATIM)
    elseif(WIN32)
        if(P_FORMAT STREQUAL "vst2")
            set_target_properties(${target} PROPERTIES SUFFIX ".dll"
                LIBRARY_OUTPUT_DIRECTORY "${RVX_OUT_DIR}/vst2")
        elseif(P_FORMAT STREQUAL "vst3")
            set_target_properties(${target} PROPERTIES SUFFIX ".vst3"
                LIBRARY_OUTPUT_DIRECTORY "${RVX_OUT_DIR}/vst3/${P_NAME}.vst3/Contents/x86_64-win")
        else()
            set_target_properties(${target} PROPERTIES SUFFIX ".clap"
                LIBRARY_OUTPUT_DIRECTORY "${RVX_OUT_DIR}/clap")
        endif()
    else()
        if(P_FORMAT STREQUAL "vst2")
            set_target_properties(${target} PROPERTIES SUFFIX ".so"
                LIBRARY_OUTPUT_DIRECTORY "${RVX_OUT_DIR}/vst2")
        elseif(P_FORMAT STREQUAL "vst3")
            set_target_properties(${target} PROPERTIES SUFFIX ".so"
                LIBRARY_OUTPUT_DIRECTORY "${RVX_OUT_DIR}/vst3/${P_NAME}.vst3/Contents/x86_64-linux")
        else()
            set_target_properties(${target} PROPERTIES SUFFIX ".clap"
                LIBRARY_OUTPUT_DIRECTORY "${RVX_OUT_DIR}/clap")
        endif()
    endif()

    if(RVX_STRIPPED_COPIES)
        rvx_stripped_copy(${target} ${P_FORMAT} ${P_NAME})
    endif()
endfunction()

# Copies the built plugin (whole bundle where there is one) to
# <build>/stripped/<format>/ and strips the copy's binary:
#   macOS   strip -x (local symbols; the exports stay), then an ad-hoc
#           re-signature of the bundle, which arm64 needs to load
#   Linux   strip --strip-all (.dynsym, so the exports, stays)
#   Windows nothing to strip: a release PE without /debug has no symbols
function(rvx_stripped_copy target format name)
    set(dst "${CMAKE_BINARY_DIR}/stripped/${format}")
    if(APPLE)
        set(bundle "$<TARGET_BUNDLE_DIR_NAME:${target}>")
        set(bin "${dst}/${bundle}/Contents/MacOS/$<TARGET_FILE_NAME:${target}>")
        # Runs after the signature of the original bundle (added first)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${dst}/${bundle}"
            COMMAND ${CMAKE_COMMAND} -E copy_directory "$<TARGET_BUNDLE_DIR:${target}>" "${dst}/${bundle}"
            COMMAND strip -x "${bin}"
            COMMAND codesign --force --sign - "${dst}/${bundle}"
            COMMENT "Stripped copy of ${name}"
            VERBATIM)
        return()
    endif()

    if(format STREQUAL "vst3")
        set(bundle "${name}.vst3")
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${dst}/${bundle}"
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${RVX_OUT_DIR}/vst3/${bundle}" "${dst}/${bundle}"
            VERBATIM)
        set(bin "${dst}/${bundle}/Contents/$<IF:$<BOOL:${WIN32}>,x86_64-win,x86_64-linux>/$<TARGET_FILE_NAME:${target}>")
    else()
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${dst}"
            COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:${target}>" "${dst}/"
            VERBATIM)
        set(bin "${dst}/$<TARGET_FILE_NAME:${target}>")
    endif()

    if(NOT WIN32)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_STRIP} --strip-all "${bin}"
            COMMENT "Stripped copy of ${name}"
            VERBATIM)
    endif()
endfunction()

# Warnings for our own code; SDK sources get none (see rvx_sdk_sources).
function(rvx_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W3 /we4715 /we4716)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wno-unused-parameter -Werror=return-type)
    endif()
endfunction()

# Marks third-party SDK sources: no warnings, they are not ours to fix.
function(rvx_sdk_sources)
    if(MSVC)
        set_source_files_properties(${ARGN} PROPERTIES COMPILE_OPTIONS "/w")
    else()
        set_source_files_properties(${ARGN} PROPERTIES COMPILE_OPTIONS "-w")
    endif()
endfunction()

# rvx_ui_preview <dir>: renders every plugin's editor (each SKIN given to
# rvx_add_plugin) offscreen into PNGs. Call after all plugins are added.
function(rvx_add_preview)
    if(CMAKE_CROSSCOMPILING)
        return()
    endif()
    get_property(skins GLOBAL PROPERTY RVX_SKINS)
    set(files "")
    set(decls "")
    set(table "")
    foreach(entry ${skins})
        string(REPLACE "=" ";" pair "${entry}")
        list(GET pair 0 name)
        list(GET pair 1 file)
        list(APPEND files "${file}")
        string(APPEND decls "RVX_DECLARE_EDITOR_SPEC(${name});\n")
        string(APPEND table "\trvx_editor_spec_${name},\n")
    endforeach()
    set(gen "${CMAKE_BINARY_DIR}/rvx_preview_specs.cpp")
    file(WRITE "${gen}.in" "// Generated by rvx_add_preview()\n#include \"rvx/ui.h\"\n\n${decls}\nusing spec_fn_t = const rvx::ui::editor_spec_t& (*)();\nextern const spec_fn_t rvx_preview_specs[] = {\n${table}\tnullptr,\n};\n")
    configure_file("${gen}.in" "${gen}" COPYONLY)
    add_executable(rvx_ui_preview "${PROJECT_SOURCE_DIR}/common/ui/preview.cpp" "${gen}" ${files})
    target_link_libraries(rvx_ui_preview PRIVATE rvx_ui rvx_dsp)
    get_property(dirs GLOBAL PROPERTY RVX_SKIN_INCLUDES)
    target_include_directories(rvx_ui_preview PRIVATE ${dirs})
    rvx_enable_warnings(rvx_ui_preview)
endfunction()

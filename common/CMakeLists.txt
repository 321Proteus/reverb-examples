add_library(rvx_dsp INTERFACE)
target_include_directories(rvx_dsp INTERFACE dsp)

add_library(rvx_ui STATIC)
target_include_directories(rvx_ui PUBLIC ui)
target_sources(rvx_ui PRIVATE
    ui/rvx/ui.h
    ui/canvas.cpp ui/canvas.h
    ui/font.h
    ui/themes.cpp
    ui/editor.cpp ui/view.h
    ui/panel.cpp ui/panel.h
)
set_target_properties(rvx_ui PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    OBJCXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
rvx_enable_warnings(rvx_ui)

if(APPLE)
    target_sources(rvx_ui PRIVATE ui/view_cocoa.mm)
    target_link_libraries(rvx_ui PUBLIC "-framework Cocoa" "-framework CoreGraphics")
elseif(WIN32)
    target_sources(rvx_ui PRIVATE ui/view_win32.cpp)
    target_link_libraries(rvx_ui PUBLIC user32 gdi32)
else()
    find_package(X11 REQUIRED)
    target_sources(rvx_ui PRIVATE ui/view_x11.cpp)
    target_link_libraries(rvx_ui PUBLIC X11::X11)
endif()

if(NOT CMAKE_CROSSCOMPILING)
    add_executable(rvx_ui_preview ui/preview.cpp)
    target_link_libraries(rvx_ui_preview PRIVATE rvx_ui)
    rvx_enable_warnings(rvx_ui_preview)
endif()

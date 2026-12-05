add_library(rvx_lv2_glue INTERFACE)
target_include_directories(rvx_lv2_glue SYSTEM INTERFACE "${RVX_LV2_ROOT}/include")
target_include_directories(rvx_lv2_glue INTERFACE common)

add_subdirectory(pump)      # Pump (effect)
add_subdirectory(thump)     # Thump (instrument)

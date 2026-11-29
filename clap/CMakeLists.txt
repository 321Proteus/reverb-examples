add_library(rvx_clap_glue INTERFACE)
target_include_directories(rvx_clap_glue SYSTEM INTERFACE "${RVX_SDK_ROOT}/clap/include")
target_include_directories(rvx_clap_glue INTERFACE common)

add_subdirectory(treble)    # Treble (instrument)
add_subdirectory(tremble)   # Tremble (effect)

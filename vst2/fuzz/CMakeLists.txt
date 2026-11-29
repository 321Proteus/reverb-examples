rvx_add_plugin(rvx_fuzz FORMAT vst2 NAME Fuzz BUNDLE_ID com.reverb-examples.fuzz
    SKIN skin.cpp
    SOURCES fuzz.cpp fuzz.h fuzz_params.h "${RVX_VST2_GLUE}")
target_link_libraries(rvx_fuzz PRIVATE rvx_vst2)

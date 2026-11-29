rvx_add_plugin(rvx_buzz FORMAT vst2 NAME Buzz BUNDLE_ID com.reverb-examples.buzz
    SOURCES buzz.cpp buzz.h "${RVX_VST2_GLUE}")
target_link_libraries(rvx_buzz PRIVATE rvx_vst2)

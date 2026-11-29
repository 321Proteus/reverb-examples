rvx_add_plugin(rvx_brush FORMAT vst3 NAME Brush BUNDLE_ID com.reverb-examples.brush
    SKIN skin.cpp
    SOURCES brush.h brush.cpp)
rvx_vst3_plugin(rvx_brush)

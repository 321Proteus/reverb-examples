rvx_add_plugin(rvx_treble FORMAT clap NAME Treble BUNDLE_ID com.reverb-examples.treble
    SKIN skin.cpp SOURCES treble.cpp)
target_link_libraries(rvx_treble PRIVATE rvx_clap_glue)

rvx_add_plugin(rvx_tremble FORMAT clap NAME Tremble BUNDLE_ID com.reverb-examples.tremble
    SKIN skin.cpp SOURCES tremble.cpp)
target_link_libraries(rvx_tremble PRIVATE rvx_clap_glue)

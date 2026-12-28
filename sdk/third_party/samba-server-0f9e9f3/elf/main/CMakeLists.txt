idf_component_register(SRCS "vfs_bridge.cpp" "named_pipe_rpc.cpp" INCLUDE_DIRS "."
    REQUIRES libsmb2_esp esp_timer console)
idf_build_set_property(COMPILE_OPTIONS "-ggdb;-g3" APPEND)
idf_build_set_property(COMPILE_OPTIONS "-Wno-missing-field-initializers" APPEND)
idf_build_set_property(COMPILE_OPTIONS "-Wno-implicit-fallthrough" APPEND)

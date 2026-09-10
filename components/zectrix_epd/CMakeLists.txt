idf_component_register(
    SRCS "zectrix_epd.cc"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_timer
)

target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)

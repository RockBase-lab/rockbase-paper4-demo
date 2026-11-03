idf_component_register(
    SRCS "zectrix_gray4_canvas.cc" "zectrix_gray4_test.cc"
    INCLUDE_DIRS "include"
    REQUIRES zectrix_epd zectrix_demo_ui esp_timer
)

target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)

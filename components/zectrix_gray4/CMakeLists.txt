# 2bpp canvas and the 4-level test scenes exist only when the 4-level path is
# enabled (CONFIG_ZECTRIX_EPD_GRAY4). With it off this component compiles no
# translation units and exports no include directory, so a black/white build
# cannot accidentally pull the 4-level code in.
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/zectrix_panel_switch.cmake")
if(NOT zectrix_gray4)
    idf_component_register()
    return()
endif()

idf_component_register(
    SRCS "zectrix_gray4_canvas.cc" "zectrix_gray4_test.cc"
    INCLUDE_DIRS "include"
    REQUIRES zectrix_epd zectrix_demo_ui esp_timer
)

target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)

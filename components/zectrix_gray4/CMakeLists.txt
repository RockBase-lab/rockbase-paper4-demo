# 2bpp canvas and the 4-level test scenes exist only for the 4-level capable
# panel. With the default SSD1683 configuration this component compiles no
# translation units and exports no include directory, so a black/white build
# cannot accidentally pull the 4-level code in.
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/zectrix_panel_switch.cmake")
if(NOT zectrix_panel_uc8176)
    idf_component_register()
    return()
endif()

idf_component_register(
    SRCS "zectrix_gray4_canvas.cc" "zectrix_gray4_test.cc"
    INCLUDE_DIRS "include"
    REQUIRES zectrix_epd zectrix_demo_ui esp_timer
)

target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)

# The 4-level lab is linked only into a 4-level panel build. With the default
# SSD1683 configuration app_main.cc compiles out every reference to it and the
# component is not required.
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/zectrix_panel_switch.cmake")

set(zectrix_panel_reqs "")
if(zectrix_panel_uc8176)
    list(APPEND zectrix_panel_reqs zectrix_gray4)
endif()

idf_component_register(SRCS "app_main.cc"
                       REQUIRES
                       zectrix_board
                       zectrix_demo_ui
                       zectrix_epd
                       zectrix_self_test
                       esp_timer
                       heap
                       spi_flash
                       ${zectrix_panel_reqs}
                       EMBED_FILES
                       "assets/lighthouse_400x300_1bpp.bin"
                       "assets/snow_path_400x300_1bpp.bin"
                       "assets/footprint_animation.bin"
                       "assets/rockbase_demo.bin")

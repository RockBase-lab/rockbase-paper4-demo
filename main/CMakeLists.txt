# The 4-level lab is linked only when CONFIG_ZECTRIX_EPD_GRAY4 is set. With it
# off app_main.cc compiles out every reference to the lab and the component is
# not required.
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/zectrix_panel_switch.cmake")
# Board switch plus the Paper4 console guard (EPD reset shares GPIO43/U0TXD).
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/zectrix_board_switch.cmake")

set(zectrix_panel_reqs "")
if(zectrix_gray4)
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

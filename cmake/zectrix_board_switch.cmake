# Resolve the board Kconfig choice for use inside component CMakeLists, and
# refuse a RockBase Paper4 build whose console would reset the panel.
#
# Sets: zectrix_board_paper4 - TRUE when the three-key Paper4 board is selected.
#
# The symbol lookup (and the reason it cannot be a plain if(CONFIG_...)) lives
# in zectrix_kconfig_symbol.cmake.
include("${CMAKE_CURRENT_LIST_DIR}/zectrix_kconfig_symbol.cmake")

zectrix_symbol_enabled(zectrix_board_paper4 CONFIG_ZECTRIX_BOARD_ROCKBASE_PAPER4)

# Paper4 v1.1 wires the panel reset line to GPIO43, which is also U0TXD. A
# UART0 console therefore pulses the panel reset in the middle of every
# refresh, so such an image is unusable and must not be built.
#
# The check needs a generated sdkconfig. On a fresh configure the requirements
# (script-mode) pass runs before kconf writes it, so the guard is skipped there
# and only fires once the file exists.
if(zectrix_board_paper4)
    idf_build_get_property(zectrix_sdkconfig SDKCONFIG)
    if(EXISTS "${zectrix_sdkconfig}")
        file(STRINGS "${zectrix_sdkconfig}" zectrix_console_uart_line
             REGEX "^CONFIG_ESP_CONSOLE_(UART_DEFAULT|UART_CUSTOM)=y")
        if(zectrix_console_uart_line)
            message(FATAL_ERROR
                "RockBase Paper4 v1.1 drives the EPD reset line from GPIO43 "
                "(U0TXD), so a UART0 console resets the panel during every "
                "refresh.\n"
                "Configure with the board defaults instead:\n"
                "  idf.py -D SDKCONFIG=sdkconfig.paper4 \\\n"
                "        -D SDKCONFIG_DEFAULTS=\"sdkconfig.defaults;"
                "sdkconfig.defaults.rockbase-paper4\" \\\n"
                "        set-target esp32s3\n"
                "or select \"USB Serial/JTAG Controller\" as the console "
                "channel in menuconfig.")
        endif()
    endif()
endif()

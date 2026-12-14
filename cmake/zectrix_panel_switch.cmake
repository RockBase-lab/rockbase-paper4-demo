# Resolve the EPD panel Kconfig choice for use inside component CMakeLists.
#
# Sets: zectrix_panel_uc8176 - TRUE when the SE8340 / UC8176 panel is selected.
#       zectrix_gray4       - TRUE when the 4-level (2bpp) path is compiled in.
#
# Why not just read CONFIG_ZECTRIX_EPD_PANEL_UC8176? ESP-IDF evaluates every
# component CMakeLists twice and the first pass is a script-mode run in which
# CONFIG_* values are undefined. The lookup - including the fallback for a
# fresh configure, where sdkconfig does not exist yet - lives in
# zectrix_kconfig_symbol.cmake.
include("${CMAKE_CURRENT_LIST_DIR}/zectrix_kconfig_symbol.cmake")

zectrix_symbol_enabled(zectrix_panel_uc8176 CONFIG_ZECTRIX_EPD_PANEL_UC8176)
zectrix_symbol_enabled(zectrix_gray4 CONFIG_ZECTRIX_EPD_GRAY4)

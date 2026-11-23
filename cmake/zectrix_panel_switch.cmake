# Resolve the EPD panel Kconfig choice for use inside component CMakeLists.
#
# Why not just read CONFIG_ZECTRIX_EPD_PANEL_UC8176?
#
# ESP-IDF evaluates every component CMakeLists twice. The first pass is a
# script-mode run (tools/cmake/scripts/component_get_requirements.cmake) that
# only provides idf_build_get_property() to collect REQUIRES before the real
# configure; sdkconfig.cmake is not included there, so CONFIG_* values are
# simply undefined variables and if(CONFIG_X) is silently false. idf_build_get_config()
# exists only in the real configure pass, and calling it in the script pass
# fails with "Unknown CMake command".
#
# The SDKCONFIG path is a build property available in both passes, so the
# switch is taken from the generated sdkconfig file. Kconfig writes either
# CONFIG_ZECTRIX_EPD_PANEL_UC8176=y or "# CONFIG_... is not set", so a REGEX
# match on the assignment line is enough.
#
# Sets: zectrix_panel_uc8176 - TRUE when the 4-level capable panel is selected.
idf_build_get_property(zectrix_sdkconfig SDKCONFIG)
file(STRINGS "${zectrix_sdkconfig}" zectrix_panel_switch_line
     REGEX "^CONFIG_ZECTRIX_EPD_PANEL_UC8176=")
if(zectrix_panel_switch_line)
    set(zectrix_panel_uc8176 TRUE)
else()
    set(zectrix_panel_uc8176 FALSE)
endif()

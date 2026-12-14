# Read one boolean Kconfig symbol from the build configuration.
#
# Why this is not just `if(CONFIG_X)`:
#
# ESP-IDF evaluates every component CMakeLists twice. The first pass is a
# script-mode run (tools/cmake/scripts/component_get_requirements.cmake) that
# only provides idf_build_get_property() to collect REQUIRES before the real
# configure; sdkconfig.cmake is not included there, so CONFIG_* values are
# simply undefined variables and if(CONFIG_X) is silently false.
# idf_build_get_config() exists only in the real configure pass.
#
# The SDKCONFIG path is a build property available in both passes, so the
# symbol is read from the generated sdkconfig file. Two details matter:
#
#   * On a FRESH configure that file does not exist yet - the requirements
#     pass runs before kconf writes it - and file(STRINGS) on a missing path
#     is a hard error. In that case the SDKCONFIG_DEFAULTS files are consulted
#     instead, which is what the configure is about to produce anyway.
#   * Only "=y" counts as enabled; sdkconfig writes "# CONFIG_X is not set"
#     for the other state.
#
# Usage: zectrix_symbol_enabled(<out_var> CONFIG_SOME_SYMBOL)
function(zectrix_symbol_enabled out_var symbol)
    idf_build_get_property(zectrix_sdkconfig_path SDKCONFIG)
    if(EXISTS "${zectrix_sdkconfig_path}")
        file(STRINGS "${zectrix_sdkconfig_path}" zectrix_symbol_line
             REGEX "^${symbol}=y")
        if(zectrix_symbol_line)
            set(${out_var} TRUE PARENT_SCOPE)
        else()
            set(${out_var} FALSE PARENT_SCOPE)
        endif()
        return()
    endif()

    idf_build_get_property(zectrix_defaults SDKCONFIG_DEFAULTS)
    idf_build_get_property(zectrix_project_dir PROJECT_DIR)
    foreach(zectrix_default_file IN LISTS zectrix_defaults)
        if(NOT IS_ABSOLUTE "${zectrix_default_file}")
            set(zectrix_default_file
                "${zectrix_project_dir}/${zectrix_default_file}")
        endif()
        if(EXISTS "${zectrix_default_file}")
            file(STRINGS "${zectrix_default_file}" zectrix_symbol_line
                 REGEX "^${symbol}=y")
            if(zectrix_symbol_line)
                set(${out_var} TRUE PARENT_SCOPE)
                return()
            endif()
        endif()
    endforeach()

    set(${out_var} FALSE PARENT_SCOPE)
endfunction()

# version.h of the programs (c/apps/common/version.h.in), shared by the PC build (c/apps) and
# the RP2350pc build (c/ports/rp2350pc), so both show the same version, commit and date.
# The version is that of package.json in the repository root; the commit and the date are those
# of the CMake run, not of the last build.
#
# rt_write_version_header(<folder>) writes <folder>/version.h.

get_filename_component(RT_VERSION_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

function(rt_write_version_header folder)
    # a new version in package.json runs CMake again, or the programs would keep the old one
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${RT_VERSION_ROOT}/../package.json")
    file(READ "${RT_VERSION_ROOT}/../package.json" RT_PACKAGE_JSON)
    string(REGEX MATCH "\"version\": *\"([^\"]+)\"" RT_VERSION_MATCH "${RT_PACKAGE_JSON}")
    set(RT_APP_VERSION "${CMAKE_MATCH_1}")
    execute_process(COMMAND git rev-parse --short HEAD
        WORKING_DIRECTORY "${RT_VERSION_ROOT}"
        OUTPUT_VARIABLE RT_APP_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(NOT RT_APP_COMMIT)
        set(RT_APP_COMMIT "unknown")
    endif()
    string(TIMESTAMP RT_APP_DATE "%Y-%m-%d")
    configure_file("${RT_VERSION_ROOT}/apps/common/version.h.in" "${folder}/version.h" @ONLY)
endfunction()

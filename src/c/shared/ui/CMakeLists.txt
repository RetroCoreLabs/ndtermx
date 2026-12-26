# The shared code of the programs ndterm and ndtermx: the F12 menu, settings, files, OPCOM, Kermit
# and the MCP server (library app_common).

# version.h: version of package.json, commit and date of this CMake run (src/c/cmake/version.cmake).
include("${RT_SOURCE_ROOT}/cmake/version.cmake")
rt_write_version_header("${CMAKE_CURRENT_BINARY_DIR}")

# Shared by both programs; the lists are in src/c/cmake/sources.cmake, shared with the board build.
add_library(app_common STATIC ${APP_COMMON_SOURCES} ${APP_PC_SOURCES})
target_include_directories(app_common PUBLIC ${APP_COMMON_INCLUDE_DIR}
    "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(app_common PUBLIC retroterm rtnet PRIVATE rt_warnings)

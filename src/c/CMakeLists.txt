cmake_minimum_required(VERSION 3.16)
project(retroterm_c C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

option(RT_SANITIZE "Build with the address and undefined behaviour sanitizers" OFF)

set(RT_MAX_COLS 132 CACHE STRING "Columns a row has memory for; 80 saves a third")

# The warning set of the house C standard, in one place for the library, the tests, the tools
# and the examples. Only gcc and clang know these flags; another compiler builds without them.
add_library(rt_warnings INTERFACE)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(rt_warnings INTERFACE
        -Wall -Wextra -Wformat=2 -Wimplicit-fallthrough
        -Wstrict-prototypes -Wmissing-prototypes -Wold-style-definition
        -Wshadow -Wpointer-arith -Wundef -Wvla -Wwrite-strings
        -Werror=implicit-function-declaration
        -Werror=incompatible-pointer-types
        -Werror=int-conversion
        -Werror=format-security)
endif()

# The source list is shared with the RP2350pc build: cmake/sources.cmake.
include(cmake/sources.cmake)
add_library(retroterm STATIC ${RT_LIBRARY_SOURCES})
target_include_directories(retroterm PUBLIC ${RT_LIBRARY_INCLUDE_DIR})
target_compile_definitions(retroterm PUBLIC RT_MAX_COLS=${RT_MAX_COLS})
target_link_libraries(retroterm PRIVATE $<BUILD_INTERFACE:rt_warnings>)
if(RT_SANITIZE AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(retroterm PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(retroterm PUBLIC -fsanitize=address,undefined)
endif()

# The tests are built only when this folder is the project itself.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    enable_testing()
    add_subdirectory(tests)
endif()

# The keyboard tests (the keyboard sources are in cmake/sources.cmake).
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    add_executable(test_keys tests/test_keys.c)
    target_link_libraries(test_keys PRIVATE retroterm rt_warnings)
    add_test(NAME keys COMMAND test_keys)
    if(NODE_PROGRAM AND EXISTS ${CMAKE_SOURCE_DIR}/../web/node_modules/esbuild)
        add_test(NAME keys_current
            COMMAND ${NODE_PROGRAM} ${CMAKE_SOURCE_DIR}/tools/gen-keys.mjs --check)
        # keys_pc_map.c, PcKeymap.ts and docs/c/pc-keymap.md match
        # src/shared/spec/tdv2200/pc-keymap.json
        add_test(NAME pc_keymap_current
            COMMAND ${NODE_PROGRAM} ${CMAKE_SOURCE_DIR}/tools/gen-pc-keymap.mjs --check)
    else()
        message(STATUS "keys_current NOT RUN: node or node_modules is missing")
    endif()
endif()

# The connections (telnet and serial ports, later SSH) and the programs ndterm and ndtermx.
# rtnet has lines for POSIX systems and for Windows (src/c/shared/net/CMakeLists.txt).
add_subdirectory(shared/net)
add_subdirectory(shared/ui)
# Both programs in one folder of the build, apps/, wherever their own sources are.
set(RT_PROGRAMS_DIR ${PROJECT_BINARY_DIR}/apps)
# Before ndtermx, which asks for it: an option declared later is not set in the first CMake run of a
# build folder, and the test "shot" was then left out.
option(RT_DUMP "Build rt_dump" ON)
add_subdirectory(ndterm)
add_subdirectory(ndtermx)

# The character pages test (page_test.h): check_pages checks a screenshot of it, dot by dot,
# against the character ROM; make_page_shots makes a right and a wrong one to test the checker.
add_executable(check_pages tools/check_pages.c)
target_link_libraries(check_pages PRIVATE app_common retroterm rt_warnings)
add_executable(make_page_shots tests/apps/make_page_shots.c)
target_link_libraries(make_page_shots PRIVATE app_common retroterm rt_warnings)
add_test(NAME page_shots COMMAND make_page_shots ${CMAKE_CURRENT_BINARY_DIR}/pages-good.bmp
                                 ${CMAKE_CURRENT_BINARY_DIR}/pages-bad.bmp)
set_tests_properties(page_shots PROPERTIES FIXTURES_SETUP page_shots)
add_test(NAME check_pages_good COMMAND check_pages ${CMAKE_CURRENT_BINARY_DIR}/pages-good.bmp)
add_test(NAME check_pages_bad COMMAND check_pages ${CMAKE_CURRENT_BINARY_DIR}/pages-bad.bmp)
set_tests_properties(check_pages_good check_pages_bad PROPERTIES FIXTURES_REQUIRED page_shots)
set_tests_properties(check_pages_bad PROPERTIES WILL_FAIL TRUE) # one dot changed: must be found

# Writes pictures; check-picture.mjs compares them with the TypeScript renderer.
if(RT_DUMP AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    add_executable(rt_dump tools/rt_dump.c)
    target_link_libraries(rt_dump PRIVATE retroterm rt_warnings)
    if(NODE_PROGRAM AND EXISTS ${CMAKE_SOURCE_DIR}/../web/node_modules/esbuild)
        add_test(NAME picture COMMAND ${NODE_PROGRAM} ${CMAKE_SOURCE_DIR}/tools/check-picture.mjs
            $<TARGET_FILE:rt_dump> ${CMAKE_CURRENT_BINARY_DIR})
    else()
        message(STATUS "picture NOT RUN: node or node_modules is missing")
    endif()
endif()

# Windows with a terminal, where SDL is installed. They need a pseudo terminal.
if(UNIX AND RT_DUMP AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    add_subdirectory(examples)
endif()

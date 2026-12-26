# build_id.cmake - run by the build (CMakeLists.txt, target rp2350pc_build_id) on EVERY build,
# not only on a CMake run as version.h is. It writes:
#
#   <OUT_DIR>/build_id.c    const char g_rp2350pc_build_id[] = "20261209-081500-62825f8";
#   <OUT_DIR>/build_id.txt  the same text, for the step after the link (keep_elf.cmake)
#
# The id is the time of the build and the commit. The program logs it at start and keeps it in
# a fault record (fault.c), and keep_elf.cmake keeps the ELF of each build under that id, so a
# logged FAULT address is looked up in the ELF of the build that crashed, not in a later one
# (tools/rp2350pc_fault.sh). Seen 9 December 2026: the ELF of the crashed build was overwritten
# by the next build, and its addresses could only be guessed from the new one.
#
# Usage: cmake -DOUT_DIR=<folder> -DSOURCE_DIR=<repo folder> -P build_id.cmake

string(TIMESTAMP RT_BUILD_TIME "%Y%m%d-%H%M%S")
execute_process(COMMAND git rev-parse --short HEAD
    WORKING_DIRECTORY "${SOURCE_DIR}"
    OUTPUT_VARIABLE RT_BUILD_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT RT_BUILD_COMMIT)
    set(RT_BUILD_COMMIT "unknown")
endif()
execute_process(COMMAND git status --porcelain --untracked-files=no
    WORKING_DIRECTORY "${SOURCE_DIR}"
    OUTPUT_VARIABLE RT_BUILD_DIRTY OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(RT_BUILD_DIRTY)
    set(RT_BUILD_COMMIT "${RT_BUILD_COMMIT}+") # + : built with changes not committed
endif()
set(RT_BUILD_ID "${RT_BUILD_TIME}-${RT_BUILD_COMMIT}")

# The header by its full path: build_id.c is in the build folder, and the board folder is not on
# the include path (it holds the USB host tusb_config.h, CMakeLists.txt). Including it lets the
# compiler check that the definition matches the declaration (house C standard 3.3).
file(WRITE "${OUT_DIR}/build_id.c"
    "/* Made by build_id.cmake on every build: do not edit. */\n"
    "#include \"${CMAKE_CURRENT_LIST_DIR}/build_id.h\"\n\n"
    "const char g_rp2350pc_build_id[] = \"${RT_BUILD_ID}\";\n")
file(WRITE "${OUT_DIR}/build_id.txt" "${RT_BUILD_ID}")

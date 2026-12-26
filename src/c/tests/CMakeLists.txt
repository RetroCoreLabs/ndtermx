add_library(test_support STATIC test_support.c)
target_link_libraries(test_support PUBLIC retroterm rt_warnings)
# test_support.h, also for the tests of the other libraries in this folder.
target_include_directories(test_support PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test_tdv test_tdv.c)
target_link_libraries(test_tdv PRIVATE test_support)
add_test(NAME tdv COMMAND test_tdv)

# CR and LF from the host and from the Return keys, as the TDV 2200/9 S firmware has them.
add_executable(test_crlf test_crlf.c)
target_link_libraries(test_crlf PRIVATE test_support)
add_test(NAME crlf COMMAND test_crlf)

# Tektronix: the decoder and the TD720 board picture, the cases of the C# RetroTerm tests.
add_executable(test_tek test_tek.c)
target_link_libraries(test_tek PRIVATE test_support)
target_compile_definitions(test_tek PRIVATE RT_TEK_CORPUS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tektronix"
    RT_TEK_STREAMS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tek")
add_test(NAME tek COMMAND test_tek)

# The USB mouse report layout of the RP2350pc board (ndtermx-rp2350pc/hid_mouse.c): plain C.
add_executable(test_hid_mouse test_hid_mouse.c ${RT_SOURCE_ROOT}/ndtermx-rp2350pc/hid_mouse.c)
target_include_directories(test_hid_mouse PRIVATE ${RT_SOURCE_ROOT}/ndtermx-rp2350pc)
target_link_libraries(test_hid_mouse PRIVATE test_support)
add_test(NAME hid_mouse COMMAND test_hid_mouse)

# The byte ring of the RP2350pc board's lines (ndtermx-rp2350pc/byte_ring.c): plain C.
add_executable(test_byte_ring test_byte_ring.c ${RT_SOURCE_ROOT}/ndtermx-rp2350pc/byte_ring.c)
target_include_directories(test_byte_ring PRIVATE ${RT_SOURCE_ROOT}/ndtermx-rp2350pc)
target_link_libraries(test_byte_ring PRIVATE test_support)
add_test(NAME byte_ring COMMAND test_byte_ring)

# The left Windows key of the RP2350pc board's USB keyboard (ndtermx-rp2350pc/win_key.c): plain C.
add_executable(test_win_key test_win_key.c ${RT_SOURCE_ROOT}/ndtermx-rp2350pc/win_key.c)
target_include_directories(test_win_key PRIVATE ${RT_SOURCE_ROOT}/ndtermx-rp2350pc)
target_link_libraries(test_win_key PRIVATE test_support)
add_test(NAME win_key COMMAND test_win_key)

# Every case of the TDV 2200/9 S spec measured on the real firmware (src/shared/spec/tdv2200/, read
# README.md there): keys.json, host-sequences.json and pc-keymap.json. A failing case fails by its
# id; there is no tolerance and no skip list (Ronny, 8 December 2026). json.c and writer.c of the
# programs read the files.
add_executable(test_tdv_spec test_tdv_spec.c ${RT_SOURCE_ROOT}/shared/ui/json.c
    ${RT_SOURCE_ROOT}/shared/ui/writer.c)
target_include_directories(test_tdv_spec PRIVATE ${RT_SOURCE_ROOT}/shared/ui)
target_link_libraries(test_tdv_spec PRIVATE retroterm rt_warnings)
target_compile_definitions(test_tdv_spec PRIVATE
    RT_SPEC_DIR="${RT_SOURCE_ROOT}/../shared/spec/tdv2200")
add_test(NAME tdv_spec COMMAND test_tdv_spec)

add_executable(test_vt100 test_vt100.c)
target_link_libraries(test_vt100 PRIVATE test_support)
add_test(NAME vt100 COMMAND test_vt100)

add_executable(test_fonts test_fonts.c)
target_link_libraries(test_fonts PRIVATE test_support)
add_test(NAME fonts COMMAND test_fonts)

add_executable(test_render test_render.c)
target_link_libraries(test_render PRIVATE test_support)
# recordings of real host programs (host/README.md)
target_compile_definitions(test_render PRIVATE
    RT_HOST_DIR="${RT_SOURCE_ROOT}/../shared/test-data/host")
add_test(NAME render COMMAND test_render)

add_executable(test_vk_render test_vk_render.c)
target_link_libraries(test_vk_render PRIVATE test_support)
add_test(NAME vk_render COMMAND test_vk_render)

add_executable(test_fuzz test_fuzz.c)
target_link_libraries(test_fuzz PRIVATE test_support)
add_test(NAME fuzz COMMAND test_fuzz)

add_executable(test_arguments test_arguments.c)
target_link_libraries(test_arguments PRIVATE test_support)
add_test(NAME arguments COMMAND test_arguments)

add_executable(test_keymap test_keymap.c)
target_link_libraries(test_keymap PRIVATE test_support)
add_test(NAME keymap COMMAND test_keymap)

add_executable(test_colours test_colours.c)
target_link_libraries(test_colours PRIVATE test_support)
add_test(NAME colours COMMAND test_colours)

add_executable(test_parity test_parity.c)
target_link_libraries(test_parity PRIVATE retroterm rt_warnings)
add_test(NAME parity COMMAND test_parity
    ${CMAKE_CURRENT_SOURCE_DIR}/cases.txt ${CMAKE_CURRENT_SOURCE_DIR}/known-differences.txt)
# The same streams through the C# emulators; the file is written by the tool CParityCases of the
# RetroTerm repository (see README.md).
add_test(NAME parity_csharp COMMAND test_parity
    ${CMAKE_CURRENT_SOURCE_DIR}/cases-csharp.txt
    ${CMAKE_CURRENT_SOURCE_DIR}/known-differences-csharp.txt)

# The keyboard tables against the C# emulator; the file is written by the same tool with --keys.
add_executable(test_keys_csharp test_keys_csharp.c)
target_link_libraries(test_keys_csharp PRIVATE retroterm rt_warnings)
add_test(NAME keys_csharp COMMAND test_keys_csharp
    ${CMAKE_CURRENT_SOURCE_DIR}/keys-csharp.txt
    ${CMAKE_CURRENT_SOURCE_DIR}/known-differences-keys-csharp.txt)

# Needs the node modules of the repository; left out, and said so, where they are missing.
find_program(NODE_PROGRAM node)
set(GEN_CASES ${CMAKE_SOURCE_DIR}/tools/gen-cases.mjs)
if(NODE_PROGRAM AND EXISTS ${CMAKE_SOURCE_DIR}/../web/node_modules/esbuild)
    add_test(NAME cases_current COMMAND ${NODE_PROGRAM} ${GEN_CASES} --check)
    add_test(NAME fonts_current
        COMMAND ${NODE_PROGRAM} ${CMAKE_SOURCE_DIR}/tools/gen-fonts.mjs --check)
else()
    message(STATUS "cases_current and fonts_current NOT RUN: node or node_modules is missing")
endif()

# The programs without a window or a shell: their shared code (shared/ui) and the parts of
# ndterm and ndtermx that can run alone. The tests of ndtermx that need SDL are in
# ndtermx/CMakeLists.txt, where SDL is looked for.
add_executable(test_apps apps/test_apps.c ${RT_SOURCE_ROOT}/ndtermx/screen_view.c)
target_include_directories(test_apps PRIVATE ${RT_SOURCE_ROOT}/ndtermx)
target_link_libraries(test_apps PRIVATE app_common shell_parts test_support rt_warnings)
add_test(NAME apps COMMAND test_apps)
# The MCP server, also over TCP on 127.0.0.1 with a fake host made in the test.
add_executable(test_mcp apps/test_mcp.c)
target_link_libraries(test_mcp PRIVATE app_common test_support rt_warnings)
add_test(NAME mcp COMMAND test_mcp)
# The Kermit engine: two engines sending files to each other.
add_executable(test_kermit apps/test_kermit.c)
target_link_libraries(test_kermit PRIVATE app_common test_support rt_warnings)
add_test(NAME kermit COMMAND test_kermit)
# The OPCOM engine against the replies of a real ND-120/CX.
add_executable(test_opcom apps/test_opcom.c)
target_link_libraries(test_opcom PRIVATE app_common test_support rt_warnings)
add_test(NAME opcom COMMAND test_opcom)

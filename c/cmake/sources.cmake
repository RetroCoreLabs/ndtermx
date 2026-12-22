# The source files of the terminal library (retroterm) and of the connections library (rtnet),
# in one place. c/CMakeLists.txt, c/net/CMakeLists.txt and the RP2350pc build
# (c/ports/rp2350pc, PLAN.md phase 9) all take their lists from here, so that a file added to a
# library is built everywhere and the lists cannot drift apart.
#
# Paths are made from this file's own folder, so the file can be included from any project.

get_filename_component(RT_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

# The terminal library: plain C11, no operating system, no SDL.
set(RT_LIBRARY_SOURCES
    # The terminals, the screen and the pixel drawer.
    ${RT_SOURCE_ROOT}/src/draw.c
    ${RT_SOURCE_ROOT}/src/font.c
    ${RT_SOURCE_ROOT}/src/font_tdv2200.c
    ${RT_SOURCE_ROOT}/src/font_vt100.c
    ${RT_SOURCE_ROOT}/src/parser.c
    ${RT_SOURCE_ROOT}/src/render.c
    ${RT_SOURCE_ROOT}/src/screen.c
    ${RT_SOURCE_ROOT}/src/td720.c
    ${RT_SOURCE_ROOT}/src/td720_font.c
    ${RT_SOURCE_ROOT}/src/tdv2200.c
    ${RT_SOURCE_ROOT}/src/tek.c
    ${RT_SOURCE_ROOT}/src/tek4014.c
    ${RT_SOURCE_ROOT}/src/tdv_edit.c
    ${RT_SOURCE_ROOT}/src/tdv_message.c
    ${RT_SOURCE_ROOT}/src/tdv_rect.c
    ${RT_SOURCE_ROOT}/src/tdv_sets.c
    ${RT_SOURCE_ROOT}/src/tdv_modes.c
    ${RT_SOURCE_ROOT}/src/term.c
    ${RT_SOURCE_ROOT}/src/vt100.c
    ${RT_SOURCE_ROOT}/src/vt_modes.c
    # The keyboards: rt_keys.h and rt_vkeyboard.h.
    ${RT_SOURCE_ROOT}/src/keymap.c
    ${RT_SOURCE_ROOT}/src/colours.c
    ${RT_SOURCE_ROOT}/src/keys.c
    ${RT_SOURCE_ROOT}/src/keys_labels.c
    ${RT_SOURCE_ROOT}/src/keys_table.c
    ${RT_SOURCE_ROOT}/src/keys_pc_map.c
    ${RT_SOURCE_ROOT}/src/keys_tdv.c
    ${RT_SOURCE_ROOT}/src/keys_vt.c
    ${RT_SOURCE_ROOT}/src/vk_render.c
    ${RT_SOURCE_ROOT}/src/vkeyboard.c)

set(RT_LIBRARY_INCLUDE_DIR ${RT_SOURCE_ROOT}/include)

# The connections library, the part that does not depend on the operating system. The byte
# lines of each system (*_posix.c, *_win.c, later the board's own) are added by each build.
set(RTNET_COMMON_SOURCES
    ${RT_SOURCE_ROOT}/net/src/conn.c
    ${RT_SOURCE_ROOT}/net/src/telnet.c)

set(RTNET_INCLUDE_DIR ${RT_SOURCE_ROOT}/net/include)

# The program logic of ndterm and ndtermx without an operating system: the board build uses it
# too (c/ports/rp2350pc), with its own app_host (app_host.h).
set(APP_COMMON_SOURCES
    ${RT_SOURCE_ROOT}/apps/common/app.c
    ${RT_SOURCE_ROOT}/apps/common/data_log.c
    ${RT_SOURCE_ROOT}/apps/common/keys_in.c
    ${RT_SOURCE_ROOT}/apps/common/menu.c
    ${RT_SOURCE_ROOT}/apps/common/options.c
    ${RT_SOURCE_ROOT}/apps/common/pen_test.c
    ${RT_SOURCE_ROOT}/apps/common/page_test.c
    ${RT_SOURCE_ROOT}/apps/common/saver.c
    ${RT_SOURCE_ROOT}/apps/common/saver_fx.c
    ${RT_SOURCE_ROOT}/apps/common/file_view.c
    ${RT_SOURCE_ROOT}/apps/common/bmp_image.c
    ${RT_SOURCE_ROOT}/apps/common/kermit.c
    ${RT_SOURCE_ROOT}/apps/common/opcom.c
    ${RT_SOURCE_ROOT}/apps/common/nd_memory.c
    ${RT_SOURCE_ROOT}/apps/common/opcom_tool.c
    ${RT_SOURCE_ROOT}/apps/common/opcom_file.c
    ${RT_SOURCE_ROOT}/apps/common/ndboot.c
    ${RT_SOURCE_ROOT}/apps/common/ndboot_image.c
    ${RT_SOURCE_ROOT}/apps/common/logo_nd.c
    ${RT_SOURCE_ROOT}/apps/common/session.c
    ${RT_SOURCE_ROOT}/apps/common/settings.c
    ${RT_SOURCE_ROOT}/apps/common/text_layer.c
    ${RT_SOURCE_ROOT}/apps/common/png_write.c
    ${RT_SOURCE_ROOT}/apps/common/writer.c
    ${RT_SOURCE_ROOT}/apps/common/nd100dis/decode.c)

# The PC side of it: the settings file, --feed and the MCP server.
set(APP_PC_SOURCES
    ${RT_SOURCE_ROOT}/apps/common/app_host_pc.c
    ${RT_SOURCE_ROOT}/apps/common/json.c
    ${RT_SOURCE_ROOT}/apps/common/mcp.c
    ${RT_SOURCE_ROOT}/apps/common/settings_file.c)

set(APP_COMMON_INCLUDE_DIR ${RT_SOURCE_ROOT}/apps/common)

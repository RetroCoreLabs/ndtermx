# The source files of the terminal library (retroterm) and of the connections library (rtnet),
# in one place. src/c/CMakeLists.txt, src/c/shared/net/CMakeLists.txt and the RP2350pc build
# (src/c/ndtermx-rp2350pc, PLAN.md phase 9) all take their lists from here, so that a file added to a
# library is built everywhere and the lists cannot drift apart.
#
# Paths are made from this file's own folder, so the file can be included from any project.

get_filename_component(RT_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

# The terminal library: plain C11, no operating system, no SDL.
set(RT_LIBRARY_SOURCES
    # The terminals, the screen and the pixel drawer.
    ${RT_SOURCE_ROOT}/shared/terminal/draw.c
    ${RT_SOURCE_ROOT}/shared/terminal/font.c
    ${RT_SOURCE_ROOT}/shared/terminal/font_tdv2200.c
    ${RT_SOURCE_ROOT}/shared/terminal/font_vt100.c
    ${RT_SOURCE_ROOT}/shared/terminal/parser.c
    ${RT_SOURCE_ROOT}/shared/terminal/render.c
    ${RT_SOURCE_ROOT}/shared/terminal/screen.c
    ${RT_SOURCE_ROOT}/shared/terminal/td720.c
    ${RT_SOURCE_ROOT}/shared/terminal/td720_font.c
    ${RT_SOURCE_ROOT}/shared/terminal/tdv2200.c
    ${RT_SOURCE_ROOT}/shared/terminal/tek.c
    ${RT_SOURCE_ROOT}/shared/terminal/tek4014.c
    ${RT_SOURCE_ROOT}/shared/terminal/tdv_edit.c
    ${RT_SOURCE_ROOT}/shared/terminal/tdv_message.c
    ${RT_SOURCE_ROOT}/shared/terminal/tdv_rect.c
    ${RT_SOURCE_ROOT}/shared/terminal/tdv_sets.c
    ${RT_SOURCE_ROOT}/shared/terminal/tdv_modes.c
    ${RT_SOURCE_ROOT}/shared/terminal/term.c
    ${RT_SOURCE_ROOT}/shared/terminal/vt100.c
    ${RT_SOURCE_ROOT}/shared/terminal/vt_modes.c
    # The keyboards: rt_keys.h and rt_vkeyboard.h.
    ${RT_SOURCE_ROOT}/shared/terminal/keymap.c
    ${RT_SOURCE_ROOT}/shared/terminal/colours.c
    ${RT_SOURCE_ROOT}/shared/terminal/keys.c
    ${RT_SOURCE_ROOT}/shared/terminal/keys_labels.c
    ${RT_SOURCE_ROOT}/shared/terminal/keys_table.c
    ${RT_SOURCE_ROOT}/shared/terminal/keys_pc_map.c
    ${RT_SOURCE_ROOT}/shared/terminal/keys_tdv.c
    ${RT_SOURCE_ROOT}/shared/terminal/keys_vt.c
    ${RT_SOURCE_ROOT}/shared/terminal/vk_render.c
    ${RT_SOURCE_ROOT}/shared/terminal/vkeyboard.c)

set(RT_LIBRARY_INCLUDE_DIR ${RT_SOURCE_ROOT}/shared/terminal/include)

# The connections library, the part that does not depend on the operating system. The byte
# lines of each system (*_posix.c, *_win.c, later the board's own) are added by each build.
set(RTNET_COMMON_SOURCES
    ${RT_SOURCE_ROOT}/shared/net/conn.c
    ${RT_SOURCE_ROOT}/shared/net/telnet.c)

set(RTNET_INCLUDE_DIR ${RT_SOURCE_ROOT}/shared/net/include)

# The program logic of ndterm and ndtermx without an operating system: the board build uses it
# too (src/c/ndtermx-rp2350pc), with its own app_host (app_host.h).
set(APP_COMMON_SOURCES
    ${RT_SOURCE_ROOT}/shared/ui/app.c
    ${RT_SOURCE_ROOT}/shared/ui/data_log.c
    ${RT_SOURCE_ROOT}/shared/ui/keys_in.c
    ${RT_SOURCE_ROOT}/shared/ui/menu.c
    ${RT_SOURCE_ROOT}/shared/ui/options.c
    ${RT_SOURCE_ROOT}/shared/ui/pen_test.c
    ${RT_SOURCE_ROOT}/shared/ui/page_test.c
    ${RT_SOURCE_ROOT}/shared/ui/saver.c
    ${RT_SOURCE_ROOT}/shared/ui/saver_fx.c
    ${RT_SOURCE_ROOT}/shared/ui/file_view.c
    ${RT_SOURCE_ROOT}/shared/ui/bmp_image.c
    ${RT_SOURCE_ROOT}/shared/ui/kermit.c
    ${RT_SOURCE_ROOT}/shared/ui/opcom.c
    ${RT_SOURCE_ROOT}/shared/ui/nd_memory.c
    ${RT_SOURCE_ROOT}/shared/ui/opcom_tool.c
    ${RT_SOURCE_ROOT}/shared/ui/opcom_file.c
    ${RT_SOURCE_ROOT}/shared/ui/ndboot.c
    ${RT_SOURCE_ROOT}/shared/ui/ndboot_image.c
    ${RT_SOURCE_ROOT}/shared/ui/logo_nd.c
    ${RT_SOURCE_ROOT}/shared/ui/session.c
    ${RT_SOURCE_ROOT}/shared/ui/settings.c
    ${RT_SOURCE_ROOT}/shared/ui/text_layer.c
    ${RT_SOURCE_ROOT}/shared/ui/png_write.c
    ${RT_SOURCE_ROOT}/shared/ui/writer.c
    ${RT_SOURCE_ROOT}/shared/ui/nd100dis/decode.c)

# The PC side of it: the settings file, --feed and the MCP server.
set(APP_PC_SOURCES
    ${RT_SOURCE_ROOT}/shared/ui/app_host_pc.c
    ${RT_SOURCE_ROOT}/shared/ui/json.c
    ${RT_SOURCE_ROOT}/shared/ui/mcp.c
    ${RT_SOURCE_ROOT}/shared/ui/settings_file.c)

set(APP_COMMON_INCLUDE_DIR ${RT_SOURCE_ROOT}/shared/ui)

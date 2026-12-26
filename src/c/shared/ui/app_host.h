/*
 * app_host.h - what the program logic of app.c needs from the system it runs on: where the
 * settings are kept, the --feed file and the MCP server. app_host_pc.c gives these with files
 * and sockets (ndterm and ndtermx on Linux, macOS, the BSDs and Windows); the RP2350pc build
 * gives its own (settings in flash, no files, no MCP). app.c itself uses no files and no
 * sockets.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef APP_HOST_H
#define APP_HOST_H

#include <stddef.h>
#include <stdint.h>

#include "app.h"

/**
 * @brief Read the kept settings into settings, which hold the defaults. Nothing kept yet leaves
 *        them as they are.
 * @param app      The program; app->program names it.
 * @param settings Changed by what is kept.
 * @param error    Gets a line of text when something kept could not be read; may be NULL.
 * @param cap      Room in error.
 */
void app_host_settings_load(App *app, AppSettings *settings, char *error, size_t cap);

/**
 * @brief The name of a serial line, as the status line shows it: on the RP2350pc "UEXT1",
 *        "UEXT2" or "USB FTDI" (the adapter's chip), on a PC the device ("/dev/ttyS0", "COM3").
 * @param host The host of the address (RtConnAddress.host): "uext1", "usb", "/dev/ttyS0".
 * @param out  Gets the name.
 * @param cap  Bytes of out.
 */
void app_host_line_name(const char *host, char *out, size_t cap);

/**
 * @brief The time as "HH:MM:SS", for the OPCOM tool's "read 12:41:05": the time of day on a
 *        PC; the time since the start on the RP2350pc, which has no clock of the day set.
 * @param app The program.
 * @param out Gets the text.
 * @param cap Bytes of out.
 */
void app_host_clock(const App *app, char *out, size_t cap);

/**
 * @brief Fill the menu's file list (menu.file_names and the rest) for the Files page: on a PC
 *        the files and folders of a folder (at first the one the program was started in); the
 *        RP2350pc lists its drive itself when the page opens (ndtermx-rp2350pc/main.c).
 * @param app The program.
 */
void app_host_file_list(App *app);

/**
 * @brief Do what the Files page asked for (menu.key, a MenuFile, on file menu.slot). On a PC:
 *        go into a folder or up, and read a file picked for the OPCOM tool (app_opcom_file);
 *        on the RP2350pc main.c does every action (app.file_wanted).
 * @param app The program.
 */
void app_host_file_action(App *app);

/**
 * @brief Write a file for the OPCOM tool (a log, memory as BPUN): a new file, or one of that
 *        name made again. On a PC in the folder of the file list (the folder the program was
 *        started in); on the RP2350pc in the top folder of the drive in use.
 * @param app    The program.
 * @param name   The file name.
 * @param data   The bytes.
 * @param length How many.
 * @return 0, or -1 when it could not be written.
 */
int app_host_file_save(App *app, const char *name, const uint8_t *data, size_t length);

/**
 * @brief Keep the settings for the next start.
 * @param app      The program.
 * @param settings The settings to keep.
 * @return 0, or -1 when they could not be kept (the program goes on and says so).
 */
int app_host_settings_save(App *app, const AppSettings *settings);

/**
 * @brief Write text of the data log away (data_log.h): added at the end of the program's data
 *        log file - next to the settings file on the PC, DATA.LOG on the USB stick on the
 *        RP2350pc.
 * @param app    The program.
 * @param text   The text.
 * @param length Its bytes.
 * @return 0, or -1 when it could not be written (no stick, no file).
 */
int app_host_data_log(App *app, const char *text, size_t length);

/**
 * @brief Append text of the OPCOM tool's log to OPCOM.LOG (Log page, L): on a PC in the folder
 *        of the file list, where F saves the log; on the RP2350pc OPCOM.LOG on the USB stick or
 *        card, through the queue that writes while the line is quiet.
 * @param app    The program.
 * @param text   The text.
 * @param length Its bytes.
 * @return 0, or -1 when it could not be written (no stick, no file).
 */
int app_host_opcom_log(App *app, const char *text, size_t length);

/**
 * @brief --feed: the bytes of a file into the terminal, as if a host had sent them.
 * @param app   The program; its session has a terminal.
 * @param path  The file.
 * @param error Gets a line of text when -1 is returned.
 * @param cap   Room in error.
 * @return 0, or -1 when the file could not be read (the program then ends: a picture of an
 *         empty screen would look like a result).
 */
int app_host_feed(App *app, const char *path, char *error, size_t cap);

/**
 * @brief Start what the program serves besides the terminal: the MCP server of --mcp.
 * @param app     The program.
 * @param options The command line.
 * @param error   Gets a line of text when -1 is returned.
 * @param cap     Room in error.
 * @return 0, or -1 when it could not be started (a port that is taken ends the program, so the
 *         AI is not quietly left talking to another program on that port).
 */
int app_host_start(App *app, const AppOptions *options, char *error, size_t cap);

/**
 * @brief Serve what came in since the last call (MCP requests). Never waits.
 * @param app    The program.
 * @param now_ms The clock of app_tick.
 */
void app_host_poll(App *app, uint64_t now_ms);

/**
 * @brief The port of the MCP server, for the statistics page.
 * @param app The program.
 * @return The port, or 0 when none runs.
 */
int app_host_mcp_port(const App *app);

/**
 * @brief Stop what app_host_start started.
 * @param app The program.
 */
void app_host_stop(App *app);

#endif

/*
 * options.h - the command line of ndterm and ndtermx, the same for both.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 *   PROGRAM [-m tdv2200|vt100] [-l LANGUAGE] [--telnet|--ssh|--serial] [-p PORT]
 *           [ADDRESS [PORT] | --exec [PROGRAM ARGUMENTS]]
 *   PROGRAM --help | --version
 *
 * As the telnet and ssh commands take them: "ndterm localhost 2323" and
 * "ndterm --ssh ronny@nd100 -p 2222". A port may be given after the address or with -p, not
 * both, and not when the address has one already. For a serial port the number after the
 * device is its speed: "ndterm --serial /dev/ttyUSB0 19200".
 *
 * --plot FILE shows a Tektronix plot file (.plt, .tek): the terminal goes into graphics first
 * (the VT100: CSI ? 38 h, its 4014 picture; the TDV 2200: US, its graphics board) and the
 * file's bytes follow; no connection. "ndtermx -m vt100 --plot sin.plt". With --baud N the
 * bytes come at that line speed (10 bits a byte, as the RP2350pc's "plot FILE BAUD"), so a
 * file of several pictures is seen drawn one after another.
 *
 * --exec runs a program of this machine on a pseudo terminal: every word after it is the program
 * and its arguments, "ndtermx -m vt100 --exec vttest"; with no word, the user's shell ($SHELL).
 * Linux, macOS and the BSDs (rtnet exec_posix.c); other builds say it is not built in.
 *
 * --telnet, --ssh and --serial give the kind of the address; telnet without them. The older
 * forms that rt_conn_parse reads are still taken when typed, but are not shown anywhere. LANGUAGE is one of the codes of
 * rt_keys_language_code (no dk sv de us fr sds fao en ch fi is); without -l: no for the TDV 2200,
 * us for the VT100.
 */
#ifndef OPTIONS_H
#define OPTIONS_H

#include <stdbool.h>
#include <stddef.h>

#include "retroterm/rt_keys.h"
#include "rtnet/rt_conn.h"

/** What the command line asked for. */
typedef struct
{
    RtModel model;         /**< RT_MODEL_TDV2200 without -m */
    RtLanguage language;   /**< keyboard layout and national characters */
    bool model_given;      /**< -m was on the line: it wins over the settings file */
    bool language_given;   /**< -l was on the line: it wins over the settings file */
    bool has_address;      /**< false: the program asks for one */
    RtConnAddress address; /**< valid when has_address */
    bool help;             /**< --help: print the usage and end */
    bool version;          /**< --version: print the version and end */
    const char *port_text; /**< the value of -p as given, or NULL; read by options_parse */
    const char *font;      /**< --font rom|truetype|FILE.ttf, or NULL: the settings file's */
    const char *feed;      /**< --feed FILE: its bytes go into the terminal at start, or NULL */
    const char *plot;      /**< --plot FILE: a Tektronix plot file, shown in graphics, or NULL */
    long plot_baud;        /**< --baud N with --plot: fed at that line speed; 0 = all at once */
    const char *shot;      /**< --shot FILE.ppm: ndtermx writes one picture and ends, or NULL */
    const char *keylog;    /**< --keylog FILE: ndtermx writes each key from the PC and the bytes
                                it sent there, or NULL */
    int mcp_port;          /**< --mcp PORT: the MCP server listens on 127.0.0.1:PORT; 0: none */
} AppOptions;

/**
 * @brief Read the command line.
 * @param argc    As main gets it.
 * @param argv    As main gets it.
 * @param options Set; the defaults where the line says nothing.
 * @param error   Gets a line of text for the user when -1 is returned; may be NULL.
 * @param cap     Room in error.
 * @return 0, or -1 for a line that can not be read or a NULL pointer.
 */
int options_parse(int argc, char *const argv[], AppOptions *options, char *error, size_t cap);

/**
 * @brief An address from words of the command line, as the settings file and the menu keep it:
 *        "nd100 2323", "--ssh ronny@nd100 22", "--serial /dev/ttyS0 9600" or
 *        "serial:/dev/ttyS0,9600,7E1" (rt_conn_describe makes these).
 * @param words   The words, separated by blanks.
 * @param address Set when 0 is returned.
 * @param error   Gets a line of text for the user when -1 is returned; may be NULL.
 * @param cap     Room in error.
 * @return 0, or -1 when the words can not be read, name no address, or for a NULL pointer.
 */
int options_address(const char *words, RtConnAddress *address, char *error, size_t cap);

/**
 * @brief The words after the program name in a usage line.
 * @return Constant text.
 */
const char *options_usage(void);

/**
 * @brief The terminal type that a model is called on the line, as the C# emulator names it.
 * @param model The model.
 * @return "TDV2200" or "VT100".
 */
const char *options_terminal_type(RtModel model);

#endif

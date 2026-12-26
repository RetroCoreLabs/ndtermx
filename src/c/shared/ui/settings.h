/*
 * settings.h - what a user chooses in the menu and keeps for the next start: the terminal
 * model, the keyboard language and the keys that send another TDV key.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Kept in a text file of lines "name = value"; # starts a comment:
 *
 *   model = tdv2200            tdv2200 or vt100
 *   language = no              a code of rt_keys_language_code
 *   alt.H = HJELP              ALT and H sends HJELP; any name rt_keys_find_name knows, or a
 *   alt.Q = none               key number such as G53; "none": ALT and Q sends no TDV key
 *   key.Home = G54             Home alone sends G54 (SLUTT); also End, PageUp, PageDown,
 *   key.Shift+F1 = none        Insert, Delete and F1 to F11, alone or with Shift (rt_keymap.h)
 *   last = localhost 2323      the address of the last connect, as words of the command line
 *   font = rom                 screen font of ndtermx: rom (the TDV ROM font), truetype (the
 *                              font built into ndtermx) or the path of a .ttf file
 *   colours = Amber            a colour set of rt_colours.h, or two hex colours:
 *                              colours = #00FF88 #001911 (text, background)
 *   host = nd100 | nd100 2323 | tdv2200 | no
 *                              a host of the menu's list: name, address, model, language
 *   statusbar = off            on (the default) or off: the status line and the key row
 *                              below the screen are not drawn; written only when off
 *   tekshow = live             after a program leaves the Tektronix 4014 mode (ESC ETX): key
 *                              (the default) keeps its picture shown until a key or click, live
 *                              shows it only while the mode is on; written only when live
 *   xtermtek = on              the TDV 2200 also takes xterm's CSI ? 38 h (Tektronix 4014),
 *                              an extra the real terminal does not have; off (the default) is
 *                              written only when on (RtSwitches.xterm_tek)
 *   whoareyou = on             the TDV 2200 answers ESC Z, CSI c and CSI 0 c as a VT100 does,
 *                              ESC [ ? 1 ; 2 c, so vttest finds a terminal; the real one is
 *                              silent; off by default, written only when on
 *                              (RtSwitches.answers_who)
 *   enter = lf | crlf          what Return sends: cr (the default, as the TDV RETURN key,
 *                              keys_table.c C13), lf or crlf; written only when not cr
 *   push.5 = 44617461          a PUSH key (1 to 16) as hex pairs, the same bytes as the host's
 *                              ESC P P 05 4461 7461 ESC \ (TDV 2215 manual 7.5); 12, 32 or 48
 *                              bytes (rt_term_push_capacity); written only when not empty
 *   pckeyboard = no            the layout of a PC keyboard on the RP2350pc: auto (the
 *                              default: the keyboard's country code, else Norwegian), us,
 *                              no, sv, da, de; written only when not auto
 *   saver = 2                  the screen saver, 1 to 10 (saver.h): 1 falling letters, 2 the
 *                              ND logo, 3 stars, 4 Life, 5 wire shapes, 6 fireworks,
 *                              7 northern lights, 8 punched tape, 9 Lissajous, 10 blank (no
 *                              pixel lit); or random (the default: any of 1 to 9, a new one
 *                              each 10 minutes);
 *                              written only when not random
 *   saverwait = 10             minutes with no key or mouse before the screen saver starts by
 *                              itself: off, 1, 2, 5, 10 (the default), 15, 30 or 60; written
 *                              only when not 10
 *   kermitauto = on            a Kermit Send-Init packet from the host starts a receive by
 *                              itself (RetroTerm kermit-autodetect); off (the default, as
 *                              RetroTerm) or on; written only when on
 *   storage = card             where the RP2350pc saves logs, screenshots and downloads when a
 *                              USB stick and an SD card are both in: stick (the default) or
 *                              card; written only when card
 *   mousespeed = 4             how far the pointer of a USB mouse on the RP2350pc goes for a
 *                              count of the mouse: 1, 2, 3 (the default), 4, 6 or 8 times;
 *                              written only when not 3
 *   datalog = on               off (the default) or on: the bytes sent and received are
 *                              logged as text (data_log.h); written only when on
 *   echo = on                  off (the default) or on: what is typed is also shown on the
 *                              screen (local echo), for a line that does not echo; written
 *                              only when on
 *
 * Only keys that were changed are written. The command line wins over the file. The text is
 * read and made here, in a buffer (settings_parse, settings_write); the file on disk is
 * settings_file.h, so a build without files (the RP2350pc) can keep the same text in flash.
 */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>
#include <stddef.h>

#include "retroterm/rt_colours.h"
#include "retroterm/rt_keymap.h"
#include "retroterm/rt_keys.h"
#include "retroterm/rt_term.h"

#define SETTINGS_LAST_MAX  120u /**< longest last address, without the NUL */
#define SETTINGS_VIDEO_MAX 15u
/** Names of pckeyboard, in the order of PcLayout (ndtermx-rp2350pc/pc_layout.h). */
#define SETTINGS_PCKEYBOARD {"auto", "us", "no", "sv", "da", "de"}
#define SETTINGS_PCKEYBOARDS 6
/** The waits of saverwait in minutes, in the order the menu steps through them; 0 is off. */
#define SETTINGS_SAVERWAITS        {0, 1, 2, 5, 10, 15, 30, 60}
#define SETTINGS_SAVERWAIT_COUNT   8
#define SETTINGS_SAVERWAIT_DEFAULT 10 /* a choice: screen burn takes hours, 10 minutes is safe */

/** The speeds of mousespeed, in the order the menu steps through them. */
#define SETTINGS_MOUSESPEEDS {1, 2, 3, 4, 6, 8}
#define SETTINGS_MOUSESPEED_COUNT   6
#define SETTINGS_MOUSESPEED_DEFAULT 3 /**< Ronny, 11 December 2026: 1 "moves very slow" */  /**< longest video mode name, without the NUL */
#define SETTINGS_HOSTS_MAX 16   /**< hosts in the list */
#define SETTINGS_NAME_MAX  24u  /**< longest name of a host, without the NUL */
/** Longest settings text. Worked out: 16 hosts of up to about 180 bytes, the RT_KEYMAP_SLOTS (52)
 *  key lines of under 64 bytes, and the other lines, come to under 7 KB. */
#define SETTINGS_TEXT_MAX 8192u

/** A host of the list: where it is and how its terminal is set. */
typedef struct
{
    char name[SETTINGS_NAME_MAX + 1u];
    char address[SETTINGS_LAST_MAX + 1u]; /**< words of the command line: "nd100 2323" */
    RtModel model;
    RtLanguage language;
} SettingsHost;

/** The settings. */
typedef struct
{
    RtModel model;
    RtLanguage language;
    RtKeymap keys;     /**< the keys as Ronny set them; rt_keymap.h of the library */
    RtColours colours; /**< the screen colours (ndtermx); rt_colours.h of the library */
    char font[SETTINGS_LAST_MAX + 1u]; /**< screen font (ndtermx): rom, truetype or a .ttf path */
    char last[SETTINGS_LAST_MAX + 1u]; /**< address of the last connect; empty: none yet */
    bool statusbar; /**< the status line and the key row are drawn; "statusbar" */
    bool xterm_tek; /**< the TDV 2200 also takes CSI ? 38 h; "xtermtek" */
    bool answers_who; /**< the TDV 2200 answers ESC Z and CSI c as a VT100; "whoareyou" */
    bool tek_live;  /**< the 4014 picture only while its mode is on; "tekshow = live" */
    bool echo;      /**< what is typed is also fed to the terminal (local echo); "echo" */
    int pckeyboard; /**< layout of a USB keyboard on the RP2350pc, SETTINGS_PCKEYBOARD order */
    int saver;      /**< the screen saver, 1 to 9 (saver.h), or 0 random (the default) */
    int saverwait;  /**< minutes with no key or mouse before the saver starts; 0 never */
    bool kermitauto; /**< a Kermit Send-Init from the host starts a receive; off by default */
    int storage;    /**< where a board saves files when both are in: 0 USB stick, 1 SD card */
    int mousespeed; /**< pixels a USB mouse count moves the RP2350pc pointer: SETTINGS_MOUSESPEEDS */
    bool datalog;   /**< the bytes both ways are logged (data_log.h); "datalog" */
    int enter;      /**< what Return sends: 0 CR (the default), 1 LF, 2 CR LF; "enter" */
    uint8_t push[RT_PUSH_KEYS][RT_PUSH_MAX]; /**< the PUSH keys, kept as the TDV's EAROM;
                                                  "push.1" .. "push.16" */
    uint8_t push_length[RT_PUSH_KEYS];       /**< bytes in each; 0 empty */
    char video[SETTINGS_VIDEO_MAX + 1u]; /**< video mode of a board (RP2350pc): "640x480",
                                              "720x400", "720x480"; empty: the board's own */
    SettingsHost hosts[SETTINGS_HOSTS_MAX];
    int host_count;
} AppSettings;

/**
 * @brief The settings of a first start: TDV 2200, US keyboard, the library's ALT keys, no last
 *        address.
 * @param settings Set.
 */
void settings_defaults(AppSettings *settings);

/**
 * @brief Take into the saved settings what changed in the settings in use, except the model,
 *        the language and the screen font. A host of the list sets the model and language only
 *        while connected to it (Ronny, 4 December 2026), and --font is for one run; all three
 *        change in the file only by the menu.
 * @param in_use The settings in use.
 * @param saved  The settings of the file; all but model, language and font are made those in
 *               use.
 */
void settings_keep(const AppSettings *in_use, AppSettings *saved);

/**
 * @brief The screen font after rom: truetype, and from truetype or a path back to rom.
 * @param font The font setting; changed.
 * @param cap  Room in font.
 */
void settings_next_font(char *font, size_t cap);

/**
 * @brief Read settings text: lines "name = value", # starts a comment. A line that can not be
 *        read is skipped and named in error; the others are still taken.
 * @param settings Changed by the lines.
 * @param text     The text, ended by a NUL; lines end with LF (a CR before it is left out).
 * @param source   Name for the error text, such as the file path; NULL: "settings".
 * @param error    Gets the first line that could not be read; may be NULL.
 * @param cap      Room in error.
 * @return 0, or -1 when a line could not be read or for a NULL pointer.
 */
int settings_parse(AppSettings *settings, const char *text, const char *source, char *error,
                   size_t cap);

/**
 * @brief Make the settings text, as settings_parse reads it.
 * @param settings The settings.
 * @param buffer   Gets the text, ended by a NUL. SETTINGS_TEXT_MAX + 1 bytes is always enough.
 * @param cap      Room in buffer.
 * @return Bytes of text without the NUL, or -1 when it does not fit or for a NULL pointer.
 */
int settings_write(const AppSettings *settings, char *buffer, size_t cap);

#endif

/*
 * session.h - a terminal and its connection to a host: what both programs do, without the
 * window.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The terminal lives from session_create to session_destroy; the connection may come and go
 * in between. Bytes from the host go into the terminal; keys and typed characters go out as the
 * terminal's keyboard sends them; the terminal's own answers go back to the host. Of the things
 * a TDV does itself when a key is pressed (RtKeyLocal), CLEAR and BREAK are carried out here;
 * SHIFT, CTRL, CAPS and LOCK are the window's business, and LOCAL, the printer and the menu of
 * the TDV are not done.
 *
 * ALT and a key of the host sends the TDV key that the settings give (rt_keymap_alt), in
 * Extended Control Mode as the library does for its own ALT table (alt_press in keys_tdv.c).
 *
 * One Session is used by one thread.
 */
#ifndef SESSION_H
#define SESSION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "retroterm/rt_keys.h"
#include "retroterm/rt_term.h"
#include "rtnet/rt_conn.h"
#include "data_log.h"
#include "settings.h"

/** A terminal and its connection. */
typedef struct
{
    RtTerm *term;
    void *term_memory;       /**< the caller's memory for the terminal, or NULL: allocated */
    size_t term_memory_size; /**< bytes in term_memory */
    RtConn *conn;          /**< NULL while not connected */
    AppSettings settings;  /**< model, language and ALT keys in use */
    RtConnAddress address; /**< of the last connect, for the status line */
    uint32_t bells;        /**< BEL received; the program rings and may set it back to 0 */
    size_t printed;        /**< bytes the terminal printed (CSI i); not yet written anywhere */
    bool lost;             /**< the host closed the connection or it failed */
    /* Counts for the statistics; the bytes of the open connection are in its RtConnStatus. */
    uint64_t sent_before;     /**< data bytes sent on connections that are closed now */
    uint64_t received_before; /**< data bytes received on connections that are closed now */
    uint32_t connects;        /**< connections opened */
    uint32_t keys;            /**< keys and characters that sent bytes */
    uint32_t breaks;          /**< breaks sent */
    time_t started;           /**< when session_create ran */
    time_t connected;         /**< when the open connection was made; 0 without one */
    RtConnAskFn ask;          /**< asks the user while a connection is made (SSH); may be NULL */
    void *ask_ctx;            /**< given to ask */
    DataLog *log;             /**< bytes both ways go here when not NULL (settings "datalog") */
    /** When not NULL the terminal's answers go here in place of the line (the light pen test
        of pen_test.c plays the host). */
    void (*answer_tap)(void *ctx, const uint8_t *data, size_t length);
    void *answer_tap_ctx; /**< given to answer_tap */
    /** When not NULL every received piece is shown to it first; when it returns true it took
        the bytes and the terminal does not get them (a Kermit transfer, or its Send-Init scan
        starting one). */
    bool (*receive_tap)(void *ctx, const uint8_t *data, size_t length);
    void *receive_tap_ctx; /**< given to receive_tap */
    /** The bytes typed keys sent since the program last set typed_count to 0 (the key log of
        ndtermx --keylog and MCP terminal_pckey); the first sizeof typed are kept. */
    uint8_t typed[64];
    size_t typed_count;
    uint64_t now_ms;   /**< the program's clock, set by app_tick */
    /** The 4580 key (rt_keys_info) that last sent something, for the status line's "tx FUNK"
        (Ronny, 20 December 2026: to see on the board which key a PC key gave), and when;
        key_ms 0: none yet. Typed characters set neither. */
    int last_key;
    uint64_t key_ms;
    uint64_t cross_ms; /**< when the graphics board's cross-hair last got a key */
} Session;

/**
 * @brief Make the terminal, not connected.
 * @param session  Set.
 * @param settings Model, language and ALT keys.
 * @return 0, or -1 without memory or for a NULL pointer.
 */
int session_create(Session *session, const AppSettings *settings);

/**
 * @brief Make the terminal in the caller's memory, not connected. For a program without a heap
 *        (the RP2350pc build, c/docs/rp2350pc/port-analysis.md): nothing is allocated, and a
 *        change of model makes the new terminal in the same memory.
 * @param session  Set.
 * @param settings Model, language and ALT keys.
 * @param memory   Memory for the terminal, aligned as malloc gives it; owned by the caller and
 *                 kept until session_destroy. NULL: allocated, as session_create does.
 * @param size     Bytes in memory; rt_term_size or more.
 * @return 0, or -1 for a NULL pointer, memory too small or not aligned, or no memory.
 */
int session_create_in(Session *session, const AppSettings *settings, void *memory, size_t size);

/**
 * @brief Connect; a connection that is open is closed first.
 * @param session The session.
 * @param address Where to.
 * @param error   Gets a line of text for the user when -1 is returned; may be NULL.
 * @param cap     Room in error.
 * @return 0 or -1.
 */
int session_connect(Session *session, const RtConnAddress *address, char *error, size_t cap);

/**
 * @brief Close the connection; the terminal and its screen stay.
 * @param session The session.
 */
void session_disconnect(Session *session);

/**
 * @brief Tell if a connection is open and working.
 * @param session The session.
 * @return true when connected.
 */
bool session_connected(const Session *session);

/**
 * @brief Use another terminal model. The terminal is made again, so its screen is cleared. A
 *        telnet host was told the terminal type at the connect; it learns the new one only at
 *        the next connect.
 * @param session The session.
 * @param model   The model.
 * @return 0, or -1 without memory (the old terminal is then kept). With the caller's memory
 *         (session_create_in) the new terminal replaces the old one in that memory; it cannot
 *         fail there, because the memory was checked when the session was made.
 */
int session_set_model(Session *session, RtModel model);

/**
 * @brief Take what has come from the host into the terminal. Never waits.
 * @param session The session.
 * @return 1 when bytes came, 0 when none came or not connected, -1 when the connection was lost
 *         now.
 */
int session_pump(Session *session);

/**
 * @brief A key of the host computer was pressed.
 * @param session The session.
 * @param host    RT_HOST_ code, or the upper case ASCII code of a letter or digit.
 * @param mods    RT_MOD_ bits.
 * @return true when the key types a character: the program then sends that character with
 *         session_text. False when the key was dealt with here.
 */
bool session_key(Session *session, int host, unsigned mods);

/**
 * @brief A character was typed.
 * @param session   The session.
 * @param codepoint Unicode character.
 * @param mods      RT_MOD_CTRL makes a control code of a letter; other bits have no effect.
 */
void session_text(Session *session, uint32_t codepoint, unsigned mods);

/**
 * @brief A key of the TDV 2200 keyboard was pressed by its number, for a menu of keys or the
 *        keyboard drawn on the screen. On a VT100 nothing is sent.
 * @param session The session.
 * @param key     Key from 0 to rt_keys_count() - 1.
 * @param mods    RT_MOD_ bits, as pressed with it on the TDV keyboard.
 */
void session_press(Session *session, int key, unsigned mods);

/**
 * @brief Carry out the answer to a key of the TDV keyboard drawn on the screen
 *        (rt_vkeyboard_press): its bytes, the text of a PUSH key, CLEAR or BREAK.
 * @param session The session.
 * @param press   The answer.
 * @param bytes   The bytes of the answer, press->bytes of them.
 */
void session_send_press(Session *session, const RtKeyPress *press, const uint8_t *bytes);

/**
 * @brief Send the break of the BREAK key.
 * @param session The session.
 */
void session_break(Session *session);

/**
 * @brief Send bytes to the host as they are, not through the keyboard tables.
 * @param session  The session; nothing is sent while not connected.
 * @param data     Bytes.
 * @param length   How many.
 */
void session_send(Session *session, const uint8_t *data, size_t length);

/**
 * @brief How the connection is doing.
 * @param session The session.
 * @param status  Set; text is "not connected" without a connection.
 */
void session_status(const Session *session, RtConnStatus *status);

/**
 * @brief Close the connection and free the terminal.
 * @param session The session, or NULL.
 */
void session_destroy(Session *session);

#endif

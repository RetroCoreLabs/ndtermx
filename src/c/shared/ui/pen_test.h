/*
 * pen_test.h - the built-in light pen test of ndtermx and the RP2350pc board.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The program plays the host: it gives the terminal the same bytes as
 * src/c/tools/td720-lightpen-test.py (a frame, a cross, a text, ESC " 1 q and ESC SUB), takes the
 * 40h report the terminal sends back in place of the line, draws a cross at the reported place
 * and a line from the last hit, prints the report on the text screen and arms the pen again.
 * So a click goes the whole way - pixel, board dot, report, drawing - with no host (Ronny,
 * 10 December 2026: "have this as a built in test ... so i can also test this on the rp2350pc").
 */
#ifndef PEN_TEST_H
#define PEN_TEST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "retroterm/rt_term.h"

/** Mouse buttons, as the status line names them. */
enum
{
    PEN_TEST_LEFT = 1,
    PEN_TEST_MIDDLE = 2,
    PEN_TEST_RIGHT = 3
};

/** State of the test. */
typedef struct
{
    bool on;             /**< the test runs: the terminal's answers come here, not to the line */
    uint8_t report[8];   /**< the report being taken: 40h X X Y Y and the end byte */
    size_t report_len;   /**< bytes in report */
    bool report_ready;   /**< a whole report waits for pen_test_poll */
    bool has_last;       /**< last_x and last_y hold a hit */
    int last_x;          /**< the last hit, Tektronix units */
    int last_y;          /**< the last hit, Tektronix units */
    unsigned hits;       /**< hits since the start */
    bool has_pointer;    /**< pointer_x and pointer_y hold a place */
    int pointer_x;       /**< the mouse, board dot 0-719 */
    int pointer_y;       /**< the mouse, board dot 0-335 from the bottom */
    bool has_click;      /**< click_x and click_y hold a place */
    int click_x;         /**< the last click, board dot */
    int click_y;         /**< the last click, board dot */
    int click_button;    /**< the last click's button: PEN_TEST_LEFT, _MIDDLE or _RIGHT */
} PenTest;

/**
 * @brief Start: clear the picture, draw the frame, the cross and the text, arm the pen.
 * @param test The test.
 * @param term The terminal (a TDV 2200: the TD720 board is in it).
 */
void pen_test_start(PenTest *test, RtTerm *term);

/**
 * @brief Stop. A pen still waiting is given a hit whose report is thrown away, so the host's
 *        held bytes are read; then CAN puts the terminal back to text.
 * @param test The test.
 * @param term The terminal.
 */
void pen_test_stop(PenTest *test, RtTerm *term);

/**
 * @brief Bytes the terminal sent while the test runs (in place of the line). Only kept here;
 *        pen_test_poll acts on them, outside the terminal's own call.
 * @param test   The test.
 * @param data   The bytes.
 * @param length How many.
 */
void pen_test_take(PenTest *test, const uint8_t *data, size_t length);

/**
 * @brief Act on a whole report: mark, line, the report as text, arm again. Call from the main
 *        loop (app_tick).
 * @param test The test.
 * @param term The terminal.
 */
void pen_test_poll(PenTest *test, RtTerm *term);

/**
 * @brief Where the mouse is, for the status line.
 * @param test  The test.
 * @param dot_x Board dot 0-719.
 * @param dot_y Board dot 0-335 from the bottom.
 */
void pen_test_pointer(PenTest *test, int dot_x, int dot_y);

/**
 * @brief Where a click was, for the status line (the report itself comes from the terminal).
 * @param test  The test.
 * @param dot_x Board dot 0-719.
 * @param dot_y  Board dot 0-335 from the bottom.
 * @param button PEN_TEST_LEFT, PEN_TEST_MIDDLE or PEN_TEST_RIGHT; another value shows as "?".
 *               Every button is the hit (RetroTerm, TDV 2200); the button is only shown.
 */
void pen_test_click(PenTest *test, int dot_x, int dot_y, int button);

/**
 * @brief The status line while the test runs: pointer, last click, last report, hits.
 * @param test The test.
 * @param text Gets the line.
 * @param cap  Bytes in text.
 */
void pen_test_status(const PenTest *test, char *text, size_t cap);

#endif

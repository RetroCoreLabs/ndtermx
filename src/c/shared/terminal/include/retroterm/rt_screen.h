/*
 * rt_screen.h - a copy of the screen, for drawing it outside the lock of the terminal.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No operating system, no drawing, no memory allocation. The caller owns the RtScreen. Only
 * rt_term_copy reads the terminal; a caller with more than one thread calls it under the lock that
 * it holds for rt_term_feed, and reads the copy without it.
 *
 * A NULL pointer never crashes a function here: rt_term_copy copies nothing and returns false,
 * rt_screen_text gives the empty text.
 */
#ifndef RT_SCREEN_H
#define RT_SCREEN_H

#include "retroterm/rt_term.h"

/** Copy of a terminal's screen. Set it to zero before its first use, and for another terminal. */
typedef struct
{
    uint32_t version;                  /**< of the terminal; 0: nothing copied yet */
    uint32_t row_version[RT_MAX_ROWS]; /**< of each row */
    RtModel model;
    int rows;
    int cols;
    RtState state;
    RtLampState lamps[RT_LAMPS];
    RtLineSize sizes[RT_MAX_ROWS];
    RtCell cells[RT_MAX_ROWS][RT_MAX_COLS]; /**< rows and cols of them are the screen */
} RtScreen;

/**
 * @brief Bring a copy up to date. Only the rows that changed are copied.
 * @param term   Terminal.
 * @param screen Copy.
 * @return true when anything changed.
 */
bool rt_term_copy(const RtTerm *term, RtScreen *screen);

/** Marked text, given by the host; both ends belong to it. */
typedef struct
{
    bool on;
    bool block; /**< a rectangle; false: from the start to the end through whole lines */
    int row0;   /**< the start or the end, in any order */
    int col0;
    int row1;
    int col1;
} RtSelection;

/**
 * @brief Give the text of a screen, or of the marked part of it, as UTF-8. Rows are joined with
 *        LF and the blanks at the end of a row are left out. A character that Unicode does not
 *        have (rt_cell_unicode gives 0) is U+FFFD.
 * @param screen    Copy of the screen; NULL gives an empty text.
 * @param selection Marked part; NULL, or one that is not on, for the whole screen.
 * @param out       Buffer; it gets as much as it has room for and always ends in NUL. May be NULL
 *                  when cap is 0.
 * @param cap       Its size.
 * @return The bytes the whole text needs, without the NUL, as snprintf does.
 */
size_t rt_screen_text(const RtScreen *screen, const RtSelection *selection, char *out, size_t cap);

#endif

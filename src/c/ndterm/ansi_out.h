/*
 * ansi_out.h - a copied screen written as ANSI codes and UTF-8, for a terminal window of the
 * operating system (xterm, Windows Terminal, macOS Terminal and the like).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No operating system: the bytes go into the caller's buffer. Only the rows whose version
 * changed are written again, each whole, from its first column. What is used of the window:
 *
 *   CUP, ED 2, EL       place the cursor, clear the window, clear the rest of a row
 *   SGR                 bold 1, low 2, italic 3, underline 4, blink 5, inverse 7, hidden 8,
 *                       strike 9; colours 30-37, 90-97, 38;5;N and 38;2;R;G;B, and the same
 *                       for the background
 *   ESC # 3 4 5 6       line sizes; a window that does not know them shows the line single
 *   DECTCEM, DECSCUSR   cursor on and off, its shape
 *
 * A character is what rt_cell_unicode gives. Where it gives 0 (a TDV picture that Unicode does
 * not have) U+FFFD is written. A control character of the screen (a TDV shows them in its
 * transparent mode) is never sent to the window as itself, where it would act: 00 to 1F become
 * the pictures U+2400 to U+241F, 7F becomes U+2421, 80 to 9F become U+FFFD.
 *
 * Not handled: a character that the window shows two columns wide (Chinese, Japanese, emoji)
 * moves the rest of its row one column to the right.
 */
#ifndef ANSI_OUT_H
#define ANSI_OUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "retroterm/rt_screen.h"

/** Longest status line, in bytes, without the NUL. */
#define ANSI_STATUS_MAX 255u

/** Room that one row always fits in: 132 cells, each with a change of pen of at most 54 bytes
 *  and a character of at most 4. */
#define ANSI_ROW_MAX 8192u

/** Room that one frame of a full screen of 25 rows of 132 columns always fits in. */
#define ANSI_FRAME_MAX (((size_t)RT_MAX_ROWS * ANSI_ROW_MAX) + 1024u)

/** What the window shows, so that only changes are written. Zero it before the first frame.
 *  One AnsiOut is used by one thread. */
typedef struct
{
    bool valid;                        /**< false: clear the window and write all */
    bool row_written[RT_MAX_ROWS];     /**< the row is in the window since it was cleared */
    uint32_t row_version[RT_MAX_ROWS]; /**< versions of the rows as written */
    int win_rows;                      /**< size of the window when last written */
    int win_cols;
    char status[ANSI_STATUS_MAX + 1u]; /**< status line as written */
    int cursor_row;                    /**< cursor as last placed; -1: hidden */
    int cursor_col;
    int cursor_style;             /**< RtCursorStyle as last set; -1: never set */
    char row_bytes[ANSI_ROW_MAX]; /**< one row is put together here before it goes out */
} AnsiOut;

/**
 * @brief Forget what the window shows: the next frame clears it and writes all.
 * @param out The state.
 */
void ansi_out_reset(AnsiOut *out);

/**
 * @brief Write what changed since the last frame.
 * @param out      The state; changed.
 * @param screen   Copy of the screen.
 * @param status   Status rows, written in inverse on the rows below the screen that the window
 *                 has; rows are separated by LF (the status line, then the key row). Printable
 *                 ASCII only, other bytes are written as '?'. May be NULL.
 * @param win_rows Rows of the window; rows of the screen below it are not written.
 * @param win_cols Columns of the window; the rest of a longer row is not written.
 * @param buf      Gets the bytes.
 * @param cap      Room in buf; ANSI_FRAME_MAX is always enough. With less, the rows that did not
 *                 fit are written by the next frame.
 * @return Number of bytes; 0 when nothing changed or for a NULL pointer.
 */
size_t ansi_out_frame(AnsiOut *out, const RtScreen *screen, const char *status, int win_rows,
                      int win_cols, char *buf, size_t cap);

/**
 * @brief The character that is written for a cell.
 * @param cell The cell.
 * @return A Unicode character that is safe to send to a window; a space for NULL.
 */
uint32_t ansi_out_char(const RtCell *cell);

#endif

/*
 * page_test.h - the built-in test of the TDV 2200's character pages (ESC A to ESC L).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The program plays the host: it gives the terminal bytes that draw all 768 pictures of the
 * pages, 12 rows (ESC A to ESC L) of 64 codes (20h to 5Fh), each row after a label "A " to "L ".
 * A picture is ROM picture page x 100h + (code - 20h) + 40h x (letter mod 4), page 1 for
 * ESC A-D, 2 for E-H, 3 for I-L (answer of the TDV firmware session, 18 December 2026). After a
 * screenshot, src/c/tools/check_pages.c compares every cell with the character ROM, dot by dot
 * (Ronny, 19 December 2026: "after board load you can draw the full ESC and do a screenshot and
 * compare to what is expected").
 */
#ifndef PAGE_TEST_H
#define PAGE_TEST_H

#include <stddef.h>
#include <stdint.h>

#include "retroterm/rt_term.h"

#define PAGE_TEST_ROWS  12 /**< ESC A to ESC L, one row each, from row 0 */
#define PAGE_TEST_CODES 64 /**< codes 20h to 5Fh in a row */
#define PAGE_TEST_LEFT  2  /**< column of the first picture: the label is in columns 0 and 1 */

/**
 * @brief Draw the test: Extended Control on, the screen cleared, the 12 rows; the cursor ends on
 *        row PAGE_TEST_ROWS, column 0, under the pictures.
 * @param term A TDV 2200; nothing happens for another model or NULL.
 */
void page_test_draw(RtTerm *term);

/**
 * @brief The ROM picture a cell of the test must show.
 * @param row Row from 0.
 * @param col Column from 0.
 * @return 100h to 3FFh, or -1 for a cell that holds no picture (a label, or off the test).
 */
int page_test_picture(int row, int col);

#endif

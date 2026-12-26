/*
 * td720_font.h - the TD720 graphics board's ROM fonts (td720_font.c, generated).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef TD720_FONT_H
#define TD720_FONT_H

#include <stdint.h>

#define TD720_FONTS     5    /* fonts 0 to 4 in board ROM U53 */
#define TD720_CHARS     95   /* 20h to 7Eh */
#define TD720_FONT_ROWS 6    /* every ROM descriptor: 6 rows */
#define TD720_FONT_COLS 7    /* 7 columns */
#define TD720_ADVANCE   9    /* dots from one character to the next */
#define TD720_LINE      10   /* dots from one line to the next */
#define TD720_DROP      (-2) /* rows lower for a flagged character (FEh) */

/* [font][character - 20h][row from the bottom]: 7 dots, bit 6 the left one. */
extern const uint8_t g_td720_font[TD720_FONTS][TD720_CHARS][TD720_FONT_ROWS];

/* [font]: a string of TD720_CHARS '0' or '1'; '1' is a character drawn two rows lower. */
extern const char *const g_td720_font_drop[TD720_FONTS];

#endif

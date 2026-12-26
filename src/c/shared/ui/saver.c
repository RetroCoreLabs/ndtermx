/*
 * saver.c - the screen saver (saver.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The numbers are those of matrix.js and animate.js on https://www.hackercorp.no/ (read
 * 11 December 2026): a trail of TAIL_SIZE 16 characters per column, the characters a-z and 0-9
 * picked again at every step; a column starts at floor(random * rows - 2/3 * rows); each step
 * moves it one row down, and past rows + 16 it starts again at -floor(random * MAX_V_DELAY 8);
 * a step every 7th animation frame (FRAME_SKIP 6), about 8.6 a second at 60 Hz. The page draws
 * trail cell c with opacity (c + 1) / 16, the head (c = 15) the brightest; a screen of lit and
 * dark pixels shows cell c where a fixed 4 x 4 pattern lets (c + 1) of 16 cells through, and
 * the head in reverse. The page leaves a gap of 10 pixels beside each 8-pixel character: here
 * every other text column.
 *
 * The page draws a-z and 0-9 in its own font (matrix.css loads matrix.otf), and the font gives
 * the strange look. That font is not copied: a program that draws pixels (saver_row) uses
 * k_glyphs below instead, 34 shapes drawn by hand for this saver on 11 December 2026 (Ronny
 * chose own glyphs over converting the font); a text program (saver_screen) shows the letters.
 */
#include "saver.h"

#include <string.h>

#include "logo_nd.h"
#include "saver_fx.h"

#define TAIL_SIZE   16
#define MAX_V_DELAY 8
#define STEP_MS     116u /* 7 frames at 60 Hz */
#define LOGO_STEP_MS 40u /* the logo: 25 steps a second */
#define LOGO_SPEED   2   /* pixels a step, across and down */

#define MATRIX_GLYPHS     34
#define MATRIX_GLYPH_ROWS 14 /* as the TDV ROM font, RT_RENDER_TDV_GLYPH_ROWS */
#define CELL_HEAD         0x80u /* in Saver.grid: the head of a trail, drawn in reverse */

/* The page's characters (matrix.js buildValidCharacters). */
static const char k_chars[] = "abcdefghijklmnopqrstuvwxyz0123456789";

// clang-format off
/* 4 x 4 ordered dither thresholds 0-15: a cell shows when its trail level is above it. */
static const uint8_t k_pattern[4][4] = {
    { 0,  8,  2, 10},
    {12,  4, 14,  6},
    { 3, 11,  1,  9},
    {15,  7, 13,  5},
};
// clang-format on

/* The saver's own glyphs, 8 pixels wide, bit 7 the left pixel; each row shown beside its hex. */
// clang-format off
static const uint8_t k_glyphs[MATRIX_GLYPHS][MATRIX_GLYPH_ROWS] = {
    { /* A */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x7Eu, /* .######. */
        0x02u, /* ......#. */
        0x14u, /* ...#.#.. */
        0x18u, /* ...##... */
        0x10u, /* ...#.... */
        0x10u, /* ...#.... */
        0x20u, /* ..#..... */
        0x20u, /* ..#..... */
        0x40u, /* .#...... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* B */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x02u, /* ......#. */
        0x04u, /* .....#.. */
        0x08u, /* ....#... */
        0x38u, /* ..###... */
        0x48u, /* .#..#... */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* C */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x08u, /* ....#... */
        0x7Eu, /* .######. */
        0x42u, /* .#....#. */
        0x42u, /* .#....#. */
        0x02u, /* ......#. */
        0x04u, /* .....#.. */
        0x04u, /* .....#.. */
        0x08u, /* ....#... */
        0x30u, /* ..##.... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* D */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x7Eu, /* .######. */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0xFEu, /* #######. */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* E */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x04u, /* .....#.. */
        0xFEu, /* #######. */
        0x0Cu, /* ....##.. */
        0x14u, /* ...#.#.. */
        0x24u, /* ..#..#.. */
        0x44u, /* .#...#.. */
        0x84u, /* #....#.. */
        0x04u, /* .....#.. */
        0x18u, /* ...##... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* F */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x10u, /* ...#.... */
        0x10u, /* ...#.... */
        0x7Eu, /* .######. */
        0x12u, /* ...#..#. */
        0x12u, /* ...#..#. */
        0x22u, /* ..#...#. */
        0x22u, /* ..#...#. */
        0x42u, /* .#....#. */
        0x8Cu, /* #...##.. */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* G */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x10u, /* ...#.... */
        0x7Eu, /* .######. */
        0x10u, /* ...#.... */
        0x10u, /* ...#.... */
        0x7Eu, /* .######. */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* H */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x10u, /* ...#.... */
        0x1Eu, /* ...####. */
        0x22u, /* ..#...#. */
        0x42u, /* .#....#. */
        0x04u, /* .....#.. */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x10u, /* ...#.... */
        0x60u, /* .##..... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* I */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x20u, /* ..#..... */
        0x3Fu, /* ..###### */
        0x42u, /* .#....#. */
        0x82u, /* #.....#. */
        0x04u, /* .....#.. */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x10u, /* ...#.... */
        0x60u, /* .##..... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* J */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x7Eu, /* .######. */
        0x02u, /* ......#. */
        0x02u, /* ......#. */
        0x02u, /* ......#. */
        0x02u, /* ......#. */
        0x02u, /* ......#. */
        0x02u, /* ......#. */
        0x7Eu, /* .######. */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* K */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x24u, /* ..#..#.. */
        0xFEu, /* #######. */
        0x24u, /* ..#..#.. */
        0x24u, /* ..#..#.. */
        0x04u, /* .....#.. */
        0x04u, /* .....#.. */
        0x08u, /* ....#... */
        0x10u, /* ...#.... */
        0x60u, /* .##..... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* L */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0xC0u, /* ##...... */
        0x22u, /* ..#...#. */
        0x02u, /* ......#. */
        0x02u, /* ......#. */
        0x04u, /* .....#.. */
        0x08u, /* ....#... */
        0x10u, /* ...#.... */
        0x60u, /* .##..... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* M */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x7Eu, /* .######. */
        0x02u, /* ......#. */
        0x04u, /* .....#.. */
        0x08u, /* ....#... */
        0x0Cu, /* ....##.. */
        0x12u, /* ...#..#. */
        0x21u, /* ..#....# */
        0x40u, /* .#...... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* N */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x20u, /* ..#..... */
        0x20u, /* ..#..... */
        0x7Eu, /* .######. */
        0x22u, /* ..#...#. */
        0x24u, /* ..#..#.. */
        0x20u, /* ..#..... */
        0x20u, /* ..#..... */
        0x20u, /* ..#..... */
        0x1Eu, /* ...####. */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* O */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x82u, /* #.....#. */
        0x42u, /* .#....#. */
        0x02u, /* ......#. */
        0x02u, /* ......#. */
        0x04u, /* .....#.. */
        0x08u, /* ....#... */
        0x10u, /* ...#.... */
        0x60u, /* .##..... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* P */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x20u, /* ..#..... */
        0x3Eu, /* ..#####. */
        0x42u, /* .#....#. */
        0xA2u, /* #.#...#. */
        0x14u, /* ...#.#.. */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x10u, /* ...#.... */
        0x60u, /* .##..... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* Q */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x06u, /* .....##. */
        0x78u, /* .####... */
        0x04u, /* .....#.. */
        0xFEu, /* #######. */
        0x04u, /* .....#.. */
        0x04u, /* .....#.. */
        0x04u, /* .....#.. */
        0x08u, /* ....#... */
        0x30u, /* ..##.... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* R */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x3Cu, /* ..####.. */
        0x00u, /* ........ */
        0x7Eu, /* .######. */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x10u, /* ...#.... */
        0x20u, /* ..#..... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* S */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x10u, /* ...#.... */
        0x10u, /* ...#.... */
        0x10u, /* ...#.... */
        0x18u, /* ...##... */
        0x14u, /* ...#.#.. */
        0x12u, /* ...#..#. */
        0x10u, /* ...#.... */
        0x10u, /* ...#.... */
        0x10u, /* ...#.... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* T */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0xFEu, /* #######. */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x10u, /* ...#.... */
        0x20u, /* ..#..... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* U */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x7Cu, /* .#####.. */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0xFEu, /* #######. */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* V */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x7Eu, /* .######. */
        0x02u, /* ......#. */
        0x04u, /* .....#.. */
        0x48u, /* .#..#... */
        0x30u, /* ..##.... */
        0x10u, /* ...#.... */
        0x08u, /* ....#... */
        0x04u, /* .....#.. */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* W */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x10u, /* ...#.... */
        0x7Eu, /* .######. */
        0x04u, /* .....#.. */
        0x08u, /* ....#... */
        0x1Cu, /* ...###.. */
        0x2Au, /* ..#.#.#. */
        0x49u, /* .#..#..# */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* X */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x04u, /* .....#.. */
        0x04u, /* .....#.. */
        0x04u, /* .....#.. */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x14u, /* ...#.#.. */
        0x22u, /* ..#...#. */
        0x42u, /* .#....#. */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* Y */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0xFEu, /* #######. */
        0x08u, /* ....#... */
        0x14u, /* ...#.#.. */
        0x22u, /* ..#...#. */
        0x41u, /* .#.....# */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* Z */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x01u, /* .......# */
        0x02u, /* ......#. */
        0x04u, /* .....#.. */
        0x88u, /* #...#... */
        0x50u, /* .#.#.... */
        0x20u, /* ..#..... */
        0x50u, /* .#.#.... */
        0x88u, /* #...#... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* 0 */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x3Cu, /* ..####.. */
        0x42u, /* .#....#. */
        0x42u, /* .#....#. */
        0x42u, /* .#....#. */
        0x42u, /* .#....#. */
        0x42u, /* .#....#. */
        0x42u, /* .#....#. */
        0x42u, /* .#....#. */
        0x3Cu, /* ..####.. */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* 1 */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x18u, /* ...##... */
        0x14u, /* ...#.#.. */
        0x10u, /* ...#.... */
        0x10u, /* ...#.... */
        0x10u, /* ...#.... */
        0x10u, /* ...#.... */
        0x10u, /* ...#.... */
        0x10u, /* ...#.... */
        0x38u, /* ..###... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* 2 */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x3Cu, /* ..####.. */
        0x42u, /* .#....#. */
        0x40u, /* .#...... */
        0x40u, /* .#...... */
        0x20u, /* ..#..... */
        0x10u, /* ...#.... */
        0x08u, /* ....#... */
        0x04u, /* .....#.. */
        0x7Eu, /* .######. */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* 3 */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x3Cu, /* ..####.. */
        0x42u, /* .#....#. */
        0x02u, /* ......#. */
        0x02u, /* ......#. */
        0x1Cu, /* ...###.. */
        0x02u, /* ......#. */
        0x02u, /* ......#. */
        0x42u, /* .#....#. */
        0x3Cu, /* ..####.. */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* 4 */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x04u, /* .....#.. */
        0x0Cu, /* ....##.. */
        0x14u, /* ...#.#.. */
        0x24u, /* ..#..#.. */
        0x44u, /* .#...#.. */
        0xFEu, /* #######. */
        0x04u, /* .....#.. */
        0x04u, /* .....#.. */
        0x04u, /* .....#.. */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* 5 */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x7Eu, /* .######. */
        0x02u, /* ......#. */
        0x02u, /* ......#. */
        0x7Cu, /* .#####.. */
        0x40u, /* .#...... */
        0x40u, /* .#...... */
        0x40u, /* .#...... */
        0x42u, /* .#....#. */
        0x3Cu, /* ..####.. */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* 6 */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x3Cu, /* ..####.. */
        0x42u, /* .#....#. */
        0x02u, /* ......#. */
        0x02u, /* ......#. */
        0x7Cu, /* .#####.. */
        0x42u, /* .#....#. */
        0x42u, /* .#....#. */
        0x42u, /* .#....#. */
        0x3Cu, /* ..####.. */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
    { /* 7 */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x7Eu, /* .######. */
        0x40u, /* .#...... */
        0x40u, /* .#...... */
        0x20u, /* ..#..... */
        0x10u, /* ...#.... */
        0x10u, /* ...#.... */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x08u, /* ....#... */
        0x00u, /* ........ */
        0x00u, /* ........ */
        0x00u, /* ........ */
    },
};
// clang-format on

/* xorshift32: small, and the same picture for the same seed. */
static uint32_t next_random(uint32_t *seed)
{
    uint32_t x = (*seed != 0u) ? *seed : 0x2545F491u;

    x ^= x << 13u;
    x ^= x >> 17u;
    x ^= x << 5u;
    *seed = x;
    return x;
}

/* A whole number 0 .. n-1. */
static int random_below(uint32_t *seed, int n)
{
    return (n > 0) ? (int)(next_random(seed) % (uint32_t)n) : 0;
}

/* The cells of this step: a trail of TAIL_SIZE per used column, new characters each step. */
static void fill_grid(Saver *saver)
{
    uint32_t seed = saver->seed ^ saver->steps;

    memset(saver->grid, 0, sizeof saver->grid);
    for (int c = 0; c < saver->cols; c += 2) /* the page's gap beside each character */
    {
        for (int t = 0; t < TAIL_SIZE; t++)
        {
            /* matrix.js draws trail cell t at row y + t - TAIL_SIZE; t = 15 is the head */
            const int r = saver->y[c] + t - TAIL_SIZE;
            const int ch = random_below(&seed, (int)sizeof k_chars - 1);

            if ((r < 0) || (r >= saver->rows) || (t < k_pattern[r & 3][(c / 2) & 3]))
            {
                continue; /* off the screen, or thinned out at this level */
            }
            saver->grid[r][c] = (uint8_t)((unsigned)(ch + 1) | ((t == (TAIL_SIZE - 1)) ? CELL_HEAD : 0u));
        }
    }
}

void saver_start(Saver *saver, int kind, int cols, int rows, int width, int height,
                 uint64_t now_ms)
{
    if (saver == NULL)
    {
        return;
    }
    const uint32_t seed = (uint32_t)now_ms ^ 0x9E3779B9u;

    memset(saver, 0, sizeof *saver);
    saver->on = true;
    saver->kind = ((kind >= SAVER_MATRIX) && (kind <= SAVER_COUNT)) ? kind : SAVER_MATRIX;
    if ((saver->kind >= SAVER_STARS) && (saver->kind <= SAVER_LISSAJOUS))
    {
        saver->fx = saver_fx_start(saver->kind, width, height, seed);
        saver->kind = (saver->fx != NULL) ? saver->kind : SAVER_MATRIX;
    }
    saver->width = width;
    saver->height = height;
    /* the logo starts at a place of the random numbers, going down to the right */
    saver->logo_x = (width > LOGO_ND_WIDTH) ? (int)(seed % (uint32_t)(width - LOGO_ND_WIDTH)) : 0;
    saver->logo_y =
        (height > LOGO_ND_HEIGHT) ? (int)((seed >> 12u) % (uint32_t)(height - LOGO_ND_HEIGHT)) : 0;
    saver->logo_dx = LOGO_SPEED;
    saver->logo_dy = LOGO_SPEED;
    saver->cols = (cols > RT_MAX_COLS) ? RT_MAX_COLS : ((cols < 1) ? 1 : cols);
    saver->rows = (rows > RT_MAX_ROWS) ? RT_MAX_ROWS : ((rows < 1) ? 1 : rows);
    saver->seed = seed;
    for (int c = 0; c < saver->cols; c++)
    {
        /* floor(random * rows - 2/3 * rows): most trails start above the screen */
        saver->y[c] = random_below(&saver->seed, saver->rows) - ((2 * saver->rows) / 3);
    }
    fill_grid(saver);
    saver->next_ms = now_ms;
}

void saver_stop(Saver *saver)
{
    if (saver != NULL)
    {
        saver->on = false;
        saver_fx_stop(saver->fx);
        saver->fx = NULL;
    }
}

bool saver_tick(Saver *saver, uint64_t now_ms)
{
    if ((saver == NULL) || !saver->on || (now_ms < saver->next_ms))
    {
        return false;
    }
    saver->steps++;
    if (saver->kind == SAVER_BLANK)
    {
        saver->next_ms = now_ms + 1000u; /* nothing moves; a step a second keeps it drawn */
        return true;
    }
    if (saver->fx != NULL)
    {
        saver->next_ms = now_ms + saver_fx_step_ms(saver->fx);
        saver_fx_step(saver->fx);
        return true;
    }
    if (saver->kind == SAVER_LOGO)
    {
        /* a side, the top or the bottom turns that part of its move round */
        const int right = saver->width - LOGO_ND_WIDTH;
        const int bottom = saver->height - LOGO_ND_HEIGHT;

        saver->next_ms = now_ms + LOGO_STEP_MS;
        saver->logo_x += saver->logo_dx;
        saver->logo_y += saver->logo_dy;
        if ((saver->logo_x <= 0) || (saver->logo_x >= right))
        {
            saver->logo_x = (saver->logo_x <= 0) ? 0 : ((right > 0) ? right : 0);
            saver->logo_dx = -saver->logo_dx;
        }
        if ((saver->logo_y <= 0) || (saver->logo_y >= bottom))
        {
            saver->logo_y = (saver->logo_y <= 0) ? 0 : ((bottom > 0) ? bottom : 0);
            saver->logo_dy = -saver->logo_dy;
        }
        return true;
    }
    saver->next_ms = now_ms + STEP_MS;
    for (int c = 0; c < saver->cols; c++)
    {
        int y = saver->y[c] + 1;

        if (y > (saver->rows + TAIL_SIZE))
        {
            y = -random_below(&saver->seed, MAX_V_DELAY);
        }
        saver->y[c] = y;
    }
    fill_grid(saver);
    return true;
}

void saver_screen(const Saver *saver, RtScreen *screen, RtModel model)
{
    if ((saver == NULL) || (screen == NULL))
    {
        return;
    }
    screen->model = model;
    screen->rows = saver->rows;
    screen->cols = saver->cols;
    screen->version++;
    memset(&screen->state, 0, sizeof screen->state);
    screen->state.video_on = true; /* 0 is the TDV's screen off (STX/ETX, 2215 8.4) */
    screen->state.cursor_visible = false;
    for (int r = 0; r < saver->rows; r++)
    {
        screen->sizes[r] = RT_LINE_SINGLE;
        screen->row_version[r]++;
        memset(screen->cells[r], 0, sizeof screen->cells[r]);
        for (int c = 0; c < saver->cols; c++)
        {
            screen->cells[r][c].codepoint = ' ';
            screen->cells[r][c].tdv_char = ' ';
        }
    }
    for (int r = 0; r < saver->rows; r++)
    {
        for (int c = 0; c < saver->cols; c++)
        {
            const unsigned v = saver->grid[r][c];

            if (v == 0u)
            {
                continue;
            }
            RtCell *const cell = &screen->cells[r][c];
            const char ch = k_chars[(v & 0x7Fu) - 1u];

            cell->codepoint = (uint32_t)(uint8_t)ch;
            cell->tdv_char = (uint8_t)ch;
            cell->attrs = ((v & CELL_HEAD) != 0u) ? (uint16_t)RT_ATTR_REVERSE : 0u;
        }
    }
}

/* The logo's pixels in one row of the area. */
static void logo_row(const Saver *saver, int y, uint8_t *row, int row_bytes)
{
    const int line = y - saver->logo_y;

    if ((line < 0) || (line >= LOGO_ND_HEIGHT))
    {
        return;
    }
    const uint8_t *const bits = &g_logo_nd_bits[line * LOGO_ND_ROW_BYTES];

    for (int x = 0; x < LOGO_ND_WIDTH; x++)
    {
        const int px = saver->logo_x + x;

        if (((bits[x >> 3] & (0x80u >> (x & 7))) != 0u) && (px >= 0) && ((px >> 3) < row_bytes))
        {
            row[px >> 3] |= (uint8_t)(0x80u >> (px & 7));
        }
    }
}

/* The trails' pixels in one row of the area: glyph row of each cell, the head in reverse. */
static void matrix_row(const Saver *saver, int y, uint8_t *row, int row_bytes)
{
    const int cell_w = saver->width / saver->cols;
    const int cell_h = saver->height / saver->rows;

    if ((cell_w < 1) || (cell_h < 1) || (y >= (cell_h * saver->rows)))
    {
        return;
    }
    const int r = y / cell_h;
    const int gy = ((y % cell_h) * MATRIX_GLYPH_ROWS) / cell_h;

    for (int c = 0; c < saver->cols; c++)
    {
        const unsigned v = saver->grid[r][c];

        if (v == 0u)
        {
            continue;
        }
        const unsigned bits = k_glyphs[((v & 0x7Fu) - 1u) % MATRIX_GLYPHS][gy];
        const bool head = (v & CELL_HEAD) != 0u;

        for (int i = 0; i < cell_w; i++)
        {
            const int px = (c * cell_w) + i;
            const bool lit = (i < 8) && ((bits & (0x80u >> (unsigned)i)) != 0u);

            if ((lit != head) && ((px >> 3) < row_bytes))
            {
                row[px >> 3] |= (uint8_t)(0x80u >> (unsigned)(px & 7));
            }
        }
    }
}

void saver_row(const Saver *saver, int y, uint8_t *row, int row_bytes)
{
    if ((saver == NULL) || (row == NULL) || (y < 0))
    {
        return;
    }
    if (saver->kind == SAVER_BLANK)
    {
        return; /* no pixel set: the row stays as the caller cleared it */
    }
    if (saver->fx != NULL)
    {
        saver_fx_row(saver->fx, y, row, row_bytes);
    }
    else if (saver->kind == SAVER_LOGO)
    {
        logo_row(saver, y, row, row_bytes);
    }
    else
    {
        matrix_row(saver, y, row, row_bytes);
    }
}

const char *saver_name(int kind)
{
    static const char *const k_names[SAVER_COUNT] = {
        "Matrix",    "ND logo",        "Starfield",  "Game of Life", "Wire shapes",
        "Fireworks", "Northern lights", "Punched tape", "Lissajous",    "Blank",
    };

    return ((kind >= 1) && (kind <= SAVER_COUNT)) ? k_names[kind - 1] : k_names[0];
}

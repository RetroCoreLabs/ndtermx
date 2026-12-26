/*
 * saver.h - the screen saver of ndtermx and the RP2350pc board: falling trails of letters and
 * digits, after Ronny's own JavaScript on https://www.hackercorp.no/ (matrix.js, animate.js).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Win+Space starts it (Ronny, 11 December 2026: an easter egg; more savers may come later as a
 * choice). It fills a text screen of its own, which the program draws as it draws the
 * terminal (rt_render_paint), so it needs no drawing code of its own.
 */
#ifndef SAVER_H
#define SAVER_H

#include <stdbool.h>
#include <stdint.h>

#include "retroterm/rt_screen.h"

/** The savers (settings "saver"). */
enum
{
    SAVER_MATRIX = 1, /**< falling trails of letters and digits */
    SAVER_LOGO = 2,     /**< the ND logo moving about, turning at the sides (logo_nd.h) */
    SAVER_STARS = 3,    /**< dots flying out from the middle (saver_fx.c, as 4 to 9) */
    SAVER_LIFE = 4,     /**< Conway's Game of Life */
    SAVER_SHAPES = 5,   /**< wire shapes turning */
    SAVER_FIREWORKS = 6,
    SAVER_LIGHTS = 7,   /**< northern lights */
    SAVER_TAPE = 8,     /**< punched paper tape */
    SAVER_LISSAJOUS = 9,
    SAVER_BLANK = 10,   /**< nothing: every pixel dark (Ronny, 12 December 2026) */
    SAVER_COUNT = 10,   /**< the highest number */
    SAVER_DRAWN = 9     /**< the highest that draws something: random picks 1 .. this */
};

struct SaverFx;

/** State of the saver. */
typedef struct
{
    bool on;                /**< it runs: the program shows the saver, not the terminal */
    int kind;               /**< SAVER_MATRIX .. SAVER_LISSAJOUS */
    struct SaverFx *fx;     /**< kinds 3 to 9: the effect (saver_fx.h), owned here */
    int width;              /**< pixels of the area the logo moves in */
    int height;
    int logo_x;             /**< the logo's top left corner, pixels */
    int logo_y;
    int logo_dx;            /**< its move per step: +1 or -1 pixel times SAVER_LOGO_SPEED */
    int logo_dy;
    int cols;               /**< text columns of the screen it fills */
    int rows;               /**< text rows */
    int y[RT_MAX_COLS];     /**< each trail's row below its head, as matrix.js keeps it */
    uint8_t grid[RT_MAX_ROWS][RT_MAX_COLS]; /**< this step's cells: 0 empty, else 1 + character
                                                 number, bit 7 the head of a trail */
    uint32_t seed;          /**< the random numbers */
    uint64_t next_ms;       /**< when the next step is due */
    uint32_t steps;         /**< steps made, for the screen's version numbers */
} Saver;

/**
 * @brief Start it.
 * @param saver  The saver.
 * @param kind   SAVER_MATRIX .. SAVER_LISSAJOUS; another value, or an effect that gets no
 *               memory, is SAVER_MATRIX. Stop a running saver first (its effect is freed there).
 * @param cols   Text columns (the terminal's, 80), for the matrix.
 * @param rows   Text rows.
 * @param width  Pixels across the area, for the logo.
 * @param height Pixels down.
 * @param now_ms Clock.
 */
void saver_start(Saver *saver, int kind, int cols, int rows, int width, int height,
                 uint64_t now_ms);

/**
 * @brief OR the saver's pixels into one row of a 1-bit picture of the area: the logo, or the
 *        trails in the saver's own glyphs (not the terminal's font).
 * @param saver     The saver.
 * @param y         The row, 0 at the top of the area.
 * @param row       The row's bytes, bit 7 the left pixel (RT_PIXEL_MONO1).
 * @param row_bytes How many.
 */
void saver_row(const Saver *saver, int y, uint8_t *row, int row_bytes);

/**
 * @brief The saver's name for menus and logs.
 * @param kind SAVER_MATRIX .. SAVER_LISSAJOUS.
 * @return A fixed text; "Matrix" for another value.
 */
const char *saver_name(int kind);

/**
 * @brief Stop it; the program shows the terminal again (copy it in full: the saver's screen was
 *        in its place).
 * @param saver The saver.
 */
void saver_stop(Saver *saver);

/**
 * @brief Make a step when one is due.
 * @param saver  The saver.
 * @param now_ms Clock.
 * @return true when a step was made: fill the screen again with saver_screen.
 */
bool saver_tick(Saver *saver, uint64_t now_ms);

/**
 * @brief Fill a text screen with the matrix saver's picture, in letters: the head of each trail in reverse, the
 *        rest thinning out towards the tail.
 * @param saver  The saver.
 * @param screen Filled; its model, rows and cols are set, and every row's version moves on so
 *               rt_render_paint draws it all.
 * @param model  The terminal's model (the font it is drawn in).
 */
void saver_screen(const Saver *saver, RtScreen *screen, RtModel model);

#endif

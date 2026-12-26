/*
 * saver_fx.h - the screen savers that draw a whole picture of their own (saver.h kinds 3 to 9):
 * starfield, Game of Life, turning wire shapes, fireworks, northern lights, punched tape and
 * Lissajous curves. Ronny chose these on 11 December 2026 from a list of ideas.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Each effect draws into a 1-bit picture of the area (bit 7 the left pixel, as RT_PIXEL_MONO1)
 * at each step; the program copies its rows out with saver_fx_row. All sums are whole numbers.
 */
#ifndef SAVER_FX_H
#define SAVER_FX_H

#include <stdint.h>

/** One running effect: its state and its picture (saver_fx.c). */
typedef struct SaverFx SaverFx;

/**
 * @brief Start an effect.
 * @param kind   SAVER_STARS .. SAVER_LISSAJOUS (saver.h).
 * @param width  Pixels across the area.
 * @param height Pixels down.
 * @param seed   Random numbers.
 * @return The effect, owned by the caller (saver_fx_stop frees it), or NULL for another kind,
 *         a size of 0, or no memory.
 */
SaverFx *saver_fx_start(int kind, int width, int height, uint32_t seed);

/**
 * @brief Draw the next picture.
 * @param fx The effect; NULL does nothing.
 */
void saver_fx_step(SaverFx *fx);

/**
 * @brief How long a step lasts.
 * @param fx The effect.
 * @return Milliseconds; 100 for NULL.
 */
uint32_t saver_fx_step_ms(const SaverFx *fx);

/**
 * @brief OR one row of the picture into a row of the program's.
 * @param fx        The effect; NULL does nothing.
 * @param y         The row, 0 at the top.
 * @param row       The program's row, bit 7 the left pixel.
 * @param row_bytes Its bytes.
 */
void saver_fx_row(const SaverFx *fx, int y, uint8_t *row, int row_bytes);

/**
 * @brief Free an effect.
 * @param fx The effect, or NULL.
 */
void saver_fx_stop(SaverFx *fx);

#endif

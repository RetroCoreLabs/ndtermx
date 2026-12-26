/*
 * screen_font.h - the characters of the terminal screen in TrueType through SDL_ttf: the font of
 * the host that RtPaint.font asks for (rt_render.h). DejaVu Sans Mono built in, or a font file.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * One thread only. SDL_ttf must be started (key_font_open) before a font is chosen.
 */
#ifndef SCREEN_FONT_H
#define SCREEN_FONT_H

#include <stdbool.h>
#include <stdint.h>

#include "retroterm/rt_render.h"

/**
 * @brief Choose the font of the screen.
 * @param name The setting "font" of the settings file: "rom", "truetype" (DejaVu Sans Mono) or
 *             the path of a .ttf file.
 * @return 1 when a TrueType font is in use, 0 for the ROM font, -1 when the file could not be
 *         read (then the ROM font is used, and SDL_GetError says why).
 */
int screen_font_choose(const char *name);

/** @brief Close the font of the screen; the ROM font is used after it. */
void screen_font_close(void);

/**
 * @brief The draw function of RtCellFont: one character centred in a cell.
 * @param context   Not used.
 * @param surface   Pixels, RT_PIXEL_ARGB32.
 * @param area      The cell (larger on a line of double size).
 * @param clip      Nothing outside it is touched.
 * @param codepoint The Unicode character.
 * @param bold      Drawn bold.
 * @param color     0xAARRGGBB.
 * @return 0 drawn, -1 when there is no TrueType font or it lacks the character.
 */
int screen_font_draw(void *context, const RtSurface *surface, RtRect area, RtRect clip,
                     uint32_t codepoint, bool bold, uint32_t color);

#endif

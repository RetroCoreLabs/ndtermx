/*
 * key_font.h - the labels of the drawn keyboard in DejaVu Sans through SDL_ttf: the font of the
 * host that rt_vk_render_font asks for, so that the labels scale with the keyboard and are made
 * smaller rather than cut.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * One thread only: the fonts of each size are kept in a table of this file.
 */
#ifndef KEY_FONT_H
#define KEY_FONT_H

#include <stdint.h>

#include "retroterm/rt_render.h"

/**
 * @brief Start SDL_ttf. Call once, after SDL_Init.
 * @return 0, or -1 when SDL_ttf can not start (SDL_GetError says why).
 */
int key_font_open(void);

/** @brief Close the fonts and SDL_ttf. */
void key_font_close(void);

/**
 * @brief The draw function of RtVkFont (rt_vk_render.h): one label centred in area.
 * @param context Not used.
 * @param surface Pixels, RT_PIXEL_ARGB32.
 * @param area    Where the label goes; its height is the height of a line.
 * @param clip    Nothing outside it is touched.
 * @param utf8    The label.
 * @param color   0xAARRGGBB.
 * @return 0 drawn whole; 1 cut, because even the smallest size is too wide; -1 when the font
 *         lacks a character of the label, so the library uses the ROM font.
 */
int key_font_draw(void *context, const RtSurface *surface, RtRect area, RtRect clip,
                  const char *utf8, uint32_t color);

#endif

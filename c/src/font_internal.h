/*
 * font_internal.h - the fonts, for drawing.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * A glyph is RT_TDV_HEIGHT or RT_VT_HEIGHT bytes, one a row from the top; bit 7 is the left pixel.
 */
#ifndef FONT_INTERNAL_H
#define FONT_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

#include "term_internal.h"

#define RT_FONT_WIDTH 8
#define RT_TDV_HEIGHT 14 /* rows 15 and 16 of the ROM are empty and are not drawn */
#define RT_TDV_ROM_GLYPHS 1024 /* pictures of the character ROM U63 (965115) */
#define RT_TDV_GLYPHS     1026 /* and O with dots and sharp s (font_tdv2200.c) */
#define RT_VT_HEIGHT  10
#define RT_VT_GLYPHS  128

extern const uint8_t g_rt_font_tdv2200[RT_TDV_GLYPHS][RT_TDV_HEIGHT];
extern const uint8_t g_rt_font_vt100[RT_VT_GLYPHS][RT_VT_HEIGHT];

/**
 * @brief The glyph of a cell.
 * @param model Model whose font is meant.
 * @param cell  Cell.
 * @return Rows of the glyph, or NULL when the font has none.
 */
const uint8_t *rt_font_glyph(RtModel model, const RtCell *cell);

/**
 * @brief The TDV 2200 glyph of a Unicode character, from any set of the ROM.
 * @param codepoint Character.
 * @return RT_TDV_HEIGHT rows, or NULL when the ROM has none.
 */
const uint8_t *rt_font_tdv_unicode(uint32_t codepoint);

#endif

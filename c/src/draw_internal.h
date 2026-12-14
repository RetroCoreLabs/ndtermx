/*
 * draw_internal.h - rectangles and glyphs on a surface, for rt_render and rt_vk_render.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef DRAW_INTERNAL_H
#define DRAW_INTERNAL_H

#include "font_internal.h"
#include "retroterm/rt_render.h"

/** How a glyph is drawn. */
typedef struct
{
    const uint8_t *rows;
    int height; /**< rows of the glyph */
    int scale_x;
    int scale_y;
    int advance; /**< pixels the glyph is moved to the right, for bold */
} RtGlyphDraw;

/**
 * @brief Fill a rectangle; the part outside clip is left out.
 * @param s     Surface.
 * @param rect  Rectangle.
 * @param clip  Part of the surface.
 * @param color 0xAARRGGBB.
 */
void rt_draw_fill(const RtSurface *s, RtRect rect, RtRect clip, uint32_t color);

/**
 * @brief Write one row of pixels of a 1-bit surface from bits, a byte at a time.
 * @param s      Surface.
 * @param line   Where: one row high.
 * @param bits   A bit a pixel, bit 7 of the first byte the leftmost; 1 is ink.
 * @param clip   Part of the surface.
 * @param ink    Colour of a 1 bit (0xAARRGGBB).
 * @param ground Colour of a 0 bit.
 * @return true, or false with nothing written: not a 1-bit surface, not starting on a byte, or
 *         not wholly in clip. Use rt_draw_fill then.
 */
bool rt_draw_mono_row(const RtSurface *s, RtRect line, const uint8_t *bits, RtRect clip,
                      uint32_t ink, uint32_t ground);

/**
 * @brief Draw the set pixels of a glyph.
 * @param s     Surface.
 * @param g     Glyph.
 * @param x     Left edge.
 * @param y     Top edge.
 * @param clip  Part of the surface that may be changed.
 * @param color 0xAARRGGBB.
 */
void rt_draw_glyph(const RtSurface *s, const RtGlyphDraw *g, int x, int y, RtRect clip,
                   uint32_t color);

/**
 * @brief Tell if a surface has room for a picture.
 * @param s      Surface.
 * @param width  Of the picture.
 * @param height Of the picture.
 * @return true when it has.
 */
bool rt_draw_fits(const RtSurface *s, int width, int height);

#endif

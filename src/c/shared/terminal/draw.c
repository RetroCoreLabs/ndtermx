/*
 * draw.c - rectangles and glyphs on a surface.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "draw_internal.h"

#include <string.h>

#define PIXEL_BYTES 4u

static RtRect both(RtRect a, RtRect b)
{
    const int right = ((a.x + a.w) < (b.x + b.w)) ? a.x + a.w : b.x + b.w;
    const int bottom = ((a.y + a.h) < (b.y + b.h)) ? a.y + a.h : b.y + b.h;
    RtRect r = {.x = (a.x > b.x) ? a.x : b.x, .y = (a.y > b.y) ? a.y : b.y};

    r.w = right - r.x;
    r.h = bottom - r.y;
    return r;
}

/* The four bytes of a pixel. memcpy: the caller's pixels need no alignment. */
static void pixel_bytes(const RtSurface *s, uint32_t color, uint8_t bytes[PIXEL_BYTES])
{
    if (s->format == RT_PIXEL_ARGB32)
    {
        memcpy(bytes, &color, PIXEL_BYTES);
        return;
    }
    bytes[0] = (uint8_t)(color >> 16u);
    bytes[1] = (uint8_t)(color >> 8u);
    bytes[2] = (uint8_t)color;
    bytes[3] = (uint8_t)(color >> 24u);
}

/* Bits of one pixel of a format: 32 for the 4-byte ones. */
static unsigned bits_per_pixel(RtPixelFormat format)
{
    switch (format)
    {
    case RT_PIXEL_MONO1:
        return 1u;
    case RT_PIXEL_GREY2:
        return 2u;
    case RT_PIXEL_ARGB32:
        /* fall through */
    case RT_PIXEL_RGBA_BYTES:
        /* fall through */
    default:
        return PIXEL_BYTES * 8u;
    }
}

/* The level of a colour in a packed format, from its brightness (rt_render.h, RtPixelFormat). */
static unsigned packed_level(RtPixelFormat format, uint32_t color)
{
    const unsigned y = ((77u * ((color >> 16u) & 0xFFu)) + (150u * ((color >> 8u) & 0xFFu)) +
                        (29u * (color & 0xFFu))) >>
                       8u;

    return (format == RT_PIXEL_MONO1) ? ((y >= 128u) ? 1u : 0u) : (y >> 6u);
}

/* One pixel of a packed format: its bits set in its byte. */
static void set_packed(uint8_t *at, int x, unsigned bits, unsigned level)
{
    const unsigned per_byte = 8u / bits;
    const unsigned mask = (1u << bits) - 1u;
    const unsigned shift = (8u - bits) - (((unsigned)x % per_byte) * bits);
    uint8_t *byte = &at[(unsigned)x / per_byte];

    *byte = (uint8_t)((*byte & ~(mask << shift)) | (level << shift));
}

/* A rectangle (already clipped) in a packed format. The pixels of the bytes it covers whole are
 * written a byte at a time, the level repeated across the byte; only the part bytes at its two
 * ends a pixel at a time. Pixel by pixel throughout, a 1-bit screen of the RP2350pc took tens
 * of milliseconds (Ronny, 7 December 2026: the menu "horribly slow"); the pixels are the same. */
static void fill_packed(const RtSurface *s, RtRect r, uint32_t color)
{
    const unsigned bits = bits_per_pixel(s->format);
    const int per_byte = (int)(8u / bits);
    const unsigned level = packed_level(s->format, color);
    uint8_t whole = 0u;

    for (unsigned i = 0u; i < 8u; i += bits)
    {
        whole = (uint8_t)(whole | (level << i));
    }
    for (int y = r.y; y < (r.y + r.h); y++)
    {
        uint8_t *at = (uint8_t *)s->pixels + ((size_t)y * s->stride);
        const int end = r.x + r.w;
        int x = r.x;

        while ((x < end) && ((x % per_byte) != 0))
        {
            set_packed(at, x, bits, level);
            x++;
        }
        const int bytes = (end - x) / per_byte;

        if (bytes > 0)
        {
            memset(&at[x / per_byte], whole, (size_t)bytes);
            x += bytes * per_byte;
        }
        while (x < end)
        {
            set_packed(at, x, bits, level);
            x++;
        }
    }
}

/* A glyph of 8 pixels across at scale 1 on a 1-bit surface, starting on a byte and wholly in
 * the clip: each glyph row is one byte of the surface (bit 7 the leftmost pixel in both), its
 * lit bits set or cleared. False when the glyph is not such a one; it is then drawn by runs.
 * The same pixels as the runs, a byte at a time. */
static bool glyph_bytes(const RtSurface *s, const RtGlyphDraw *g, int x, int y, RtRect clip,
                        uint32_t color)
{
    const int left = x + g->advance;

    if ((s->format != RT_PIXEL_MONO1) || (g->scale_x != 1) || (g->scale_y != 1) ||
        ((left % 8) != 0) || (left < clip.x) || ((left + RT_FONT_WIDTH) > (clip.x + clip.w)) ||
        (y < clip.y) || ((y + g->height) > (clip.y + clip.h)) || (RT_FONT_WIDTH != 8))
    {
        return false;
    }
    const bool lit = packed_level(s->format, color) != 0u;

    for (int row = 0; row < g->height; row++)
    {
        uint8_t *byte = (uint8_t *)s->pixels + ((size_t)(y + row) * s->stride) + (left / 8);

        *byte = lit ? (uint8_t)(*byte | g->rows[row]) : (uint8_t)(*byte & ~g->rows[row]);
    }
    return true;
}

void rt_draw_fill(const RtSurface *s, RtRect rect, RtRect clip, uint32_t color)
{
    const RtRect r = both(rect, clip);
    uint8_t bytes[PIXEL_BYTES];

    if ((s->format == RT_PIXEL_MONO1) || (s->format == RT_PIXEL_GREY2))
    {
        fill_packed(s, r, color);
        return;
    }

    pixel_bytes(s, color, bytes);
    for (int y = r.y; y < (r.y + r.h); y++)
    {
        uint8_t *at = (uint8_t *)s->pixels + ((size_t)y * s->stride);

        for (int x = r.x; x < (r.x + r.w); x++)
        {
            memcpy(&at[(size_t)x * PIXEL_BYTES], bytes, PIXEL_BYTES);
        }
    }
}

bool rt_draw_mono_row(const RtSurface *s, RtRect line, const uint8_t *bits, RtRect clip,
                      uint32_t ink, uint32_t ground)
{
    const RtRect r = both(line, clip);

    if ((s->format != RT_PIXEL_MONO1) || ((line.x % 8) != 0) || (line.h != 1) || (r.h != 1) ||
        (r.x != line.x) || (r.w != line.w))
    {
        return false;
    }
    const uint8_t one = (packed_level(s->format, ink) != 0u) ? 0xFFu : 0u;
    const uint8_t zero = (packed_level(s->format, ground) != 0u) ? 0xFFu : 0u;
    uint8_t *const at = (uint8_t *)s->pixels + ((size_t)line.y * s->stride) + (line.x / 8);
    const int whole = line.w / 8;

    for (int i = 0; i < whole; i++)
    {
        at[i] = (uint8_t)((bits[i] & one) | (~bits[i] & zero));
    }
    if ((line.w % 8) != 0) /* the last byte is shared with what is beside the row */
    {
        const uint8_t mask = (uint8_t)(0xFF00u >> (unsigned)(line.w % 8));
        const uint8_t value = (uint8_t)((bits[whole] & one) | (~bits[whole] & zero));

        at[whole] = (uint8_t)((at[whole] & ~mask) | (value & mask));
    }
    return true;
}

void rt_draw_glyph(const RtSurface *s, const RtGlyphDraw *g, int x, int y, RtRect clip,
                   uint32_t color)
{
    if (glyph_bytes(s, g, x, y, clip, color))
    {
        return;
    }
    for (int row = 0; row < g->height; row++)
    {
        int col = 0;

        while (col < RT_FONT_WIDTH)
        {
            int run = 0;

            while (((col + run) < RT_FONT_WIDTH) &&
                   (((g->rows[row] >> (RT_FONT_WIDTH - 1 - col - run)) & 1) != 0))
            {
                run++;
            }
            if (run > 0)
            {
                const RtRect r = {x + (col * g->scale_x) + g->advance, y + (row * g->scale_y),
                                  run * g->scale_x, g->scale_y};

                rt_draw_fill(s, r, clip, color);
            }
            col += run + 1;
        }
    }
}

bool rt_draw_fits(const RtSurface *s, int width, int height)
{
    return (s->pixels != NULL) && (s->width >= width) && (s->height >= height) &&
           (((s->stride * 8u) / bits_per_pixel(s->format)) >= (size_t)s->width);
}

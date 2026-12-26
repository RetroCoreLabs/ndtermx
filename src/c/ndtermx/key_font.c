/*
 * key_font.c - the labels of the drawn keyboard in DejaVu Sans through SDL_ttf.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "key_font.h"

#include <SDL.h>
#include <SDL_ttf.h>
#include <stdbool.h>

#include "ndtermx_font.h"

#define SIZES    160 /* fonts kept, one per point size from 1 */
#define SIZE_MIN 6   /* smaller than this a label can not be read: it is cut instead */

static TTF_Font *s_fonts[SIZES];
static bool s_open;

int key_font_open(void)
{
    s_open = (TTF_Init() == 0);
    return s_open ? 0 : -1;
}

void key_font_close(void)
{
    for (int i = 0; i < SIZES; i++)
    {
        if (s_fonts[i] != NULL)
        {
            TTF_CloseFont(s_fonts[i]);
            s_fonts[i] = NULL;
        }
    }
    if (s_open)
    {
        TTF_Quit();
        s_open = false;
    }
}

/* The font at a point size, opened from the bytes built into the program the first time. */
static TTF_Font *font_of(int size)
{
    if (!s_open || (size < 1) || (size >= SIZES))
    {
        return NULL;
    }
    if (s_fonts[size] == NULL)
    {
        SDL_RWops *bytes = SDL_RWFromConstMem(g_ndtermx_font, (int)g_ndtermx_font_size);

        s_fonts[size] = (bytes != NULL) ? TTF_OpenFontRW(bytes, 1, size) : NULL; /* 1: frees */
    }
    return s_fonts[size];
}

/* The next character of UTF-8 of the library's labels (at most three bytes); 0 at the end. */
static uint32_t next_char(const char **text)
{
    const uint8_t *at = (const uint8_t *)*text;
    const int length = (at[0] < 0x80u) ? 1 : ((at[0] < 0xE0u) ? 2 : 3);
    uint32_t c = (length == 1) ? at[0] : (at[0] & ((length == 2) ? 0x1Fu : 0x0Fu));

    for (int i = 1; (i < length) && (at[i] != 0u); i++)
    {
        c = (c << 6u) | (at[i] & 0x3Fu);
    }
    *text += length;
    return c;
}

/* Does the font have every character of the label? */
static bool has_all(TTF_Font *font, const char *utf8)
{
    for (uint32_t c = next_char(&utf8); c != 0u; c = next_char(&utf8))
    {
        if (TTF_GlyphIsProvided32(font, c) == 0)
        {
            return false;
        }
        if (*utf8 == '\0')
        {
            break;
        }
    }
    return true;
}

/* The largest size whose line fits the height and whose text fits the width. A line lower than
 * the line of SIZE_MIN (a keyboard under about 50 percent, measured) still gets SIZE_MIN: the
 * label may then reach a little over its line, which is better than no label. SIZE_MIN with
 * *fits false when even that is too wide. */
static int size_for(const char *utf8, RtRect area, bool *fits)
{
    for (int size = (area.h < SIZES) ? area.h : (SIZES - 1); size >= SIZE_MIN; size--)
    {
        TTF_Font *font = font_of(size);
        int w = 0;
        int h = 0;

        if ((font != NULL) && ((TTF_FontHeight(font) <= area.h) || (size == SIZE_MIN)) &&
            (TTF_SizeUTF8(font, utf8, &w, &h) == 0) && (w <= area.w))
        {
            *fits = true;
            return size;
        }
    }
    *fits = false;
    return SIZE_MIN;
}

/* Lay a picture of SDL_ttf (32 bits, alpha) over the surface at x, y, inside clip. */
static void blend(const RtSurface *surface, const SDL_Surface *text, int x, int y, RtRect clip)
{
    for (int row = 0; row < text->h; row++)
    {
        const int sy = y + row;
        const uint32_t *from =
            (const uint32_t *)(const void *)((const uint8_t *)text->pixels + (row * text->pitch));
        uint32_t *to =
            (uint32_t *)(void *)((uint8_t *)surface->pixels + ((size_t)sy * surface->stride));

        for (int col = 0; (sy >= clip.y) && (sy < (clip.y + clip.h)) && (col < text->w); col++)
        {
            const int sx = x + col;
            const uint32_t a = (from[col] >> 24u) & 0xFFu;

            if ((sx < clip.x) || (sx >= (clip.x + clip.w)) || (a == 0u))
            {
                continue;
            }
            uint32_t out = 0xFF000000u;

            for (unsigned shift = 0u; shift < 24u; shift += 8u)
            {
                const uint32_t f = (from[col] >> shift) & 0xFFu;
                const uint32_t b = (to[sx] >> shift) & 0xFFu;

                out |= (((f * a) + (b * (255u - a))) / 255u) << shift;
            }
            to[sx] = out;
        }
    }
}

int key_font_draw(void *context, const RtSurface *surface, RtRect area, RtRect clip,
                  const char *utf8, uint32_t color)
{
    bool fits = false;
    const SDL_Color ink = {(uint8_t)((color >> 16u) & 0xFFu), (uint8_t)((color >> 8u) & 0xFFu),
                           (uint8_t)(color & 0xFFu), 0xFFu};

    (void)context;
    if ((surface == NULL) || (utf8 == NULL) || (utf8[0] == '\0') || (area.h < 1))
    {
        return (utf8 != NULL) && (utf8[0] == '\0') ? 0 : -1;
    }
    TTF_Font *probe = font_of(SIZE_MIN);

    if ((probe == NULL) || !has_all(probe, utf8))
    {
        return -1;
    }
    TTF_Font *font = font_of(size_for(utf8, area, &fits));
    SDL_Surface *text = (font != NULL) ? TTF_RenderUTF8_Blended(font, utf8, ink) : NULL;

    if (text == NULL)
    {
        return -1;
    }
    SDL_Surface *argb = SDL_ConvertSurfaceFormat(text, SDL_PIXELFORMAT_ARGB8888, 0);

    SDL_FreeSurface(text);
    if (argb == NULL)
    {
        return -1;
    }
    blend(surface, argb, area.x + ((area.w - argb->w) / 2), area.y + ((area.h - argb->h) / 2),
          clip);
    SDL_FreeSurface(argb);
    return fits ? 0 : 1;
}

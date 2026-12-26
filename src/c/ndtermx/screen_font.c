/*
 * screen_font.c - the characters of the terminal screen in TrueType through SDL_ttf.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "screen_font.h"

#include <SDL.h>
#include <SDL_ttf.h>
#include <stdio.h>
#include <string.h>

#include "ndtermx_font.h"

#define SIZES    200 /* point sizes kept open, from 1 */
#define AREAS    4   /* cell sizes remembered with their point size: single, wide, tall */
#define NAME_MAX 256

static TTF_Font *s_fonts[SIZES];
static char s_name[NAME_MAX]; /* "" for the ROM font, "truetype", or a path */
static struct
{
    int w;
    int h;
    int size;
} s_areas[AREAS];
static int s_area_count;

void screen_font_close(void)
{
    for (int i = 0; i < SIZES; i++)
    {
        if (s_fonts[i] != NULL)
        {
            TTF_CloseFont(s_fonts[i]);
            s_fonts[i] = NULL;
        }
    }
    s_name[0] = '\0';
    s_area_count = 0;
}

/* The font at a point size: the built-in DejaVu Sans Mono, or the chosen file. */
static TTF_Font *font_of(int size)
{
    if ((s_name[0] == '\0') || (size < 1) || (size >= SIZES))
    {
        return NULL;
    }
    if (s_fonts[size] == NULL)
    {
        if (strcmp(s_name, "truetype") == 0)
        {
            SDL_RWops *bytes = SDL_RWFromConstMem(g_ndtermx_mono, (int)g_ndtermx_mono_size);

            s_fonts[size] = (bytes != NULL) ? TTF_OpenFontRW(bytes, 1, size) : NULL;
        }
        else
        {
            s_fonts[size] = TTF_OpenFont(s_name, size);
        }
    }
    return s_fonts[size];
}

int screen_font_choose(const char *name)
{
    screen_font_close();
    if ((name == NULL) || (strcmp(name, "rom") == 0) || (name[0] == '\0') ||
        (strlen(name) >= sizeof s_name))
    {
        return 0;
    }
    (void)snprintf(s_name, sizeof s_name, "%s", name);
    if (font_of(12) == NULL)
    {
        s_name[0] = '\0'; /* a file that can not be read: the ROM font */
        return -1;
    }
    return 1;
}

/* The largest point size whose line fits the cell height and whose widest letter fits its
 * width; remembered for each cell size, since a screen has at most three. */
static int size_for(int w, int h)
{
    for (int i = 0; i < s_area_count; i++)
    {
        if ((s_areas[i].w == w) && (s_areas[i].h == h))
        {
            return s_areas[i].size;
        }
    }
    int size = (h < SIZES) ? h : (SIZES - 1);

    for (; size > 1; size--)
    {
        TTF_Font *font = font_of(size);
        int advance = 0;

        if ((font != NULL) && (TTF_FontHeight(font) <= h) &&
            (TTF_GlyphMetrics32(font, 'W', NULL, NULL, NULL, NULL, &advance) == 0) &&
            (advance <= w))
        {
            break;
        }
    }
    const int slot = (s_area_count < AREAS) ? s_area_count : (AREAS - 1);

    s_areas[slot].w = w;
    s_areas[slot].h = h;
    s_areas[slot].size = size;
    s_area_count = (s_area_count < AREAS) ? (s_area_count + 1) : AREAS;
    return size;
}

/* Lay a picture of SDL_ttf (ARGB, alpha) over the surface at x, y, inside clip. */
static void blend(const RtSurface *surface, const SDL_Surface *glyph, int x, int y, RtRect clip)
{
    for (int row = 0; row < glyph->h; row++)
    {
        const int sy = y + row;

        if ((sy < clip.y) || (sy >= (clip.y + clip.h)))
        {
            continue;
        }
        const uint32_t *from =
            (const uint32_t *)(const void *)((const uint8_t *)glyph->pixels + (row * glyph->pitch));
        uint32_t *to =
            (uint32_t *)(void *)((uint8_t *)surface->pixels + ((size_t)sy * surface->stride));

        for (int col = 0; col < glyph->w; col++)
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

int screen_font_draw(void *context, const RtSurface *surface, RtRect area, RtRect clip,
                     uint32_t codepoint, bool bold, uint32_t color)
{
    const SDL_Color ink = {(uint8_t)((color >> 16u) & 0xFFu), (uint8_t)((color >> 8u) & 0xFFu),
                           (uint8_t)(color & 0xFFu), 0xFFu};

    (void)context;
    TTF_Font *font = (surface != NULL) ? font_of(size_for(area.w, area.h)) : NULL;

    if ((font == NULL) || (TTF_GlyphIsProvided32(font, codepoint) == 0))
    {
        return -1; /* the ROM font draws it */
    }
    TTF_SetFontStyle(font, bold ? TTF_STYLE_BOLD : TTF_STYLE_NORMAL);
    SDL_Surface *glyph = TTF_RenderGlyph32_Blended(font, codepoint, ink);

    if (glyph == NULL)
    {
        return -1;
    }
    SDL_Surface *argb = SDL_ConvertSurfaceFormat(glyph, SDL_PIXELFORMAT_ARGB8888, 0);

    SDL_FreeSurface(glyph);
    if (argb == NULL)
    {
        return -1;
    }
    /* Centred across; down from the top of the cell, the line of the font centred in it. */
    blend(surface, argb, area.x + ((area.w - argb->w) / 2), area.y + ((area.h - argb->h) / 2),
          clip);
    SDL_FreeSurface(argb);
    return 0;
}

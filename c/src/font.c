/*
 * font.c - the glyph of a cell.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The ROM of the TDV 2200 has four sets of 128 glyphs: the main set, and the sets 2, 3 and 4 that
 * a cell names in its font. A cell of sets 5 to 7 is of the main set with national letters; a
 * national position of the main set is drawn from page 1 of the ROM by its stored byte.
 */
#include <stdbool.h>

#include "font_internal.h"

#define ROWS(table) (sizeof(table) / sizeof((table)[0]))
#define SET_SIZE    128u
#define O_UMLAUT    1024u /* after the 1024 ROM pictures (font_tdv2200.c) */
#define SHARP_S     1025u

// clang-format off
/* Characters of the ROM positions 1 to 31, read off the glyphs. 13 is not known; 8 equals 28. */
static const uint16_t k_letters[32] =
{
    0x0000u, 0x00C4u, 0x00C5u, 0x00C9u, 0x00DCu, 0x00C6u, 0x00D8u, 0x0152u,
    0x0000u, 0x00C7u, 0x00FCu, 0x00F9u, 0x00E7u, 0x0000u, 0x0133u, 0x00F1u,
    0x00E6u, 0x00E4u, 0x00E0u, 0x00E1u, 0x00E2u, 0x00E3u, 0x00E5u, 0x00EBu,
    0x00E8u, 0x00E9u, 0x00EAu, 0x00EFu, 0x00F6u, 0x00F8u, 0x0153u, 0x00F4u,
};
// clang-format on

/* Position of a value in a table, or the table's size. Zero is no value. */
static size_t find(const uint16_t *table, size_t size, uint32_t value)
{
    for (size_t i = 0; i < size; i++)
    {
        if ((table[i] != 0u) && (table[i] == value))
        {
            return i;
        }
    }
    return size;
}

const uint8_t *rt_font_tdv_unicode(uint32_t codepoint)
{
    if (codepoint < SET_SIZE)
    {
        return g_rt_font_tdv2200[codepoint];
    }
    if ((codepoint == 0xD6u) || (codepoint == 0xDFu))
    {
        return g_rt_font_tdv2200[(codepoint == 0xD6u) ? O_UMLAUT : SHARP_S];
    }
    size_t at = find(k_letters, ROWS(k_letters), codepoint);

    if (at < ROWS(k_letters))
    {
        return g_rt_font_tdv2200[at];
    }
    int code = rt_tdv_set_code(2u, codepoint);

    if (code >= 0)
    {
        return g_rt_font_tdv2200[SET_SIZE + (size_t)code];
    }
    code = rt_tdv_set_code(3u, codepoint);
    return (code >= 0) ? g_rt_font_tdv2200[(2u * SET_SIZE) + (size_t)code] : NULL;
}

/* The ROM position of a line drawing character is its place in DEC's set, 5F to 7E. */
static const uint8_t *vt100_glyph(uint32_t codepoint)
{
    for (uint32_t i = 0u; (codepoint >= SET_SIZE) && (i < 32u); i++)
    {
        if (rt_vt_line_drawing(0x5Fu + i) == codepoint)
        {
            return g_rt_font_vt100[i];
        }
    }
    return (codepoint < SET_SIZE) ? g_rt_font_vt100[codepoint] : NULL;
}

const uint8_t *rt_font_glyph(RtModel model, const RtCell *cell)
{
    if (model == RT_MODEL_VT100)
    {
        return vt100_glyph(cell->codepoint);
    }
    if (cell->font == RT_FONT_PAGE)
    {
        /* ESC A to ESC L: the ROM picture page x 100h + the stored character byte, page 1 to 3
           from bits 6-7 of the stored attribute byte (TDV 2200/9 S User's Guide figure 10.1;
           RetroCore Tdv2200GraphicSetsTests, all 768 codes; the TDV firmware session's answer
           of 18 December 2026). Code 20h in a page is a picture too, never a space. */
        const unsigned picture = ((unsigned)(cell->tdv_page >> 6u) * 0x100u) + cell->tdv_char;

        return (picture < RT_TDV_ROM_GLYPHS) ? g_rt_font_tdv2200[picture] : NULL;
    }
    if ((cell->font >= 2u) && (cell->font <= 4u) && (cell->codepoint < SET_SIZE))
    {
        return g_rt_font_tdv2200[((cell->font - 1u) * SET_SIZE) + cell->codepoint];
    }
    const bool main_set = (cell->font == 0u) || ((cell->font >= 5u) && (cell->font <= 7u));

    if (main_set && (cell->alt_set == 0u) && ((cell->tdv_page >> 6u) == 1u))
    {
        /* A national position (# $ % & ' @ [ \ ] ^ _ ` { | } ~) of the main set: the TDV stores
           it as a byte of the table at U93 2A2C by position and national column, with the
           attribute byte's bits 6-7 = 1 (store_bytes in tdv2200.c), and draws ROM picture
           100h + that byte, page 1 of U63. Fonts 5 to 7 (ESC % N, S, G) only say what the
           letter is as text (rt_cell_unicode); the picture comes from the ROM, every column. */
        const unsigned picture = 0x100u + cell->tdv_char;

        return (picture < RT_TDV_ROM_GLYPHS) ? g_rt_font_tdv2200[picture] : NULL;
    }
    return rt_font_tdv_unicode(cell->codepoint);
}

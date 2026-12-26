/*
 * colours.c - the colour sets a user picks for the screen.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "retroterm/rt_colours.h"

#include <stdbool.h>
#include <stdio.h>

#include "keys_internal.h"

/* "RetroTerm": the look of rt_render_look (render.c). The rest: TerminalColourPresets.BuiltIn of
 * the C# RetroTerm, RetroTerm.Core/Configuration/TerminalColours.cs, in its order. */
static const RtColourSet k_sets[] = {
    {"RetroTerm", 0xFF00FF88u, 0xFF001911u},      {"Amber", 0xFFFFBF00u, 0xFF0A0800u},
    {"Blue", 0xFF00BFFFu, 0xFF000A14u},           {"Clay", 0xFFE8D8C0u, 0xFF2B1E16u},
    {"Cyan", 0xFF00FFFFu, 0xFF001919u},           {"Green", 0xFF00FF00u, 0xFF000E00u},
    {"Green Phosphor", 0xFF00FF88u, 0xFF001911u}, {"Paper White", 0xFF222222u, 0xFFF0F0F5u},
    {"Pine", 0xFFA8E0B0u, 0xFF0E1F16u},           {"Plum", 0xFFEAD8E4u, 0xFF2A0E24u},
    {"Slate", 0xFFD8DCE0u, 0xFF1E2328u},          {"White", 0xFFF8F8F8u, 0xFF000000u},
};

#define SET_COUNT ((int)(sizeof k_sets / sizeof k_sets[0]))

const RtColourSet *rt_colours_sets(int *count)
{
    if (count != NULL)
    {
        *count = SET_COUNT;
    }
    return k_sets;
}

void rt_colours_defaults(RtColours *colours)
{
    if (colours == NULL)
    {
        return;
    }
    colours->set = 0;
    colours->foreground = k_sets[0].foreground;
    colours->background = k_sets[0].background;
}

void rt_colours_apply(const RtColours *colours, RtLook *look)
{
    if ((colours == NULL) || (look == NULL))
    {
        return;
    }
    const bool listed = (colours->set >= 0) && (colours->set < SET_COUNT);

    look->foreground = listed ? k_sets[colours->set].foreground : colours->foreground;
    look->background = listed ? k_sets[colours->set].background : colours->background;
    look->cursor = look->foreground; /* as rt_render_look: the cursor in the text colour */
}

static int hex_digit(char c)
{
    if ((c >= '0') && (c <= '9'))
    {
        return c - '0';
    }
    if ((c >= 'a') && (c <= 'f'))
    {
        return (c - 'a') + 10;
    }
    if ((c >= 'A') && (c <= 'F'))
    {
        return (c - 'A') + 10;
    }
    return -1;
}

/* Six hex digits at text; the number of characters read (6 or 7 with #), or 0. */
static int read_hex(const char *text, uint32_t *color)
{
    const int start = (text[0] == '#') ? 1 : 0;
    uint32_t value = 0u;

    for (int i = 0; i < 6; i++)
    {
        const int digit = hex_digit(text[start + i]);

        if (digit < 0)
        {
            return 0;
        }
        value = (value << 4u) | (uint32_t)digit;
    }
    *color = 0xFF000000u | value;
    return start + 6;
}

int rt_colours_hex(const char *text, uint32_t *color)
{
    uint32_t value = 0u;

    if ((text == NULL) || (color == NULL))
    {
        return -1;
    }
    const int used = read_hex(text, &value);

    if ((used == 0) || (text[used] != '\0'))
    {
        return -1;
    }
    *color = value;
    return 0;
}

int rt_colours_take(RtColours *colours, const char *value)
{
    uint32_t fg = 0u;
    uint32_t bg = 0u;

    if ((colours == NULL) || (value == NULL))
    {
        return -1;
    }
    for (int i = 0; i < SET_COUNT; i++)
    {
        if (rt_keys_same_name(k_sets[i].name, value))
        {
            colours->set = i;
            return 0;
        }
    }
    const int first = read_hex(value, &fg);
    const char *rest = &value[first];

    while (*rest == ' ')
    {
        rest++;
    }
    if ((first == 0) || (rest == &value[first]) || (rt_colours_hex(rest, &bg) != 0))
    {
        return -1;
    }
    colours->set = RT_COLOURS_OWN;
    colours->foreground = fg;
    colours->background = bg;
    return 0;
}

size_t rt_colours_text(const RtColours *colours, char *out, size_t cap)
{
    int length = -1;

    if ((colours == NULL) || (out == NULL) || (cap == 0u))
    {
        return 0u;
    }
    if ((colours->set >= 0) && (colours->set < SET_COUNT))
    {
        length = snprintf(out, cap, "%s", k_sets[colours->set].name);
    }
    else
    {
        length = snprintf(out, cap, "#%06X #%06X", (unsigned)(colours->foreground & 0xFFFFFFu),
                          (unsigned)(colours->background & 0xFFFFFFu));
    }
    return ((length > 0) && ((size_t)length < cap)) ? (size_t)length : 0u;
}

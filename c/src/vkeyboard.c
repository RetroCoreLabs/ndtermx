/*
 * vkeyboard.c - places of the keys on the screen keyboard, and pressing them.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Places: TDV2200KeyVisualRegistry.cs of the C# emulator, rounded to whole units.
 */
#include "retroterm/rt_vkeyboard.h"

#include <string.h>

#include "keys_internal.h"

/* Keys with consecutive numbers in a row, STEP units apart. */
typedef struct
{
    char row;
    uint8_t first; /* column number of the first key */
    uint8_t count;
    int16_t x;
    int16_t y;
    int16_t width; /* of each key */
    int16_t height;
} Run;

typedef struct
{
    char row;
    uint8_t column;
    RtKeyGlyph glyph;
} GlyphRow;

#define STEP        65 /* a key of 60 and the gap of 5 */
#define NAV_X       1074
#define FUNC_X      1314
#define LAMP_X      85 /* centre of the first lamp */
#define LAMP_Y      95 /* in the part of row F that has no keys */
#define LAMP_STEP   130
#define ROWS(table) (sizeof(table) / sizeof((table)[0]))

// clang-format off
static const Run s_runs[] =
{
    {'G', 0,  14, 20,     0,   60,  60},
    {'G', 14, 1,  930,    0,   88,  60},
    {'G', 47, 3,  NAV_X,  0,   60,  60},
    {'G', 51, 4,  FUNC_X, 0,   60,  60},
    {'F', 47, 3,  NAV_X,  65,  60,  60},
    {'F', 51, 4,  FUNC_X, 65,  60,  60},
    {'E', 0,  1,  20,     130, 88,  60},
    {'E', 1,  14, 113,    130, 60,  60},
    {'E', 47, 3,  NAV_X,  130, 60,  60},
    {'E', 51, 4,  FUNC_X, 130, 60,  60},
    {'D', 99, 1,  20,     195, 60,  60},
    {'D', 0,  13, 85,     195, 60,  60},
    {'D', 13, 1,  930,    195, 88,  60},
    {'D', 47, 3,  NAV_X,  195, 60,  60},
    {'D', 51, 4,  FUNC_X, 195, 60,  60},
    {'C', 99, 1,  20,     260, 60,  60},
    {'C', 0,  1,  85,     260, 76,  60},
    {'C', 1,  11, 166,    260, 60,  60},
    {'C', 12, 1,  881,    260, 72,  60},
    {'C', 13, 1,  958,    260, 60,  123},
    {'C', 47, 3,  NAV_X,  260, 60,  60},
    {'C', 51, 4,  FUNC_X, 260, 60,  60},
    {'B', 99, 1,  20,     325, 106, 60},
    {'B', 0,  11, 131,    325, 60,  60},
    {'B', 11, 1,  846,    325, 106, 60},
    {'B', 47, 3,  NAV_X,  325, 60,  60},
    {'B', 51, 3,  FUNC_X, 325, 60,  60},
    {'B', 54, 1,  1509,   325, 60,  125},
    {'A', 5,  1,  261,    390, 515, 60},
    {'A', 47, 3,  NAV_X,  390, 60,  60},
    {'A', 51, 1,  FUNC_X, 390, 125, 60},
    {'A', 53, 1,  1444,   390, 60,  60},
};

static const GlyphRow s_glyphs[] =
{
    {'C', 48, RT_GLYPH_UP},          {'A', 48, RT_GLYPH_DOWN},
    {'B', 47, RT_GLYPH_LEFT},        {'B', 49, RT_GLYPH_RIGHT},
    {'C', 47, RT_GLYPH_DOUBLE_LEFT}, {'C', 49, RT_GLYPH_DOUBLE_RIGHT},
    {'A', 47, RT_GLYPH_TAB_LEFT},    {'A', 49, RT_GLYPH_TAB_RIGHT},
    {'C', 13, RT_GLYPH_RETURN},      {'E', 13, RT_GLYPH_NEW_PARAGRAPH},
};
// clang-format on

static int find_key(char row, int column)
{
    for (int i = 0; i < rt_keys_count(); i++)
    {
        const RtKeyInfo *info = rt_keys_info(i);
        if ((info->row == row) && (info->column == column))
        {
            return i;
        }
    }
    return RT_KEYS_E_UNKNOWN;
}

static RtKeyGlyph find_glyph(char row, int column)
{
    for (size_t i = 0; i < ROWS(s_glyphs); i++)
    {
        if ((s_glyphs[i].row == row) && (s_glyphs[i].column == column))
        {
            return s_glyphs[i].glyph;
        }
    }
    return RT_GLYPH_NONE;
}

int rt_vkeyboard_count(void)
{
    int count = 0;
    for (size_t i = 0; i < ROWS(s_runs); i++)
    {
        count += s_runs[i].count;
    }
    return count;
}

int rt_vkeyboard_key(int index, RtVKey *vkey)
{
    if ((index < 0) || (vkey == NULL))
    {
        return RT_KEYS_E_ARGUMENT;
    }
    for (size_t i = 0; i < ROWS(s_runs); i++)
    {
        const Run *run = &s_runs[i];
        if (index < run->count)
        {
            const int column = run->first + index;
            vkey->key = find_key(run->row, column);
            vkey->x = run->x + (index * STEP);
            vkey->y = run->y;
            vkey->width = run->width;
            vkey->height = run->height;
            vkey->glyph = find_glyph(run->row, column);
            return 1;
        }
        index -= run->count;
    }
    return RT_KEYS_E_ARGUMENT;
}

void rt_vkeyboard_size(int *width, int *height)
{
    RtVKey vkey;
    int right = 0;
    int bottom = 0;
    for (int i = 0; rt_vkeyboard_key(i, &vkey) > 0; i++)
    {
        right = ((vkey.x + vkey.width) > right) ? vkey.x + vkey.width : right;
        bottom = ((vkey.y + vkey.height) > bottom) ? vkey.y + vkey.height : bottom;
    }
    if (width != NULL)
    {
        *width = right + 10;
    }
    if (height != NULL)
    {
        *height = bottom + 10;
    }
}

int rt_vkeyboard_at(int x, int y)
{
    RtVKey vkey;
    for (int i = 0; rt_vkeyboard_key(i, &vkey) > 0; i++)
    {
        if ((x >= vkey.x) && (x < (vkey.x + vkey.width)) && (y >= vkey.y) &&
            (y < (vkey.y + vkey.height)))
        {
            return i;
        }
    }
    return RT_KEYS_E_UNKNOWN;
}

int rt_vkeyboard_lamp(int lamp, int *x, int *y, const char **label)
{
    static const char *const k_labels[RT_LAMPS] = {"EXP", "APP", "BUSY", "MSG"};

    if ((lamp < 0) || (lamp >= RT_LAMPS) || (x == NULL) || (y == NULL) || (label == NULL))
    {
        return RT_KEYS_E_ARGUMENT;
    }
    *x = LAMP_X + (lamp * LAMP_STEP);
    *y = LAMP_Y;
    *label = k_labels[lamp];
    return 1;
}

unsigned rt_vkeyboard_mods(const RtVKeyboard *keyboard)
{
    if (keyboard == NULL)
    {
        return 0u;
    }
    return (keyboard->shift ? (unsigned)RT_MOD_SHIFT : 0u) |
           (keyboard->ctrl ? (unsigned)RT_MOD_CTRL : 0u) |
           (keyboard->caps ? (unsigned)RT_MOD_CAPS : 0u) |
           (keyboard->lock ? (unsigned)RT_MOD_LOCK : 0u);
}

/* The state that SHIFT, CTRL, CAPS or LOCK changes; NULL for other keys. */
static bool *state_of(RtVKeyboard *keyboard, int key)
{
    switch (rt_keys_local(key, 0u))
    {
    case RT_LOCAL_SHIFT:
        return &keyboard->shift;
    case RT_LOCAL_CTRL:
        return &keyboard->ctrl;
    case RT_LOCAL_CAPS:
        return &keyboard->caps;
    case RT_LOCAL_LOCK:
        return &keyboard->lock;
    default:
        return NULL;
    }
}

RtKeyPress rt_vkeyboard_press(RtVKeyboard *keyboard, int index, unsigned mods, uint8_t *out,
                              size_t cap)
{
    RtKeyPress press = {.bytes = RT_KEYS_E_ARGUMENT, .key = RT_KEYS_E_UNKNOWN, .mods = mods};
    RtVKey vkey;

    if ((keyboard == NULL) || (out == NULL) || (rt_vkeyboard_key(index, &vkey) < 0))
    {
        return press;
    }
    press.key = vkey.key;
    press.mods = mods | rt_vkeyboard_mods(keyboard);
    bool *state = state_of(keyboard, vkey.key);
    if (state != NULL)
    {
        *state = !*state;
        press.bytes = RT_KEYS_E_LOCAL;
        press.local = rt_keys_local(vkey.key, 0u);
        return press;
    }
    /* The codes of the terminal's Extended Control Mode, as the real 2200/9 S sends them (not
       VirtualKeyboardPanel.axaml.cs of the C# emulator, which gives the extended codes in both
       modes; Ronny, 6 December 2026). */
    const RtKeyModes modes = {.extended = keyboard->extended, .language = keyboard->language};

    keyboard->shift = false;
    keyboard->ctrl = false;
    press.bytes = rt_keys_tdv_press(vkey.key, press.mods, &modes, out, cap);
    if (press.bytes == RT_KEYS_E_LOCAL)
    {
        press.local = rt_keys_local(vkey.key, press.mods); /* CTRL and CLEAR is CLEAR */
    }
    if (press.bytes == RT_KEYS_E_PUSH)
    {
        press.push = rt_keys_push_number(vkey.key, press.mods);
    }
    return press;
}

bool rt_vkeyboard_has_lamp(int index)
{
    RtVKey vkey;
    return (rt_vkeyboard_key(index, &vkey) > 0) &&
           ((rt_keys_info(vkey.key)->flags & RT_KEY_LOCK) != 0u);
}

bool rt_vkeyboard_is_on(const RtVKeyboard *keyboard, int index)
{
    RtVKey vkey;
    if ((keyboard == NULL) || (rt_vkeyboard_key(index, &vkey) < 0))
    {
        return false;
    }
    if ((keyboard->held == (index + 1)) ||
        ((index < RT_VK_KEYS_MAX) &&
         ((keyboard->lit[index / 32] & (1u << (unsigned)(index % 32))) != 0u)))
    {
        return true;
    }
    switch (rt_keys_local(vkey.key, 0u))
    {
    case RT_LOCAL_SHIFT:
        return keyboard->shift;
    case RT_LOCAL_CTRL:
        return keyboard->ctrl;
    case RT_LOCAL_CAPS:
        return keyboard->caps;
    case RT_LOCAL_LOCK:
        return keyboard->lock;
    default:
        return false;
    }
}

/* The index of the drawn key of a TDV key; -1 when it is not drawn. */
static int index_of_key(int key)
{
    RtVKey vkey;

    for (int i = 0; rt_vkeyboard_key(i, &vkey) > 0; i++)
    {
        if (vkey.key == key)
        {
            return i;
        }
    }
    return -1;
}

/* The first drawn key whose PC key is host (MirrorKeyEvent stops at the first match). */
static int index_of_host(int host)
{
    RtVKey vkey;

    for (int i = 0; rt_vkeyboard_key(i, &vkey) > 0; i++)
    {
        const RtKeyInfo *info = rt_keys_info(vkey.key);

        if ((info != NULL) && (info->host != 0u) && ((int)info->host == host))
        {
            return i;
        }
    }
    return -1;
}

int rt_vkeyboard_mirror(const RtKeymap *map, int host, unsigned mods, int *indices, int cap)
{
    const unsigned held = mods & (RT_MOD_SHIFT | RT_MOD_CTRL | RT_MOD_ALT | RT_MOD_META);
    const bool alt = ((held & RT_MOD_ALT) != 0u);
    int count = 0;

    if ((indices == NULL) || (cap < 2))
    {
        return 0;
    }
    /* The key bindings: ALT and the ALT table, or a plain key the map changed. */
    const int bound = alt ? rt_keymap_alt(map, host, (held & RT_MOD_SHIFT) != 0u)
                          : rt_keymap_plain(map, host, held);
    const int by_binding = (bound >= 0) ? index_of_key(bound) : -1;
    const int by_host = index_of_host(host);

    if (by_binding >= 0)
    {
        indices[count] = by_binding;
        count++;
    }
    if ((by_host >= 0) && (by_host != by_binding))
    {
        indices[count] = by_host;
        count++;
    }
    return count;
}

void rt_vkeyboard_light(RtVKeyboard *keyboard, int index, bool on)
{
    if ((keyboard == NULL) || (index < 0) || (index >= RT_VK_KEYS_MAX))
    {
        return;
    }
    const uint32_t bit = 1u << (unsigned)(index % 32);

    keyboard->lit[index / 32] =
        on ? (keyboard->lit[index / 32] | bit) : (keyboard->lit[index / 32] & ~bit);
}

void rt_vkeyboard_light_none(RtVKeyboard *keyboard)
{
    if (keyboard != NULL)
    {
        memset(keyboard->lit, 0, sizeof keyboard->lit);
    }
}

/* The one character of a label of UTF-8 (at most three bytes, as all labels here); 0 when the
 * label is empty or longer than one character. */
static uint32_t only_char(const char *text)
{
    if ((text == NULL) || (text[0] == '\0'))
    {
        return 0u;
    }
    const uint8_t *at = (const uint8_t *)text;
    const int length = (at[0] < 0x80u) ? 1 : ((at[0] < 0xE0u) ? 2 : 3);
    uint32_t c = (length == 1) ? at[0] : (at[0] & ((length == 2) ? 0x1Fu : 0x0Fu));

    for (int i = 1; i < length; i++)
    {
        if (at[i] == 0u)
        {
            return 0u;
        }
        c = (c << 6u) | (at[i] & 0x3Fu);
    }
    return (at[length] == 0u) ? c : 0u;
}

uint32_t rt_vkeyboard_char(int key, RtLanguage language, bool shift, bool caps)
{
    RtKeyLabel label = {NULL, NULL, NULL};

    if (rt_keys_label(key, language, &label) < 0)
    {
        return 0u;
    }
    const uint32_t upper = only_char(label.primary);
    const uint32_t lower = only_char(label.shifted);

    if (upper == 0u)
    {
        return 0u;
    }
    /* A letter: the capital is the first label, the small letter the second (rt_keys_label;
       the same pair vk_render.c shows as the capital alone). */
    const bool letter = (lower == (upper + 0x20u)) && (((upper >= 'A') && (upper <= 'Z')) ||
                                                       ((upper >= 0xC0u) && (upper <= 0xDEu)));

    if (letter)
    {
        return (shift != caps) ? upper : lower;
    }
    return (shift && (lower != 0u)) ? lower : upper;
}

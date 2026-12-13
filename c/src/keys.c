/*
 * keys.c - looking up keys, labels and error names; 7-bit codes of typed characters.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "keys_internal.h"

#include <string.h>


/* A character and its place in the 7-bit set of the languages, bit n for RtLanguage n. */
typedef struct
{
    uint16_t codepoint;
    uint8_t code;
    uint16_t languages;
} NationalRow;

#define ROWS(table) (sizeof(table) / sizeof((table)[0]))
#define L(language) (1u << RT_LANG_##language)
#define L_NO        (L(NORWEGIAN) | L(DANISH) | L(SDS))
#define L_SV        (L(SWEDISH) | L(FINNISH))
#define L_DE        (L(GERMAN) | L(SWISS))

// clang-format off

/* GetISO646ForLanguage in TDVCharacterSets.cs of the C# emulator, from character to code. */
static const NationalRow s_national[] =
{
    {0x00C4, 0x40, L_NO}, {0x00C6, 0x5B, L_NO}, {0x00D8, 0x5C, L_NO}, {0x00C5, 0x5D, L_NO | L_SV},
    {0x00E4, 0x60, L_NO}, {0x00E6, 0x7B, L_NO}, {0x00F8, 0x7C, L_NO}, {0x00E5, 0x7D, L_NO | L_SV},
    {0x00DC, 0x5E, L_NO | L_SV}, {0x00FC, 0x7E, L_NO | L_SV},
    {0x00C9, 0x40, L(SWEDISH)},  {0x00E9, 0x60, L_SV},
    {0x00C4, 0x5B, L_SV | L_DE}, {0x00D6, 0x5C, L_SV | L_DE},
    {0x00E4, 0x7B, L_SV | L_DE}, {0x00F6, 0x7C, L_SV | L_DE},
    {0x00A7, 0x40, L_DE}, {0x00DC, 0x5D, L_DE}, {0x00FC, 0x7D, L_DE}, {0x00DF, 0x7E, L_DE},
    {0x00A3, 0x23, L(ENGLISH) | L(FRENCH)},
    {0x00E0, 0x40, L(FRENCH)}, {0x00B0, 0x5B, L(FRENCH)}, {0x00E7, 0x5C, L(FRENCH)},
    {0x00A7, 0x5D, L(FRENCH)}, {0x00E9, 0x7B, L(FRENCH)}, {0x00F9, 0x7C, L(FRENCH)},
    {0x00E8, 0x7D, L(FRENCH)}, {0x00A8, 0x7E, L(FRENCH)},
};

static const char *const s_codes[RT_LANG_COUNT] =
{
    "no", "dk", "sv", "de", "us", "fr", "sds", "fao", "en", "ch", "fi", "is"
};
// clang-format on

int rt_keys_put(const char *text, uint8_t *out, size_t cap)
{
    if (text == NULL)
    {
        return RT_KEYS_E_NOTHING;
    }
    const size_t length = strlen(text);
    if (length > cap)
    {
        return RT_KEYS_E_SPACE;
    }
    memcpy(out, text, length);
    return (int)length;
}

RtKeyModes rt_keys_modes(const RtState *state, RtLanguage language)
{
    RtKeyModes modes = {.language = language};

    if (state != NULL)
    {
        modes.extended = state->extended;
        modes.app_cursor = state->app_cursor;
        modes.app_keypad = state->app_keypad;
        modes.new_line = state->new_line;
    }
    return modes;
}

const char *rt_keys_error_name(int error)
{
    switch (error)
    {
    case RT_KEYS_E_ARGUMENT:
        return "bad argument";
    case RT_KEYS_E_UNKNOWN:
        return "no such key";
    case RT_KEYS_E_SPACE:
        return "buffer too small";
    case RT_KEYS_E_NOTHING:
        return "key transmits nothing";
    case RT_KEYS_E_TEXT:
        return "key is text";
    case RT_KEYS_E_LOCAL:
        return "key is local";
    case RT_KEYS_E_PUSH:
        return "key is a PUSH key";
    case RT_KEYS_E_LOCKED:
        return "key is disabled by LOCK";
    case RT_KEYS_E_NO_CODE:
        return "character has no 7-bit code";
    default:
        return (error > 0) ? "no error" : "unknown error";
    }
}

int rt_keys_count(void)
{
    return (int)g_rt_key_def_count;
}

const RtKeyInfo *rt_keys_info(int key)
{
    return ((key >= 0) && (key < rt_keys_count())) ? &g_rt_key_defs[key].info : NULL;
}

int rt_keys_find_grid(const char *grid)
{
    if (grid == NULL)
    {
        return RT_KEYS_E_ARGUMENT;
    }
    for (int i = 0; i < rt_keys_count(); i++)
    {
        if (strcmp(g_rt_key_defs[i].info.grid, grid) == 0)
        {
            return i;
        }
    }
    return RT_KEYS_E_UNKNOWN;
}

static char lower(char c)
{
    return ((c >= 'A') && (c <= 'Z')) ? (char)(c + ('a' - 'A')) : c;
}

bool rt_keys_same_name(const char *a, const char *b)
{
    while ((*a != '\0') && (lower(*a) == lower(*b)))
    {
        a++;
        b++;
    }
    return lower(*a) == lower(*b);
}

bool rt_keys_starts_with(const char *text, const char *start)
{
    while ((*start != '\0') && (lower(*text) == lower(*start)))
    {
        text++;
        start++;
    }
    return *start == '\0';
}

int rt_keys_find_name(const char *name)
{
    if (name == NULL)
    {
        return RT_KEYS_E_ARGUMENT;
    }
    /* The other names come first: "tab" is A49 although the key top of F47 says TAB. */
    for (size_t i = 0; i < g_rt_key_alias_count; i++)
    {
        if (rt_keys_same_name(g_rt_key_aliases[i].name, name))
        {
            return rt_keys_find_grid(g_rt_key_aliases[i].grid);
        }
    }
    for (int i = 0; i < rt_keys_count(); i++)
    {
        if (rt_keys_same_name(g_rt_key_defs[i].info.name, name))
        {
            return i;
        }
    }
    return RT_KEYS_E_UNKNOWN;
}

/* Whether the Windows key presses FUNK: rt_keys_set_windows_key. */
static bool s_windows_key;

void rt_keys_set_windows_key(bool on)
{
    s_windows_key = on;
}

int rt_keys_find_host(int host)
{
    if ((host == RT_HOST_LWIN) && !s_windows_key)
    {
        return RT_KEYS_E_UNKNOWN; /* left to the operating system */
    }
    if (host == RT_HOST_PAD_ENTER)
    {
        return rt_keys_find_grid("B54");
    }
    /* The decided PC map first (keys_pc_map.c); a PC key not in it keeps the key whose
       RtKeyInfo.host it is. */
    for (size_t i = 0; i < g_rt_pc_key_count; i++)
    {
        if (g_rt_pc_keys[i].host == host)
        {
            return rt_keys_find_grid(g_rt_pc_keys[i].grid);
        }
    }
    for (int i = 0; (host > 0) && (i < rt_keys_count()); i++)
    {
        if (g_rt_key_defs[i].info.host == host)
        {
            return i;
        }
    }
    return RT_KEYS_E_UNKNOWN;
}

int rt_keys_find_ctrl(int host)
{
    for (size_t i = 0; i < g_rt_pc_ctrl_key_count; i++)
    {
        if (g_rt_pc_ctrl_keys[i].host == host)
        {
            return rt_keys_find_grid(g_rt_pc_ctrl_keys[i].grid);
        }
    }
    return RT_KEYS_E_UNKNOWN;
}

int rt_keys_find_alt(int host, bool shift)
{
    int push = 0;
    if ((host >= RT_HOST_F1) && (host < (RT_HOST_F1 + 8)))
    {
        push = host - RT_HOST_F1 + 1;
    }
    else if (!shift && (host >= '1') && (host <= '8'))
    {
        push = host - '0';
    }
    if (push != 0)
    {
        const char grid[3] = {'G', (char)('0' + push), '\0'};
        return rt_keys_find_grid(grid);
    }
    for (size_t i = 0; !shift && (i < g_rt_pc_alt_key_count); i++)
    {
        if (g_rt_pc_alt_keys[i].host == host)
        {
            return rt_keys_find_grid(g_rt_pc_alt_keys[i].grid);
        }
    }
    return RT_KEYS_E_UNKNOWN;
}

const char *rt_keys_language_code(RtLanguage language)
{
    return ((unsigned)language < RT_LANG_COUNT) ? s_codes[language] : NULL;
}

int rt_keys_label(int key, RtLanguage language, RtKeyLabel *label)
{
    const RtKeyInfo *info = rt_keys_info(key);
    if ((info == NULL) || (label == NULL) || ((unsigned)language >= RT_LANG_COUNT))
    {
        return RT_KEYS_E_ARGUMENT;
    }
    for (size_t i = 0; i < g_rt_label_row_count; i++)
    {
        const RtLabelRow *row = &g_rt_label_rows[i];
        if (((row->languages & (1u << language)) != 0u) && (strcmp(row->grid, info->grid) == 0))
        {
            *label = row->label;
            return 1;
        }
    }
    return RT_KEYS_E_ARGUMENT;
}

/* 2215 6.2.1: CTRL with space, 40 to 5F and 60 to 7E gives 00 to 1F. -1 for other codes. */
static int control_code(int code)
{
    if (code == 0x20)
    {
        return 0;
    }
    return ((code >= 0x40) && (code <= 0x7E)) ? (code & 0x1F) : -1;
}

RtEncoding rt_keys_encoding(RtModel model)
{
    return (model == RT_MODEL_VT100) ? RT_ENCODING_UTF8 : RT_ENCODING_8BIT;
}

/* The 7-bit code of a character, or -1. */
static int national_code(uint32_t codepoint, RtLanguage language)
{
    if (codepoint < 0x80u)
    {
        return (int)codepoint;
    }
    for (size_t i = 0; i < ROWS(s_national); i++)
    {
        if ((s_national[i].codepoint == codepoint) &&
            ((s_national[i].languages & (1u << language)) != 0u))
        {
            return s_national[i].code;
        }
    }
    return -1;
}

/* EncodeForTransport in TerminalProfile.cs. Returns the length, 1 to 4. */
static size_t encode(uint32_t c, RtEncoding encoding, uint8_t bytes[4])
{
    if ((c < 0xA0u) || ((encoding == RT_ENCODING_8BIT) && (c <= 0xFFu)))
    {
        bytes[0] = (uint8_t)c;
        return 1u;
    }
    if (encoding == RT_ENCODING_8BIT)
    {
        bytes[0] = (uint8_t)'?';
        bytes[1] = (uint8_t)'?';
        return (c > 0xFFFFu) ? 2u : 1u;
    }
    const size_t length = (c < 0x800u) ? 2u : ((c < 0x10000u) ? 3u : 4u);
    static const uint8_t k_lead[5] = {0u, 0u, 0xC0u, 0xE0u, 0xF0u};

    for (size_t i = length - 1u; i > 0u; i--)
    {
        bytes[i] = (uint8_t)(0x80u | (c & 0x3Fu));
        c >>= 6u;
    }
    bytes[0] = (uint8_t)(k_lead[length] | c);
    return length;
}

int rt_keys_char(uint32_t codepoint, unsigned mods, RtLanguage language, RtEncoding encoding,
                 uint8_t *out, size_t cap)
{
    uint8_t bytes[4];
    size_t length = 1u;

    if ((out == NULL) || ((unsigned)language >= RT_LANG_COUNT) || (codepoint > 0x10FFFFu) ||
        ((codepoint >= 0xD800u) && (codepoint <= 0xDFFFu)))
    {
        return RT_KEYS_E_ARGUMENT;
    }
    int code = national_code(codepoint, language);

    if ((mods & RT_MOD_CTRL) != 0u)
    {
        code = control_code(code);
        if (code < 0)
        {
            return RT_KEYS_E_NOTHING;
        }
    }
    if (code >= 0)
    {
        bytes[0] = (uint8_t)code;
    }
    else
    {
        length = encode(codepoint, encoding, bytes);
    }
    if (cap < length)
    {
        return RT_KEYS_E_SPACE;
    }
    memcpy(out, bytes, length);
    return (int)length;
}

/* One UTF-8 character at the start of text; sets its length. A byte that can not start or
 * continue one is U+FFFD, one byte long; so is a character cut off at the end. */
static uint32_t next_utf8(const uint8_t *text, size_t left, size_t *length)
{
    const uint8_t first = text[0];
    const size_t need = (first < 0x80u)   ? 1u
                        : (first < 0xC2u) ? 0u
                        : (first < 0xE0u) ? 2u
                        : (first < 0xF0u) ? 3u
                        : (first < 0xF5u) ? 4u
                                          : 0u;
    *length = 1u;
    if (need == 1u)
    {
        return first; /* ASCII: no lead bits to take off */
    }
    if ((need == 0u) || (need > left))
    {
        return 0xFFFDu;
    }
    uint32_t c = first & (0xFFu >> (need + 1u)); /* 110xxxxx: 5 bits, 1110xxxx: 4, 11110xxx: 3 */
    for (size_t i = 1u; i < need; i++)
    {
        if ((text[i] & 0xC0u) != 0x80u)
        {
            return 0xFFFDu;
        }
        c = (c << 6u) | (text[i] & 0x3Fu);
    }
    *length = need;
    return ((c >= 0xD800u) && (c <= 0xDFFFu)) ? 0xFFFDu : c;
}

size_t rt_keys_text(const char *text, size_t length, RtLanguage language, RtEncoding encoding,
                    uint8_t *out, size_t cap)
{
    size_t done = 0u;
    size_t at = 0u;

    if ((text == NULL) || (out == NULL) || ((unsigned)language >= RT_LANG_COUNT))
    {
        return 0u;
    }
    while (at < length)
    {
        size_t step = 1u;
        const uint32_t c = next_utf8((const uint8_t *)&text[at], length - at, &step);
        const int put = rt_keys_char(c, 0u, language, encoding, &out[done], cap - done);

        if (put == RT_KEYS_E_SPACE)
        {
            break; /* the rest does not fit: none of it is sent cut */
        }
        done += (put > 0) ? (size_t)put : 0u;
        at += step;
    }
    return done;
}

/* The control code of CTRL and a key of the host; -1 for none. */
static int host_control(int host, unsigned mods)
{
    mods &= RT_MOD_SHIFT | RT_MOD_CTRL | RT_MOD_ALT | RT_MOD_META;
    if ((host == '6') && ((mods & RT_MOD_CTRL) != 0u))
    {
        return 0x1E; /* with other modifiers too */
    }
    if (mods != RT_MOD_CTRL)
    {
        return -1;
    }
    if ((host >= 'A') && (host <= 'Z'))
    {
        return host - '@';
    }
    switch (host)
    {
    case RT_HOST_SPACE:
        /* fall through */
    case RT_HOST_BACKSPACE:
        return 0x00;
    case 226:
        return 0x1C;
    case 221:
        return 0x1D;
    default:
        return -1;
    }
}

int rt_keys_host_control(int host, unsigned mods, uint8_t *out, size_t cap)
{
    const int code = host_control(host, mods);

    if (code < 0)
    {
        return RT_KEYS_E_NOTHING;
    }
    if (cap < 1u)
    {
        return RT_KEYS_E_SPACE;
    }
    out[0] = (uint8_t)code;
    return 1;
}

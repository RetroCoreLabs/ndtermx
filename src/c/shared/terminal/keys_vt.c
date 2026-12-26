/*
 * keys_vt.c - bytes of the VT100 keys, with the later VT and xterm codes for the PC keys that a
 * VT100 has not.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "keys_internal.h"

/* What a modifier does to a key's code (xterm, as the C# emulator). */
typedef enum
{
    MOD_IGNORED, /* same code */
    MOD_LETTER,  /* CSI 1 ; m letter */
    MOD_TILDE    /* CSI digit ; m ~ */
} ModForm;

typedef struct
{
    uint8_t host;
    ModForm form;
    char mark;        /* MOD_LETTER: the letter; MOD_TILDE: the digit */
    const char *code; /* without modifiers */
} VtRow;

// clang-format off
static const VtRow s_vt[] =
{
    {RT_HOST_RETURN,    MOD_IGNORED, 0,   "\r"},
    {RT_HOST_BACKSPACE, MOD_IGNORED, 0,   "\b"},
    {RT_HOST_TAB,       MOD_IGNORED, 0,   "\t"},
    {RT_HOST_ESCAPE,    MOD_IGNORED, 0,   "\033"},
    {RT_HOST_UP,        MOD_LETTER,  'A', "\033[A"},
    {RT_HOST_DOWN,      MOD_LETTER,  'B', "\033[B"},
    {RT_HOST_RIGHT,     MOD_LETTER,  'C', "\033[C"},
    {RT_HOST_LEFT,      MOD_LETTER,  'D', "\033[D"},
    {RT_HOST_HOME,      MOD_LETTER,  'H', "\033[H"},
    {RT_HOST_END,       MOD_LETTER,  'F', "\033[F"},
    {RT_HOST_PAGEUP,    MOD_TILDE,   '5', "\033[5~"},
    {RT_HOST_PAGEDOWN,  MOD_TILDE,   '6', "\033[6~"},
    {RT_HOST_INSERT,    MOD_TILDE,   '2', "\033[2~"},
    {RT_HOST_DELETE,    MOD_TILDE,   '3', "\033[3~"},
    {RT_HOST_F1,        MOD_IGNORED, 0,   "\033OP"}, /* PF1 to PF4, VT420 table 3-4 */
    {RT_HOST_F1 + 1,    MOD_IGNORED, 0,   "\033OQ"},
    {RT_HOST_F1 + 2,    MOD_IGNORED, 0,   "\033OR"},
    {RT_HOST_F1 + 3,    MOD_IGNORED, 0,   "\033OS"},
    {RT_HOST_F1 + 4,    MOD_IGNORED, 0,   "\033[15~"},
    {RT_HOST_F1 + 5,    MOD_IGNORED, 0,   "\033[17~"},
    {RT_HOST_F1 + 6,    MOD_IGNORED, 0,   "\033[18~"},
    {RT_HOST_F1 + 7,    MOD_IGNORED, 0,   "\033[19~"},
    {RT_HOST_F1 + 8,    MOD_IGNORED, 0,   "\033[20~"},
    {RT_HOST_F1 + 9,    MOD_IGNORED, 0,   "\033[21~"},
    {RT_HOST_F1 + 10,   MOD_IGNORED, 0,   "\033[23~"},
    {RT_HOST_F1 + 11,   MOD_IGNORED, 0,   "\033[24~"},
    {RT_HOST_F1 + 12,   MOD_IGNORED, 0,   "\033[25~"}, /* VT420 table 3-6 */
    {RT_HOST_F1 + 13,   MOD_IGNORED, 0,   "\033[26~"},
    {RT_HOST_F1 + 14,   MOD_IGNORED, 0,   "\033[28~"},
    {RT_HOST_F1 + 15,   MOD_IGNORED, 0,   "\033[29~"},
    {RT_HOST_F1 + 16,   MOD_IGNORED, 0,   "\033[31~"},
    {RT_HOST_F1 + 17,   MOD_IGNORED, 0,   "\033[32~"},
    {RT_HOST_F1 + 18,   MOD_IGNORED, 0,   "\033[33~"},
    {RT_HOST_F1 + 19,   MOD_IGNORED, 0,   "\033[34~"},
};
// clang-format on

/* Last character of a keypad key under DECKPAM (VT420 tables 3-4 and 3-5); 0 for other keys. */
static char keypad_mark(int host)
{
    if ((host >= RT_HOST_PAD_0) && (host <= (RT_HOST_PAD_0 + 9)))
    {
        return (char)('p' + (host - RT_HOST_PAD_0));
    }
    switch (host)
    {
    case RT_HOST_PAD_MULTIPLY:
        return 'j';
    case RT_HOST_PAD_PLUS:
        return 'k';
    case RT_HOST_PAD_DIVIDE:
        return 'o';
    case RT_HOST_PAD_COMMA:
        return 'l';
    case RT_HOST_PAD_MINUS:
        return 'm';
    case RT_HOST_PAD_PERIOD:
        return 'n';
    case RT_HOST_PAD_ENTER:
        return 'M';
    default:
        return 0;
    }
}

/* xterm modifier number: 1 + SHIFT + 2 ALT + 4 CTRL; 0 without any of them. */
static unsigned modifier_number(unsigned mods)
{
    const unsigned number = (((mods & RT_MOD_SHIFT) != 0u) ? 1u : 0u) +
                            (((mods & RT_MOD_ALT) != 0u) ? 2u : 0u) +
                            (((mods & RT_MOD_CTRL) != 0u) ? 4u : 0u);
    return (number == 0u) ? 0u : number + 1u;
}

static bool is_text(int host)
{
    return (host == RT_HOST_SPACE) || ((host >= '0') && (host <= '9')) ||
           ((host >= 'A') && (host <= 'Z')) || ((host >= 186) && (host <= 226));
}

static int row_code(const VtRow *row, unsigned mods, const RtKeyModes *modes, uint8_t *out,
                    size_t cap)
{
    const unsigned number = modifier_number(mods);
    const char digit = (char)('0' + number);

    if ((row->form == MOD_LETTER) && (number != 0u))
    {
        const char text[] = {'\033', '[', '1', ';', digit, row->mark, '\0'};
        return rt_keys_put(text, out, cap);
    }
    if ((row->form == MOD_TILDE) && (number != 0u))
    {
        const char text[] = {'\033', '[', row->mark, ';', digit, '~', '\0'};
        return rt_keys_put(text, out, cap);
    }
    if (modes->app_cursor && (row->host >= RT_HOST_LEFT) && (row->host <= RT_HOST_DOWN))
    {
        const char text[] = {'\033', 'O', row->mark, '\0'};
        return rt_keys_put(text, out, cap);
    }
    return rt_keys_put(row->code, out, cap);
}

int rt_keys_vt100_host(int host, unsigned mods, const RtKeyModes *modes, uint8_t *out, size_t cap)
{
    if ((modes == NULL) || (out == NULL))
    {
        return RT_KEYS_E_ARGUMENT;
    }
    const char mark = keypad_mark(host);
    if ((mark != 0) && modes->app_keypad && (modifier_number(mods) == 0u))
    {
        const char text[] = {'\033', 'O', mark, '\0'};
        return rt_keys_put(text, out, cap);
    }
    if ((host == RT_HOST_PAD_ENTER) && (modifier_number(mods) == 0u))
    {
        host = RT_HOST_RETURN; /* VT420 table 3-4: as Return in Numeric mode */
    }
    const int control = rt_keys_host_control(host, mods, out, cap);

    if (control != RT_KEYS_E_NOTHING)
    {
        return control;
    }
    for (size_t i = 0; i < (sizeof s_vt / sizeof s_vt[0]); i++)
    {
        if (s_vt[i].host == host)
        {
            return row_code(&s_vt[i], mods, modes, out, cap);
        }
    }
    return ((mark != 0) || is_text(host)) ? RT_KEYS_E_TEXT : RT_KEYS_E_UNKNOWN;
}

/*
 * keys_tdv.c - bytes of the TDV 2200 keys.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "keys_internal.h"

#include <string.h>

/* Keys with a local effect when CTRL is held, 2200/9 8. */
typedef struct
{
    const char *grid;
    RtKeyLocal local;
} LocalRow;

// clang-format off
static const LocalRow s_ctrl_local[] =
{
    {"G51", RT_LOCAL_STOP_PRINT}, {"G52", RT_LOCAL_START_PRINT}, {"G53", RT_LOCAL_MENU},
    {"G54", RT_LOCAL_BREAK},      {"F54", RT_LOCAL_CLEAR},
};
// clang-format on

RtKeyLocal rt_keys_local(int key, unsigned mods)
{
    const RtKeyInfo *info = rt_keys_info(key);
    if (info == NULL)
    {
        return RT_LOCAL_NONE;
    }
    if ((info->flags & RT_KEY_MODIFIER) != 0u)
    {
        return (info->row == 'D') ? RT_LOCAL_CTRL : RT_LOCAL_SHIFT;
    }
    if ((info->flags & RT_KEY_LOCK) != 0u)
    {
        return (info->row == 'E') ? RT_LOCAL_CAPS : RT_LOCAL_LOCK;
    }
    if (strcmp(info->grid, "G14") == 0)
    {
        return RT_LOCAL_ONLINE;
    }
    if ((mods & RT_MOD_CTRL) == 0u)
    {
        return RT_LOCAL_NONE;
    }
    for (size_t i = 0; i < (sizeof s_ctrl_local / sizeof s_ctrl_local[0]); i++)
    {
        if (strcmp(info->grid, s_ctrl_local[i].grid) == 0)
        {
            return s_ctrl_local[i].local;
        }
    }
    return RT_LOCAL_NONE;
}

int rt_keys_push_number(int key, unsigned mods)
{
    const RtKeyInfo *info = rt_keys_info(key);
    if ((info == NULL) || ((info->flags & RT_KEY_PUSH) == 0u))
    {
        return RT_KEYS_E_UNKNOWN;
    }
    return info->column + (((mods & RT_MOD_SHIFT) != 0u) ? 8 : 0);
}

/* The code of a function key; NULL when it has none. */
static const char *function_code(const RtKeyDef *def, unsigned mods, const RtKeyModes *modes)
{
    const bool ctrl = (mods & RT_MOD_CTRL) != 0u;
    const bool fixed = (def->info.flags & RT_KEY_FIXED) != 0u;

    /* The application keypad sends the same code with or without SHIFT. Not in the spec (it
       measured states A and B only); kept as it was. With CTRL the pad keys send nothing
       (rt_keys_tdv_code), all but D54, which keeps this code because it was not measured. */
    if (modes->extended && modes->app_keypad && (def->pad_function != NULL))
    {
        return def->pad_function;
    }
    /* CTRL with a key that is not FIXED: its CTRL code in the extended mode (F2, F3), else
       nothing, with SHIFT or not. Measured, src/shared/spec/tdv2200/keys.json: F1 to F8, FUNK,
       SKRIV, HJELP and SLUTT send nothing with CTRL in state A, and in state B all but F2 and
       F3. */
    if (ctrl && !fixed)
    {
        return modes->extended ? def->ext_ctrl : NULL;
    }
    if (!modes->extended)
    {
        return ((def->simple != NULL) || !fixed) ? def->simple : def->ext_normal;
    }
    if (fixed)
    {
        return def->ext_normal;
    }
    if (((mods & RT_MOD_SHIFT) != 0u) && (def->ext_shift != NULL))
    {
        return def->ext_shift;
    }
    return def->ext_normal;
}

int rt_keys_tdv_code(int key, unsigned mods, const RtKeyModes *modes, uint8_t *out, size_t cap)
{
    if ((modes == NULL) || (out == NULL))
    {
        return RT_KEYS_E_ARGUMENT;
    }
    if (rt_keys_info(key) == NULL)
    {
        return RT_KEYS_E_UNKNOWN;
    }
    const RtKeyDef *def = &g_rt_key_defs[key];
    const unsigned flags = def->info.flags;
    const bool pad_function = modes->extended && modes->app_keypad && (def->pad_function != NULL);

    if (rt_keys_local(key, 0u) != RT_LOCAL_NONE)
    {
        return RT_KEYS_E_LOCAL;
    }
    /* CTRL and CLEAR (keyboard byte FB) sends nothing to the host and puts the lamps out by the
       Clear Lamps set-up: measured on the 9 S firmware on 23 December 2026 (RetroTerm
       repository, docs/spec/TDV1200/ROM/measured-open-cases-2026-12-23.txt, case 5). The other
       keys of s_ctrl_local (G51 to G54) also send nothing with CTRL (keys.json), but whether the
       9 S does anything with them itself was not measured, so they stay RT_KEYS_E_NOTHING. */
    if (rt_keys_local(key, mods & (unsigned)RT_MOD_CTRL) == RT_LOCAL_CLEAR)
    {
        return RT_KEYS_E_LOCAL;
    }
    /* CTRL with a key of the numeric pad sends nothing in Function mode, as it does in Numeric
       mode: measured 24 December 2026 on the 9 S firmware in RetroCore (RetroCore repository,
       Nuget/RetroCore.Machines.TDV2200/tests/Tdv2200NumberPadCtrlTests.cs: 0 to 9, the decimal
       point, minus and ENTER; CTRL with A sends 01 in the same rig). The pad's own space key D54
       has no PC key in that rig and was not pressed, so it keeps what it did before. */
    if (((mods & RT_MOD_CTRL) != 0u) && pad_function && (strcmp(def->info.grid, "D54") != 0))
    {
        return RT_KEYS_E_NOTHING;
    }
    if (((flags & RT_KEY_TYPEWRITER) != 0u) || (((flags & RT_KEY_PAD) != 0u) && !pad_function))
    {
        return RT_KEYS_E_TEXT;
    }
    /* E13 counts as a typewriter key here, TDV2200KeyVisualRegistry.cs. */
    if (((mods & RT_MOD_LOCK) != 0u) && (def->info.color != RT_KEY_WHITE) &&
        ((flags & (RT_KEY_FIXED | RT_KEY_PUSH)) == 0u) && (strcmp(def->info.grid, "E13") != 0))
    {
        return RT_KEYS_E_LOCKED;
    }
    if ((flags & RT_KEY_PUSH) != 0u)
    {
        return RT_KEYS_E_PUSH;
    }
    /* A50: bit 0 of its ROM flags is clear, "Use key with Normal" (Keyboard Layout-Definitions
       965313 -0-.txt, lines 11-22): nothing without SHIFT or LOCK. */
    if (((flags & RT_KEY_SHIFT_ONLY) != 0u) && ((mods & (RT_MOD_SHIFT | RT_MOD_LOCK)) == 0u))
    {
        return RT_KEYS_E_NOTHING;
    }
    /* The keypad's ENTER and ESC have no Ctrl code in the keyboard ROM: the keyboard sends
       nothing (src/shared/spec/tdv2200/keys.json B54 and G0, ctrl, hostBytes null). RETURN, LF,
       DEL, HOME and the arrows do have one, and send their plain code with Ctrl too. */
    if (((mods & RT_MOD_CTRL) != 0u) &&
        ((strcmp(def->info.grid, "B54") == 0) || (strcmp(def->info.grid, "G0") == 0)))
    {
        return RT_KEYS_E_NOTHING;
    }
    return rt_keys_put(function_code(def, mods, modes), out, cap);
}

/* The one character of a label; 0 when the label is not exactly one character. Labels that stand
 * for a typed character are ASCII or two byte UTF-8. */
static uint32_t label_char(const char *text)
{
    if ((text == NULL) || (text[0] == '\0'))
    {
        return 0u;
    }
    const uint8_t first = (uint8_t)text[0];
    if (first < 0x80u)
    {
        return (text[1] == '\0') ? first : 0u;
    }
    if (((first & 0xE0u) == 0xC0u) && (text[1] != '\0') && (text[2] == '\0'))
    {
        return ((uint32_t)(first & 0x1Fu) << 6u) | ((uint8_t)text[1] & 0x3Fu);
    }
    return 0u;
}

static bool is_capital(uint32_t c)
{
    return ((c >= 'A') && (c <= 'Z')) || ((c >= 0xC0u) && (c <= 0xDEu) && (c != 0xD7u));
}

static bool is_small(uint32_t c)
{
    return ((c >= 'a') && (c <= 'z')) || ((c >= 0xE0u) && (c <= 0xFEu) && (c != 0xF7u));
}

/* The character a typewriter key or a key of the numeric pad gives; 0 for none. */
static uint32_t typed_char(int key, unsigned mods, RtLanguage language)
{
    const bool is_pad = (g_rt_key_defs[key].info.flags & RT_KEY_PAD) != 0u;
    /* LOCK is a shift lock for the typewriter keys: in the 4580 keyboard ROM 965313 the LOCK
       table (700h, as src/shared/spec/tdv2200/keys.json "rom" gives it) holds the same code as the
       shifted one for every key that has both (78 keys; the 45 that differ are function keys, which
       rt_keys_tdv_code handles). */
    const bool shift = (mods & (RT_MOD_SHIFT | RT_MOD_LOCK)) != 0u;
    const bool capital = shift != ((mods & RT_MOD_CAPS) != 0u);
    const char *text = g_rt_key_defs[key].text;
    RtKeyLabel label;

    if (rt_keys_label(key, language, &label) < 0)
    {
        return 0u;
    }
    if ((text != NULL) || is_pad)
    {
        return label_char((text != NULL) ? text : label.primary);
    }
    const bool use_shifted = shift && (label.shifted != NULL) && (label.shifted[0] != '\0');
    uint32_t typed = label_char(use_shifted ? label.shifted : label.primary);

    if (capital && is_small(typed))
    {
        typed -= 0x20u;
    }
    else if (!capital && is_capital(typed))
    {
        typed += 0x20u;
    }
    return typed;
}

/* The one byte a character is sent as by a TDV (its national 7-bit code where it has one); -1 for
   none or more than one byte. */
static int sent_byte(uint32_t typed, RtLanguage language)
{
    uint8_t byte[4];

    return ((typed != 0u) &&
            (rt_keys_char(typed, 0u, language, RT_ENCODING_8BIT, byte, sizeof byte) == 1))
               ? byte[0]
               : -1;
}

/* CTRL with a typewriter key. Measured on the TDV 2200/9 S (src/shared/spec/tdv2200/keys.json, the
 * firmware cases of every typewriter key in states A and B; the ROM's control table is not what
 * reaches the host):
 *  - SHIFT, LOCK and CAPS change nothing: CTRL+SHIFT sends what CTRL sends, on every key;
 *  - a key of the numeric pad sends nothing (the keyboard sends nothing for it);
 *  - the space bar sends 20;
 *  - else the code of the plain character, or of the shifted one when the plain code is below
 *    40h, ANDed with 1Fh; 00 when that code is still below 40h. So A gives 01, AE (5B) 1B, ^ 1E,
 *    @ 00, - 1F (shifted _ 5F), and the digits , . ' + < give 00.
 * The rule is read off the measured values, not from a manual; it gives all of them. A character
 * above 7Fh (a letter of another language) sends nothing, as before. */
static int control_press(int key, RtLanguage language, uint8_t *out, size_t cap)
{
    if ((g_rt_key_defs[key].info.flags & RT_KEY_PAD) != 0u)
    {
        return RT_KEYS_E_NOTHING; /* keys.json: CTRL with a key of the numeric pad, nothing */
    }
    int code = sent_byte(typed_char(key, 0u, language), language);

    if (g_rt_key_defs[key].info.host == RT_HOST_SPACE)
    {
        code = 0x20;
    }
    else
    {
        if ((code >= 0) && (code < 0x40))
        {
            code = sent_byte(typed_char(key, RT_MOD_SHIFT, language), language);
        }
        if ((code < 0) || (code > 0x7F))
        {
            return RT_KEYS_E_NOTHING;
        }
        code = (code >= 0x40) ? (code & 0x1F) : 0x00;
    }
    if (cap < 1u)
    {
        return RT_KEYS_E_SPACE;
    }
    out[0] = (uint8_t)code;
    return 1;
}

int rt_keys_tdv_press(int key, unsigned mods, const RtKeyModes *modes, uint8_t *out, size_t cap)
{
    const int length = rt_keys_tdv_code(key, mods, modes, out, cap);

    if (length != RT_KEYS_E_TEXT) /* also RT_KEYS_E_ARGUMENT for modes or out NULL */
    {
        return length;
    }
    if ((unsigned)modes->language >= RT_LANG_COUNT)
    {
        return RT_KEYS_E_ARGUMENT;
    }
    const uint32_t typed = typed_char(key, mods, modes->language);

    if (typed == 0u)
    {
        return RT_KEYS_E_NO_CODE;
    }
    if ((mods & RT_MOD_CTRL) != 0u)
    {
        return control_press(key, modes->language, out, cap);
    }
    return rt_keys_char(typed, 0u, modes->language, RT_ENCODING_8BIT, out, cap);
}

/* ALT, or ALT and SHIFT, with a key of the host; the key is unknown when they select none. */
static RtKeyPress alt_press(int host, unsigned mods, const RtKeyModes *modes, uint8_t *out,
                            size_t cap)
{
    const unsigned held = mods & (RT_MOD_SHIFT | RT_MOD_CTRL | RT_MOD_ALT | RT_MOD_META);
    RtKeyPress press = {.bytes = RT_KEYS_E_UNKNOWN, .key = RT_KEYS_E_UNKNOWN, .mods = mods};
    RtKeyModes extended = *modes;

    if ((held != RT_MOD_ALT) && (held != (RT_MOD_ALT | RT_MOD_SHIFT)))
    {
        return press;
    }
    press.key = rt_keys_find_alt(host, (mods & RT_MOD_SHIFT) != 0u);
    if (press.key < 0)
    {
        press.key = RT_KEYS_E_UNKNOWN;
        return press;
    }
    extended.extended = true;
    extended.app_keypad = false;
    press.bytes = rt_keys_tdv_code(press.key, mods, &extended, out, cap);
    if (press.bytes == RT_KEYS_E_PUSH)
    {
        press.push = rt_keys_push_number(press.key, mods);
    }
    return press;
}

RtKeyPress rt_keys_tdv_host(int host, unsigned mods, const RtKeyModes *modes, uint8_t *out,
                            size_t cap)
{
    unsigned held = mods & (RT_MOD_SHIFT | RT_MOD_CTRL | RT_MOD_ALT | RT_MOD_META);
    RtKeyPress press = {.bytes = RT_KEYS_E_ARGUMENT, .key = RT_KEYS_E_UNKNOWN, .mods = mods};

    if ((modes == NULL) || (out == NULL))
    {
        return press;
    }
    press = alt_press(host, mods, modes, out, cap);
    if (press.key >= 0)
    {
        return press;
    }
    if ((held & ~(unsigned)RT_MOD_SHIFT) == RT_MOD_CTRL)
    {
        press.key = rt_keys_find_ctrl(host);
    }
    if (press.key >= 0)
    {
        /* CTRL chose the key and is not pressed on the 4580. */
        mods &= ~(unsigned)RT_MOD_CTRL;
        held &= ~(unsigned)RT_MOD_CTRL;
        press.mods = mods;
    }
    else
    {
        press.bytes = rt_keys_host_control(host, mods, out, cap);
        if (press.bytes != RT_KEYS_E_NOTHING)
        {
            return press;
        }
    }
    if ((press.key < 0) && ((held & RT_MOD_ALT) == 0u))
    {
        press.key = rt_keys_find_host(host);
    }
    if (press.key < 0)
    {
        press.key = RT_KEYS_E_UNKNOWN;
        press.bytes = RT_KEYS_E_UNKNOWN;
        return press;
    }
    RtKeyModes used = *modes;

    /* The PC pad presses the keys of the 4580 pad (src/shared/spec/tdv2200/pc-keymap.json: NumPad0
       is A51, PC Shift and Ctrl pass through), so in Numeric Pad Function Mode it sends their
       function codes (2200/9 9.2: A51 CSI 68 _), as the screen keyboard does. Until 23 December
       2026 the PC pad typed its digits here, as KeyboardMapper.cs of the C# emulator does; no
       source said so. Function mode only with Extended Control Mode on, as rt_keys_tdv_code. */
    used.app_keypad = modes->app_keypad && modes->extended;
    /* With Extended Control Mode off, the real 2200/9 S (EPROMs U93/U32, keyboard ROM 965313,
       measured 6 December 2026) sends the plain code with Shift held (F47 and A49 09, E13 08,
       G9 0E, G10 02). Ctrl sends nothing for the keys without a Ctrl code in the keyboard ROM
       and the plain code for RETURN, LF, DEL, HOME and the arrows (keys.json; rt_keys_tdv_code
       has both). So neither Shift nor Ctrl picks the extended code; Alt and Meta still do (not
       measured). A key without a plain code sends nothing with the mode off (G13
       ORD, G52 SKRIV, G53 HJELP, G54 SLUTT, F54 F4, measured the same day), so the lack of one
       does not pick the extended code either, as it does in TypeScript; G0 ESC is a fixed key
       and gives 1B in both modes (function_code). */
    const unsigned picks = held & ~((unsigned)RT_MOD_SHIFT | (unsigned)RT_MOD_CTRL);

    used.extended = modes->extended || (picks != 0u);
    press.bytes = rt_keys_tdv_code(press.key, mods, &used, out, cap);
    if (press.bytes == RT_KEYS_E_LOCAL)
    {
        /* Kept with Ctrl too: Ctrl+HJELP is MODE, a function of the terminal itself. The CTRL
           of the 4580 was taken out of mods above when it chose the key; when it is still in,
           it picks the CTRL function (Ctrl+CLEAR is CLEAR). */
        press.local = rt_keys_local(press.key, mods);
    }
    return press;
}

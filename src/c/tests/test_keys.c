/*
 * test_keys.c - the keyboards against the C# emulator, the TypeScript code and the manuals.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The C# emulator decides: TDV2200KeyRegistry.cs, KeyboardMapper.cs, TDVCharacterSets.cs and
 * VirtualKeyboardPanel.axaml.cs. Every answer of the TypeScript code is compared too. Where the C#
 * emulator answers differently, its exact answer is written here; nothing is skipped.
 */
#include "keys_expected.h"
#include "keys_places.h"
#include "retroterm/rt_keymap.h"
#include "retroterm/rt_vkeyboard.h"

#include <stdio.h>
#include <string.h>

#define ROWS(table) ((int)(sizeof(table) / sizeof((table)[0])))

/*
 * Every answer of the C library is compared with the TypeScript one, and any difference fails
 * by name (key, modifiers, modes, C bytes, TypeScript bytes). There is no count of tolerated
 * differences (Ronny, 23 December 2026: a gate that tolerates a number of failures is not
 * allowed). With CTRL the answers are not compared: they belong to
 * src/shared/spec/tdv2200/keys.json and test_tdv_spec.c (want_spec_control).
 *
 * The differences that were counted until 23 December 2026, and where each went:
 *   - the PC pad in Numeric Pad Function Mode (96): the C library typed the digits, as
 *     KeyboardMapper.cs; it now sends the function codes of the 4580 pad keys the PC pad
 *     presses (pc-keymap.json, 2200/9 9.2), as TypeScript did;
 *   - SHIFT with Extended Control Mode off, and keys without a plain code (32): TypeScript sent
 *     the extended code; it now sends the plain code or nothing, as measured (keys.json);
 *   - G9 MERK 0E, F53 F3 1B, E53 F7 3D with the mode off (12): TypeScript had none, 18 and 30;
 *     now as measured (keys.json);
 *   - D54 on the screen keyboard (48): TypeScript sent its legend; now 20 (keys.json);
 *   - a character without a 7-bit code (28): the same character on both sides; TypeScript
 *     hands the host a character, the C library its byte on the 8-bit TDV line. Compared as
 *     that byte (same_press).
 */
#define NO_DIFFERENCES 0

static int g_checks;
static int g_failures;

/* What a call is expected to give: bytes in hex, or an error when code is NULL. */
typedef struct
{
    const char *code;
    int error;
} Want;

static Want want_code(const char *code)
{
    const Want want = {code, 0};
    return want;
}

static Want want_error(int error)
{
    const Want want = {NULL, error};
    return want;
}

/*
 * CTRL belongs to src/shared/spec/tdv2200/keys.json. What the TDV 2200 sends with CTRL was measured
 * on the real firmware, and test_tdv_spec.c checks every one of those cases by id. The TypeScript
 * (and C#) answers for CTRL were never measured and are wrong in many places (CTRL+1 sends 00, not
 * 31; CTRL with F1 sends nothing), so with CTRL this test asks only that the library answers with a
 * code or with "nothing", and does not compare that answer with TypeScript.
 */
#define WANT_SPEC_CONTROL 1

static Want want_spec_control(void)
{
    const Want want = {NULL, WANT_SPEC_CONTROL};
    return want;
}

/* CTRL and CLEAR: nothing to the host, the terminal's own CLEAR (RT_KEYS_E_LOCAL). Measured on
   the 9 S firmware on 23 December 2026 (RetroTerm repository,
   docs/spec/TDV1200/ROM/measured-open-cases-2026-12-23.txt, case 5). Counted as a CTRL answer:
   not compared with TypeScript. */
#define WANT_CTRL_CLEAR 2

static Want want_ctrl_clear(void)
{
    const Want want = {NULL, WANT_CTRL_CLEAR};
    return want;
}

/* One answer that is not the same as the TypeScript one: it fails by name. */
static void report_difference(const char *what, const char *detail, int a, int b,
                              const char *c_text, int length, const char *ts)
{
    printf("DIFFERS %s %s (%d, %d): C %s (%d), TypeScript %s\n", what, detail, a, b, c_text,
           length, (ts != NULL) ? ts : "nothing");
}

static void check(bool ok, const char *what, const char *detail, int a, int b)
{
    g_checks++;
    if (!ok)
    {
        g_failures++;
        printf("FAIL %s %s (%d, %d)\n", what, detail, a, b);
    }
}

static void to_hex(const uint8_t *data, int length, char *text)
{
    text[0] = '\0';
    for (int i = 0; i < length; i++)
    {
        (void)snprintf(text + ((size_t)i * 2u), 3u, "%02x", data[i]); /* text holds 2 * 8 + 1 */
    }
}

/* Check one answer and tell if it is the same as the TypeScript one. */
static bool check_answer(int length, const uint8_t *out, Want want, const char *ts,
                         const char *what, const char *detail, int a, int b)
{
    char text[(2 * RT_KEYS_MAX) + 1];
    const bool is_code = (length > 0) && (length <= RT_KEYS_MAX);

    to_hex(out, is_code ? length : 0, text);
    if ((want.code == NULL) && (want.error == WANT_SPEC_CONTROL))
    {
        check(is_code || (length == RT_KEYS_E_NOTHING), what, detail, a, b);
        return true;
    }
    if ((want.code == NULL) && (want.error == WANT_CTRL_CLEAR))
    {
        check(length == RT_KEYS_E_LOCAL, what, detail, a, b);
        return true;
    }
    if (want.code != NULL)
    {
        check(is_code && (strcmp(text, want.code) == 0), what, detail, a, b);
    }
    else
    {
        check(length == want.error, what, detail, a, b);
    }
    return is_code ? ((ts != NULL) && (strcmp(ts, text) == 0)) : ts == NULL;
}

/* check_answer, and an answer that is not the same as the TypeScript one is printed by name. */
static bool compare_answer(int length, const uint8_t *out, Want want, const char *ts,
                           const char *what, const char *detail, int a, int b)
{
    const bool same = check_answer(length, out, want, ts, what, detail, a, b);

    if (!same)
    {
        char text[(2 * RT_KEYS_MAX) + 1];
        const bool is_code = (length > 0) && (length <= RT_KEYS_MAX);

        to_hex(out, is_code ? length : 0, text);
        report_difference(what, detail, a, b, is_code ? text : "-", length, ts);
    }
    return same;
}

static const GridCase *grid_case(const char *grid)
{
    for (int i = 0; i < ROWS(s_grid_cases); i++)
    {
        if (strcmp(s_grid_cases[i].grid, grid) == 0)
        {
            return &s_grid_cases[i];
        }
    }
    return NULL;
}

/* bits: 1 shift, 2 ctrl, 4 pad function, 8 extended. */
static Want want_grid(const GridCase *row, int bits)
{
    /* Extended Control Mode off (state A), without CTRL: measured on the 2200/9 S firmware, not
       as TypeScript (G9 on 6 December 2026; F3 and F7 in src/shared/spec/tdv2200/keys.json). */
    static const struct
    {
        const char *grid;
        const char *code;
    } k_measured[] = {{"G9", "0e"}, {"F53", "1b"}, {"E53", "3d"}};
    const bool white = row->color == 0;

    if (((row->flags & 3) != 0) || (strcmp(row->grid, "G14") == 0))
    {
        return want_error(RT_KEYS_E_LOCAL);
    }
    const bool has_code = (row->codes[8] != NULL) || (row->codes[9] != NULL); /* extended */

    if (((bits & 2) != 0) && (strcmp(row->grid, "F54") == 0))
    {
        return want_ctrl_clear();
    }
    if (((bits & 2) != 0) && has_code && ((row->flags & 4) == 0)) /* not a push key (P1-P8) */
    {
        return want_spec_control();
    }
    /* CTRL with a pad key in Function mode: nothing, measured 24 December 2026 on the 9 S
       firmware in RetroCore (Tdv2200NumberPadCtrlTests; test_pad_ctrl below). The pad keys are the
       ones with a code in Function mode; D54 was not measured. */
    if (((bits & 14) == 14) && (row->codes[bits & ~2] != NULL) && (strcmp(row->grid, "D54") != 0))
    {
        return want_error(RT_KEYS_E_NOTHING);
    }
    for (int i = 0; (i < ROWS(k_measured)) && ((bits & 8) == 0); i++)
    {
        if (strcmp(row->grid, k_measured[i].grid) == 0)
        {
            return want_code(k_measured[i].code);
        }
    }
    if (row->codes[bits] != NULL)
    {
        return want_code(row->codes[bits]);
    }
    if ((row->flags & 4) != 0)
    {
        return want_error(RT_KEYS_E_PUSH);
    }
    return want_error((white && !has_code) ? RT_KEYS_E_TEXT : RT_KEYS_E_NOTHING);
}

static RtKeyModes modes_of(bool extended, bool pad, int language)
{
    const RtKeyModes modes = {
        .extended = extended, .app_keypad = pad, .language = (RtLanguage)language};
    return modes;
}

static void test_grid(void)
{
    int differ = 0;
    uint8_t out[RT_KEYS_MAX];

    check(rt_keys_count() == ROWS(s_grid_cases), "grid", "count", rt_keys_count(), 0);
    for (int i = 0; i < ROWS(s_grid_cases); i++)
    {
        const GridCase *row = &s_grid_cases[i];
        const int key = rt_keys_find_grid(row->grid);
        const RtKeyInfo *info = rt_keys_info(key);
        check(info != NULL, "grid", row->grid, key, 0);
        if (info == NULL)
        {
            continue;
        }
        check(strcmp(info->name, row->name) == 0, "grid name", row->grid, 0, 0);
        check((int)info->color == row->color, "grid color", row->grid, 0, 0);
        check((info->flags & 31) == (row->flags & 31), "grid flags", row->grid, 0, 0);
        check(((info->flags & RT_KEY_SHIFT_ONLY) != 0) == ((row->flags & 64) != 0),
              "grid shift only", row->grid, 0, 0);
        for (int bits = 0; bits < 16; bits++)
        {
            const RtKeyModes modes = modes_of((bits & 8) != 0, (bits & 4) != 0, 0);
            const int length = rt_keys_tdv_code(key, (unsigned)bits & 3u, &modes, out, sizeof out);
            if (!compare_answer(length, out, want_grid(row, bits), row->codes[bits], "grid",
                              row->grid, bits, length))
            {
                differ++;
            }
        }
    }
    printf("grid: %d keys, %d answers differ from TypeScript\n", ROWS(s_grid_cases), differ);
    check(differ == NO_DIFFERENCES, "grid", "answers that differ (listed above)", differ, 0);
}

static const char *alt_target(int vk, bool shift)
{
    for (int i = 0; i < ROWS(s_alt_cases); i++)
    {
        if (s_alt_cases[i].vk == vk)
        {
            return shift ? s_alt_cases[i].shifted : s_alt_cases[i].plain;
        }
    }
    return NULL;
}

/* MapUniversalControl: the control code in hex, or NULL. mods: 1 shift, 2 ctrl, 4 alt, 8 meta. */
static const char *universal_control(int vk, int mods)
{
    static char text[3];

    if ((vk == 54) && ((mods & 2) != 0))
    {
        return "1e";
    }
    if (mods != 2)
    {
        return NULL;
    }
    if ((vk >= 'A') && (vk <= 'Z'))
    {
        (void)snprintf(text, sizeof text, "%02x", vk - '@'); /* two digits */
        return text;
    }
    return ((vk == 32) || (vk == 8)) ? "00" : (vk == 226) ? "1c" : (vk == 221) ? "1d" : NULL;
}

/* The TDV key of a PC key: that of TypeScript, except PC Delete, which is DEL here and STRYK
   there (keys_table.c, Ronny, 6 December 2026). */
static const char *vk_grid(int vk)
{
    return s_vk_grid[vk];
}

/* TDV2200KeyboardMapper.MapKey. */
static Want want_tdv_host(int vk, int mods, int modes)
{
    const bool alt = (mods & 4) != 0;
    const char *grid = alt ? alt_target(vk, (mods & 1) != 0) : vk_grid(vk);

    if ((vk == 9) && ((mods & ~1) == 2))
    {
        /* Ctrl+Tab is F47 without the 4580's Ctrl (tabRule of
           src/shared/spec/tdv2200/pc-keymap.json) */
        return want_grid(grid_case("F47"), (mods & 1) | (((modes & 1) != 0) ? 8 : 0));
    }
    if (((mods == 4) || (mods == 5)) && (grid != NULL))
    {
        return want_grid(grid_case(grid), (mods & 1) | 8);
    }
    if (universal_control(vk, mods) != NULL)
    {
        return want_code(universal_control(vk, mods));
    }
    if (!alt && ((vk == 32) || (vk == 226)))
    {
        return want_error(RT_KEYS_E_TEXT); /* the space bar and B0 */
    }
    if (alt || (grid == NULL))
    {
        return want_error(RT_KEYS_E_UNKNOWN);
    }
    const GridCase *row = grid_case(grid);
    const bool mode_on = (modes & 1) != 0;
    /* Not as TypeScript: with Extended Control Mode off neither Shift (1) nor Ctrl (2) picks the
       extended code; measured on the 2200/9 S firmware (EPROMs U93/U32, keyboard ROM 965313),
       6 December 2026. keys_tdv.c, rt_keys_tdv_host. What Ctrl sends is checked against
       src/shared/spec/tdv2200/keys.json in test_tdv_spec.c. */
    /* nor does the lack of a plain code: those keys send nothing with the mode off */
    const bool picks = mode_on || ((mods & ~3) != 0);
    /* The PC pad presses the keys of the 4580 pad (A51 to D54,
       src/shared/spec/tdv2200/pc-keymap.json, PC Shift and Ctrl pass through), so in Numeric Pad
       Function Mode it sends what those keys send there (2200/9 9.2: A51 CSI 68 _). Only with
       Extended Control Mode on, as rt_keys_tdv_code and TypeScript (numericPadFuncMode &&
       !isSimple) both have it. */
    const bool pad = mode_on && ((modes & 2) != 0);

    return want_grid(row, (mods & 3) | (picks ? 8 : 0) | (pad ? 4 : 0));
}

/* The Alt keys a user can change are the same in C (src/c/shared/terminal/keymap.c) and on the web
   (src/web/shared/keyboard/AltKeymap.ts): same names, same keys, same order (Ronny, 9 December
   2026). */
static void test_alt_slots(void)
{
    int count = 0;
    const RtKeymapSlot *slots = rt_keymap_slots(&count);
    int alt = 0;

    for (int i = 0; i < count; i++)
    {
        if (slots[i].mods != (unsigned)RT_MOD_ALT)
        {
            continue;
        }
        const bool known = alt < ROWS(s_alt_slots);
        check(known && (slots[i].host == s_alt_slots[alt].vk) &&
                  (strcmp(&slots[i].name[4], s_alt_slots[alt].name) == 0),
              "alt slot", slots[i].name, alt, 0);
        alt++;
    }
    check(alt == ROWS(s_alt_slots), "alt slot", "number of slots", alt, ROWS(s_alt_slots));
}

static void test_tdv_host(void)
{
    int next = 0;
    int cases = 0;
    int differ = 0;
    uint8_t out[RT_KEYS_MAX];

    for (int n = 0; n < (256 * 64); n++)
    {
        const int vk = n / 64;
        const int mods = (n / 4) % 16;
        const int bits = n % 4;
        const HostCase *row = &s_tdv_cases[(next < ROWS(s_tdv_cases)) ? next : 0];
        const char *ts = NULL;
        if ((row->vk == vk) && (row->mods == mods) && (row->modes == bits))
        {
            ts = row->code;
            next++;
        }
        const RtKeyModes modes = modes_of((bits & 1) != 0, (bits & 2) != 0, 0);
        const int length = rt_keys_tdv_host(vk, (unsigned)mods, &modes, out, sizeof out).bytes;
        const Want want = want_tdv_host(vk, mods, bits);
        if (!compare_answer(length, out, want, ts, "tdv host", "", vk, (mods * 4) + bits))
        {
            differ++;
        }
        cases++;
    }
    check(next == ROWS(s_tdv_cases), "tdv host", "all TypeScript answers used", next, 0);
    printf("tdv host: %d cases, %d TypeScript answers, %d differ\n", cases, next, differ);
    check(differ == NO_DIFFERENCES, "tdv host", "answers that differ (listed above)", differ, 0);
}

static void test_vt_host(void)
{
    /* F13 to F20, VT100KeyboardMapper. */
    static const char *const codes_f13[] = {"1b5b32357e", "1b5b32367e", "1b5b32387e", "1b5b32397e",
                                            "1b5b33317e", "1b5b33327e", "1b5b33337e", "1b5b33347e"};
    int next = 0;
    int differ = 0;
    uint8_t out[RT_KEYS_MAX];

    for (int n = 0; n < (256 * 32); n++)
    {
        const int vk = n / 32;
        const int mods = (n / 2) % 16;
        const HostCase *row = &s_vt_cases[(next < ROWS(s_vt_cases)) ? next : 0];
        const RtKeyModes modes = {.app_cursor = (n % 2) != 0, .language = RT_LANG_USASCII};
        const char *ts = NULL;
        if ((row->vk == vk) && (row->mods == mods) && (row->modes == (n % 2)))
        {
            ts = row->code;
            next++;
        }
        const int length = rt_keys_vt100_host(vk, (unsigned)mods, &modes, out, sizeof out);
        Want want = (ts != NULL) ? want_code(ts) : want_error(length);
        const char *const f13 = ((vk >= 124) && (vk <= 131)) ? codes_f13[vk - 124] : NULL;
        if (f13 != NULL)
        {
            want = want_code(f13);
        }
        if (universal_control(vk, mods) != NULL)
        {
            want = want_code(universal_control(vk, mods));
        }
        check((want.code != NULL) || (length == RT_KEYS_E_UNKNOWN) || (length == RT_KEYS_E_TEXT),
              "vt host", "error", vk, length);
        differ += compare_answer(length, out, want, ts, "vt host", "", vk, mods) ? 0 : 1;
    }
    check(next == ROWS(s_vt_cases), "vt host", "all TypeScript answers used", next, 0);
    printf("vt100 host: %d cases, %d TypeScript answers, %d differ\n", 256 * 32, next, differ);
    check(differ == NO_DIFFERENCES, "vt host", "answers that differ (listed above)", differ, 0);
}

static void test_lookups(void)
{
    for (int vk = 0; vk < 256; vk++)
    {
        const char *grid = vk_grid(vk);
        const RtKeyInfo *info = rt_keys_info(rt_keys_find_host(vk));
        check((grid == NULL) ? info == NULL : (info != NULL) && (strcmp(info->grid, grid) == 0),
              "find host", "", vk, 0);
    }
    for (int i = 0; i < ROWS(s_name_cases); i++)
    {
        const RtKeyInfo *info = rt_keys_info(rt_keys_find_name(s_name_cases[i].name));
        check((info != NULL) && (strcmp(info->grid, s_name_cases[i].grid) == 0), "find name",
              s_name_cases[i].name, 0, 0);
    }
    for (int vk = 0; vk < 512; vk++)
    {
        const char *grid = alt_target(vk / 2, (vk & 1) != 0);
        const RtKeyInfo *info = rt_keys_info(rt_keys_find_alt(vk / 2, (vk & 1) != 0));
        check((grid == NULL) ? info == NULL : (info != NULL) && (strcmp(info->grid, grid) == 0),
              "find alt", "", vk / 2, vk & 1);
    }
    for (int i = 0; i < RT_LANG_COUNT; i++)
    {
        check(strcmp(rt_keys_language_code((RtLanguage)i), s_language_codes[i]) == 0, "language",
              s_language_codes[i], i, 0);
    }
    check(ROWS(s_language_codes) == RT_LANG_COUNT, "language", "count", 0, 0);
    check(rt_keys_language_code(RT_LANG_COUNT) == NULL, "language", "past the end", 0, 0);
}

static bool same_text(const char *a, const char *b)
{
    return ((a == NULL) || (b == NULL)) ? a == b : strcmp(a, b) == 0;
}

static void test_labels(void)
{
    int cases = 0;
    for (int i = 0; i < ROWS(s_label_cases); i++)
    {
        const LabelCase *row = &s_label_cases[i];
        const bool more = ((i + 1) < ROWS(s_label_cases)) && (s_label_cases[i + 1].language != 0);
        const int end = more ? s_label_cases[i + 1].language : RT_LANG_COUNT;
        for (int language = row->language; language < end; language++)
        {
            const RtKeyLabel want = row->label;
            RtKeyLabel label = {NULL, NULL, NULL};
            const int key = rt_keys_find_grid(row->grid);
            check((rt_keys_label(key, (RtLanguage)language, &label) == 1) &&
                      same_text(label.primary, want.primary) &&
                      same_text(label.shifted, want.shifted) &&
                      same_text(label.alternative, want.alternative),
                  "label", row->grid, language, 0);
            cases++;
        }
    }
    printf("labels: %d\n", cases);
    check(cases == (ROWS(s_grid_cases) * RT_LANG_COUNT), "label", "count", cases, 0);
}

/* The code of a character outside ASCII: GetISO646ForLanguage in TDVCharacterSets.cs, the
 * characters at 23 40 5B 5C 5D 5E 60 7B 7C 7D 7E; 0 where the set has the ASCII one. */
static int national_code(int language, uint32_t codepoint)
{
    static const uint8_t codes[11] = {0x23, 0x40, 0x5B, 0x5C, 0x5D, 0x5E,
                                      0x60, 0x7B, 0x7C, 0x7D, 0x7E};
    static const uint8_t no[11] = {0, 0xC4, 0xC6, 0xD8, 0xC5, 0xDC, 0xE4, 0xE6, 0xF8, 0xE5, 0xFC};
    static const uint8_t sv[11] = {0, 0xC9, 0xC4, 0xD6, 0xC5, 0xDC, 0xE9, 0xE4, 0xF6, 0xE5, 0xFC};
    static const uint8_t fi[11] = {0, 0, 0xC4, 0xD6, 0xC5, 0xDC, 0xE9, 0xE4, 0xF6, 0xE5, 0xFC};
    static const uint8_t de[11] = {0, 0xA7, 0xC4, 0xD6, 0xDC, 0, 0, 0xE4, 0xF6, 0xFC, 0xDF};
    static const uint8_t fr[11] = {0xA3, 0xE0, 0xB0, 0xE7, 0xA7, 0, 0, 0xE9, 0xF9, 0xE8, 0xA8};
    static const uint8_t en[11] = {0xA3};
    /* no dk sv de us fr sds fao en ch fi is */
    static const uint8_t *const sets[] = {no, no, sv, de, NULL, fr, no, NULL, en, de, fi, NULL};
    const uint8_t *set = sets[language];

    for (int i = 0; (set != NULL) && (i < 11); i++)
    {
        if ((set[i] != 0u) && (set[i] == codepoint))
        {
            return codes[i];
        }
    }
    return -1;
}

static void test_chars(void)
{
    uint8_t out[RT_KEYS_MAX];
    for (int language = 0; language < RT_LANG_COUNT; language++)
    {
        for (uint32_t codepoint = 0u; codepoint < 0x180u; codepoint++)
        {
            const int code =
                (codepoint < 0x80u) ? (int)codepoint : national_code(language, codepoint);
            const int byte = (codepoint < 0x100u) ? (int)codepoint : '?';
            const bool single = (code >= 0) || (codepoint < 0xA0u); /* C1 controls are one byte */

            check((rt_keys_char(codepoint, 0u, (RtLanguage)language, RT_ENCODING_8BIT, out,
                                sizeof out) == 1) &&
                      (out[0] == ((code >= 0) ? code : byte)),
                  "char", "8 bit", language, (int)codepoint);
            const int length = rt_keys_char(codepoint, 0u, (RtLanguage)language, RT_ENCODING_UTF8,
                                            out, sizeof out);

            check(single ? (length == 1) && (out[0] == ((code >= 0) ? code : byte))
                         : (length == 2) && (out[0] == (0xC0u | (codepoint >> 6u))) &&
                               (out[1] == (0x80u | (codepoint & 0x3Fu))),
                  "char", "UTF-8", language, (int)codepoint);
        }
    }
}

static void check_char(uint32_t codepoint, RtEncoding encoding, const char *want)
{
    uint8_t out[RT_KEYS_MAX];
    char text[(2 * RT_KEYS_MAX) + 1];
    const int length = rt_keys_char(codepoint, 0u, RT_LANG_NORWEGIAN, encoding, out, sizeof out);

    to_hex(out, (length > 0) ? length : 0, text);
    check(strcmp(text, want) == 0, "char", want, (int)codepoint, length);
}

/* TerminalProfile.EncodeForTransport: a C# character is 16 bits, so a surrogate pair is two. */
static void test_encodings(void)
{
    uint8_t out[RT_KEYS_MAX];

    check_char(0xF8u, RT_ENCODING_8BIT, "7c");
    check_char(0xF8u, RT_ENCODING_UTF8, "7c");
    check_char(0xA7u, RT_ENCODING_8BIT, "a7");
    check_char(0xA7u, RT_ENCODING_UTF8, "c2a7");
    check_char(0x20ACu, RT_ENCODING_8BIT, "3f");
    check_char(0x20ACu, RT_ENCODING_UTF8, "e282ac");
    check_char(0x1F600u, RT_ENCODING_8BIT, "3f3f");
    check_char(0x1F600u, RT_ENCODING_UTF8, "f09f9880");
    check_char(0x9Bu, RT_ENCODING_UTF8, "9b");
    check(rt_keys_char(0x20ACu, 0u, RT_LANG_USASCII, RT_ENCODING_UTF8, out, 2u) == RT_KEYS_E_SPACE,
          "error", "space", 0, 0);
    check(rt_keys_char(0xD800u, 0u, RT_LANG_USASCII, RT_ENCODING_UTF8, out, 8u) ==
              RT_KEYS_E_ARGUMENT,
          "error", "surrogate", 0, 0);
    check(rt_keys_char(0x110000u, 0u, RT_LANG_USASCII, RT_ENCODING_UTF8, out, 8u) ==
              RT_KEYS_E_ARGUMENT,
          "error", "too large", 0, 0);
    check(rt_keys_char(0x20ACu, RT_MOD_CTRL, RT_LANG_USASCII, RT_ENCODING_UTF8, out, 8u) ==
              RT_KEYS_E_NOTHING,
          "error", "CTRL", 0, 0);
    check(rt_keys_encoding(RT_MODEL_TDV2200) == RT_ENCODING_8BIT, "encoding", "TDV", 0, 0);
    check(rt_keys_encoding(RT_MODEL_VT100) == RT_ENCODING_UTF8, "encoding", "VT100", 0, 0);
}

/* TypeScript has the character in UTF-8, "c2a7"; the byte of an 8-bit line, "a7". */
static const char *eight_bit(const char *code, char byte[3])
{
    unsigned lead = 0u;
    unsigned trail = 0u;

    if (sscanf(code, "%2x%2x", &lead, &trail) != 2)
    {
        return code;
    }
    (void)snprintf(byte, 3u, "%02x", ((lead & 0x03u) << 6u) | (trail & 0x3Fu)); /* it fits */
    return byte;
}

/*
 * The TypeScript answer as bytes on the 8-bit TDV line. TypeScript hands the host a character
 * (VirtualKeyboard.sendSequence), which keys_expected.h holds in UTF-8; a character from A0 to FF
 * (two UTF-8 bytes, lead C2 or C3) is one byte on the line, as the C library sends it
 * (rt_keys_encoding: RT_ENCODING_8BIT for the TDV 2200). Everything else is compared as it is.
 */
static const char *same_press(const char *ts, char byte[3])
{
    if ((ts != NULL) && (strlen(ts) == 4u) && ((strncmp(ts, "c2", 2u) == 0) ||
                                               (strncmp(ts, "c3", 2u) == 0)))
    {
        return eight_bit(ts, byte);
    }
    return ts;
}

/* VirtualKeyboardPanel.OnKeyPressed. */
static Want want_press(const PressCase *row, int bits, char byte[3])
{
    const GridCase *grid = grid_case(row->grid);
    const bool text_key = (grid->color == 0) && ((grid->flags & ~16) == 0);

    if (!text_key)
    {
        return want_grid(grid, 8 | (bits & 3));
    }
    const char *code = row->codes[bits];

    if ((bits & 2) != 0)
    {
        return want_spec_control();
    }

    if ((strcmp(row->grid, "D54") == 0) && ((bits & 2) == 0))
    {
        return want_code("20"); /* src/shared/spec/tdv2200/keys.json; TS sends its label */
    }
    if ((code == NULL) && ((bits & 2) != 0) && (row->codes[bits & ~2] != NULL))
    {
        return want_error(RT_KEYS_E_NOTHING); /* a letter outside A to Z */
    }
    return (code == NULL) ? want_error(RT_KEYS_E_NO_CODE) : want_code(eight_bit(code, byte));
}

static int vkey_index(const char *grid)
{
    RtVKey vkey;
    for (int i = 0; rt_vkeyboard_key(i, &vkey) > 0; i++)
    {
        if (strcmp(rt_keys_info(vkey.key)->grid, grid) == 0)
        {
            return i;
        }
    }
    return -1;
}

static void press_row(const PressCase *row, int language, int *differ)
{
    uint8_t out[RT_KEYS_MAX];

    for (int bits = 0; bits < 8; bits++)
    {
        RtVKeyboard keyboard = {.language = (RtLanguage)language,
                                .shift = (bits & 1) != 0,
                                .ctrl = (bits & 2) != 0,
                                .caps = (bits & 4) != 0,
                                .extended = true}; /* the TypeScript answers are of mode on */
        const unsigned mods = rt_vkeyboard_mods(&keyboard);
        const RtKeyPress press =
            rt_vkeyboard_press(&keyboard, vkey_index(row->grid), 0u, out, sizeof out);
        char byte[3];
        char ts_byte[3];
        const Want want = want_press(row, bits, byte);
        *differ += compare_answer(press.bytes, out, want, same_press(row->codes[bits], ts_byte),
                                "press", row->grid, language, bits)
                       ? 0
                       : 1;
        check(!keyboard.shift && !keyboard.ctrl && (keyboard.caps == ((bits & 4) != 0)), "press",
              "state after", language, bits);
        check((press.mods == mods) && (strcmp(rt_keys_info(press.key)->grid, row->grid) == 0),
              "press", "modifiers and key", language, bits);
    }
}

static void test_presses(void)
{
    int cases = 0;
    int differ = 0;
    for (int i = 0; i < ROWS(s_press_cases); i++)
    {
        const PressCase *row = &s_press_cases[i];
        const bool more = ((i + 1) < ROWS(s_press_cases)) && (s_press_cases[i + 1].language != 0);
        const int end = more ? s_press_cases[i + 1].language : RT_LANG_COUNT;
        for (int language = row->language; language < end; language++)
        {
            press_row(row, language, &differ);
            cases += 8;
        }
    }
    printf("virtual keyboard: %d presses, %d differ from TypeScript\n", cases, differ);
    check(differ == NO_DIFFERENCES, "press", "answers that differ (listed above)", differ, 0);
}

static void test_layout(void)
{
    RtVKey a;
    RtVKey b;
    int width;
    int height;

    check(rt_vkeyboard_count() == ROWS(s_places), "layout", "count", 0, 0);
    for (int i = 0; i < ROWS(s_places); i++)
    {
        const PlaceCase *row = &s_places[i];
        const int index = vkey_index(row->grid);
        check((rt_vkeyboard_key(index, &a) == 1) && (a.x == row->x) && (a.y == row->y) &&
                  (a.width == row->width) && (a.height == row->height),
              "layout", row->grid, a.x, a.y);
        check((rt_vkeyboard_at(a.x, a.y) == index) &&
                  (rt_vkeyboard_at(a.x + a.width - 1, a.y + a.height - 1) == index),
              "at", row->grid, 0, 0);
        for (int j = 0; j < index; j++)
        {
            (void)rt_vkeyboard_key(j, &b); /* j is below the count */
            check((a.x >= (b.x + b.width)) || (b.x >= (a.x + a.width)) ||
                      (a.y >= (b.y + b.height)) || (b.y >= (a.y + a.height)),
                  "overlap", row->grid, index, j);
        }
    }
    rt_vkeyboard_size(&width, &height);
    check((width == 1579) && (height == 460), "size", "full", width, height);
    check(rt_vkeyboard_at(1065, 5) == RT_KEYS_E_UNKNOWN, "at", "gap", 0, 0);
}

static void test_lamps(void)
{
    static const char *const names[RT_LAMPS] = {"EXP", "APP", "BUSY", "MSG"};
    const char *label = NULL;
    int before = -100;
    int x = 0;
    int y = 0;

    for (int lamp = 0; lamp < RT_LAMPS; lamp++)
    {
        check((rt_vkeyboard_lamp(lamp, &x, &y, &label) == 1) && (strcmp(label, names[lamp]) == 0),
              "lamp", names[lamp], x, y);
        /* No key within the lamp or its label, and the lamps are apart. */
        check((rt_vkeyboard_at(x - 20, y) == RT_KEYS_E_UNKNOWN) &&
                  (rt_vkeyboard_at(x + 80, y) == RT_KEYS_E_UNKNOWN) && (x >= (before + 100)),
              "lamp place", names[lamp], x, y);
        before = x;
    }
    check((rt_vkeyboard_lamp(RT_LAMPS, &x, &y, &label) == RT_KEYS_E_ARGUMENT) &&
              (rt_vkeyboard_lamp(-1, &x, &y, &label) == RT_KEYS_E_ARGUMENT),
          "lamp", "none", 0, 0);
}

/* The answer tells what was meant, on the screen keyboard and with ALT. */
static void test_answers(void)
{
    RtVKeyboard keyboard = {.language = RT_LANG_NORWEGIAN, .shift = true};
    const RtKeyModes off = modes_of(false, false, 0);
    uint8_t out[RT_KEYS_MAX];
    RtKeyPress press = rt_vkeyboard_press(&keyboard, vkey_index("G8"), 0u, out, sizeof out);

    check((press.bytes == RT_KEYS_E_PUSH) && (press.push == 16) && (press.mods == RT_MOD_SHIFT) &&
              (press.local == RT_LOCAL_NONE),
          "answer", "P16", press.push, 0);
    press = rt_vkeyboard_press(&keyboard, vkey_index("G14"), RT_MOD_CTRL, out, sizeof out);
    check((press.bytes == RT_KEYS_E_LOCAL) && (press.local == RT_LOCAL_ONLINE) &&
              (press.mods == RT_MOD_CTRL) && (press.push == 0),
          "answer", "LOCAL", press.bytes, 0);
    press = rt_vkeyboard_press(&keyboard, vkey_index("B99"), 0u, out, sizeof out);
    check((press.bytes == RT_KEYS_E_LOCAL) && (press.local == RT_LOCAL_SHIFT), "answer", "SHIFT",
          press.bytes, 0);
    press = rt_keys_tdv_host('2', RT_MOD_ALT, &off, out, sizeof out);
    check((press.bytes == RT_KEYS_E_PUSH) && (press.push == 2), "answer", "ALT 2", press.push, 0);
    press = rt_keys_tdv_host(RT_HOST_F1 + 1, RT_MOD_ALT | RT_MOD_SHIFT, &off, out, sizeof out);
    check((press.bytes == RT_KEYS_E_PUSH) && (press.push == 10) &&
              (press.mods == (RT_MOD_ALT | RT_MOD_SHIFT)),
          "answer", "ALT SHIFT F2", press.push, 0);
    press = rt_keys_tdv_host('H', RT_MOD_ALT, &off, out, sizeof out);
    check((press.bytes == 5) && (press.key == rt_keys_find_grid("G53")), "answer", "ALT H",
          press.bytes, press.key);
    press = rt_keys_tdv_host('H', RT_MOD_ALT, NULL, out, sizeof out);
    check(press.bytes == RT_KEYS_E_ARGUMENT, "answer", "NULL", press.bytes, 0);
}

/* By hand: TDV 2200 keys. Mode: 'e' extended, 'o' off, 'p' extended with pad function. */
typedef struct
{
    const char *grid;
    unsigned mods;
    char mode;
    const char *code;
} HandCase;

// clang-format off
static const HandCase s_hand[] =
{
    /* 2200/9 9.1 */
    {"G0", 0, 'e', "1b"},           {"G0", RT_MOD_SHIFT, 'e', "1b"},
    {"G9", 0, 'e', "1b5b30305f"},   {"G9", RT_MOD_SHIFT, 'e', "1b5b30315f"},
    {"G47", 0, 'e', "1b5b31305f"},  {"G49", RT_MOD_SHIFT, 'e', "1b5b31355f"},
    {"G53", 0, 'e', "1b5b34365f"},  {"G53", RT_MOD_SHIFT, 'e', "1b5b34375f"},
    {"G54", 0, 'e', "1b5b34385f"},  {"F54", RT_MOD_SHIFT, 'e', "1b5b35395f"},
    {"F52", RT_MOD_CTRL, 'e', "1b5b35345f"}, {"F53", RT_MOD_CTRL, 'e', "1b5b35375f"},
    {"E14", 0, 'e', "7f"},          {"E47", RT_MOD_SHIFT, 'e', "1b5b32335f"},
    {"E51", 0, 'e', "1b5b36305f"},  {"E54", RT_MOD_SHIFT, 'e', "1b5b36375f"},
    {"D99", 0, 'e', "1b5b38325f"},  {"C99", RT_MOD_SHIFT, 'e', "1b5b38355f"},
    {"D47", 0, 'e', "1b5b32385f"},  {"D47", RT_MOD_SHIFT, 'e', "1b5b32395f"},
    {"D49", 0, 'e', "1b5b33325f"},  {"D49", RT_MOD_SHIFT, 'e', "1b5b33335f"},
    {"D13", 0, 'e', "0a"},          {"C13", 0, 'e', "0d"},
    {"A47", 0, 'e', "1b5b33385f"},  {"A49", RT_MOD_SHIFT, 'e', "1b5b34315f"},
    /* 2215 6.3.1 */
    {"B47", 0, 'e', "08"}, {"C48", 0, 'e', "1c"}, {"A48", 0, 'e', "0b"}, {"B48", 0, 'e', "1d"},
    {"B49", 0, 'e', "18"}, {"B48", 0, 'o', "1d"}, {"B48", RT_MOD_SHIFT, 'o', "1d"},
    /* 2200/9 7.2 */
    {"G10", 0, 'o', "02"}, {"G11", 0, 'o', "01"}, {"G12", 0, 'o', "03"}, {"G47", 0, 'o', "04"},
    {"G48", 0, 'o', "10"}, {"G49", 0, 'o', "19"}, {"G51", 0, 'o', "16"}, {"F47", 0, 'o', "09"},
    {"F48", 0, 'o', "11"}, {"F49", 0, 'o', "14"}, {"F51", 0, 'o', "1e"}, {"F52", 0, 'o', "1f"},
    {"F53", 0, 'o', "1b"}, {"E13", 0, 'o', "08"}, {"E14", 0, 'o', "7f"}, {"E47", 0, 'o', "1a"},
    {"E48", 0, 'o', "12"}, {"E49", 0, 'o', "13"}, {"E51", 0, 'o', "303030"},
    {"E52", 0, 'o', "3030"}, {"E53", 0, 'o', "3d"}, {"E54", 0, 'o', "2b"},
    {"D99", 0, 'o', "07"}, {"D47", 0, 'o', "06"}, {"D48", 0, 'o', "15"}, {"D49", 0, 'o', "05"},
    {"C99", 0, 'o', "05"}, {"C47", 0, 'o', "0c"}, {"C49", 0, 'o', "17"}, {"A47", 0, 'o', "15"},
    {"A49", 0, 'o', "09"}, {"B54", 0, 'o', "0d"},
    /* 2200/9 9.2 */
    {"A51", 0, 'p', "1b5b36385f"}, {"B51", 0, 'p', "1b5b36395f"}, {"C51", 0, 'p', "1b5b37325f"},
    {"D51", 0, 'p', "1b5b37355f"}, {"D53", 0, 'p', "1b5b37375f"}, {"A53", 0, 'p', "1b5b37385f"},
    {"C54", 0, 'p', "1b5b37395f"}, {"D54", 0, 'p', "1b5b38305f"}, {"B54", 0, 'p', "1b5b38315f"},
    {"D51", 0, 'e', "37"}, {"B54", 0, 'e', "0d"},
    /* VirtualKeyboardPanel.axaml.cs, Norwegian; except LOCK, which shifts the typewriter keys:
       src/shared/spec/tdv2200/keys.json, the LOCK table of keyboard ROM 965313 and the firmware
       cases (E1 LOCK 21, C1 LOCK 41). VirtualKeyboardPanel.axaml.cs says LOCK does not shift:
       wrong. */
    {"C1", 0, 'e', "61"},            {"C1", RT_MOD_SHIFT, 'e', "41"},
    {"C1", RT_MOD_CTRL, 'e', "01"},  {"C1", RT_MOD_CAPS, 'e', "41"},
    {"E1", RT_MOD_CAPS, 'e', "31"},  {"E1", RT_MOD_LOCK, 'e', "21"},
    {"C1", RT_MOD_LOCK, 'e', "41"},  {"A5", RT_MOD_CTRL, 'e', "20"},
    {"E1", RT_MOD_CTRL, 'e', "00"},  {"C11", 0, 'e', "7b"},
    {"C11", RT_MOD_CTRL, 'e', "1b"}, {"D51", RT_MOD_LOCK, 'p', "1b5b37355f"},
    {"B54", RT_MOD_LOCK, 'p', "1b5b38315f"},
    {"C10", 0, 'e', "7c"},           {"D11", 0, 'e', "7d"},
    {"C11", RT_MOD_SHIFT, 'e', "5b"}, {"D12", RT_MOD_CTRL, 'e', "1e"},
    /* B0: src/shared/spec/tdv2200/keys.json (TDV2200KeyRegistry.cs has the two swapped) */
    {"B0", 0, 'e', "3c"},            {"B0", RT_MOD_SHIFT, 'e', "3e"},
    /* LOCK is ignored for arrows, DEL, ESC, LF and CR, and for E13 */
    {"E13", RT_MOD_LOCK, 'e', "1b5b38365f"},
    {"C48", RT_MOD_LOCK, 'e', "1c"}, {"E14", RT_MOD_LOCK, 'e', "7f"},
    {"G0", RT_MOD_LOCK, 'e', "1b"},  {"D13", RT_MOD_LOCK, 'e', "0a"},
    {"C13", RT_MOD_LOCK, 'e', "0d"},
};

/* VT100KeyboardMapper; VT420 tables 3-3 and 3-4. Mode: 'n' normal, 'a' application keypad,
 * 'c' application cursor, 'l' new line. */
typedef struct
{
    int host;
    char mode;
    const char *code;
} VtHand;

static const VtHand s_vt_hand[] =
{
    {RT_HOST_UP, 'n', "1b5b41"},    {RT_HOST_UP, 'c', "1b4f41"},
    {RT_HOST_DOWN, 'n', "1b5b42"},  {RT_HOST_DOWN, 'c', "1b4f42"},
    {RT_HOST_RIGHT, 'n', "1b5b43"}, {RT_HOST_RIGHT, 'c', "1b4f43"},
    {RT_HOST_LEFT, 'n', "1b5b44"},  {RT_HOST_LEFT, 'c', "1b4f44"},
    {RT_HOST_F1, 'n', "1b4f50"},    {RT_HOST_F1 + 3, 'n', "1b4f53"},
    {RT_HOST_F1, 'a', "1b4f50"},    {RT_HOST_PAD_ENTER, 'a', "1b4f4d"},
    {RT_HOST_PAD_ENTER, 'n', "0d"}, {RT_HOST_PAD_ENTER, 'l', "0d"},
    {RT_HOST_RETURN, 'n', "0d"},    {RT_HOST_RETURN, 'l', "0d"},
    {RT_HOST_PAD_0, 'a', "1b4f70"}, {RT_HOST_PAD_0 + 1, 'a', "1b4f71"},
    {RT_HOST_PAD_0 + 2, 'a', "1b4f72"}, {RT_HOST_PAD_0 + 3, 'a', "1b4f73"},
    {RT_HOST_PAD_0 + 4, 'a', "1b4f74"}, {RT_HOST_PAD_0 + 5, 'a', "1b4f75"},
    {RT_HOST_PAD_0 + 6, 'a', "1b4f76"}, {RT_HOST_PAD_0 + 7, 'a', "1b4f77"},
    {RT_HOST_PAD_0 + 8, 'a', "1b4f78"}, {RT_HOST_PAD_0 + 9, 'a', "1b4f79"},
    {RT_HOST_PAD_COMMA, 'a', "1b4f6c"}, {RT_HOST_PAD_PLUS, 'a', "1b4f6b"},
    {RT_HOST_PAD_MINUS, 'a', "1b4f6d"}, {RT_HOST_PAD_PERIOD, 'a', "1b4f6e"},
    {RT_HOST_PAD_MULTIPLY, 'a', "1b4f6a"}, {RT_HOST_PAD_DIVIDE, 'a', "1b4f6f"},
};
// clang-format on

static void test_hand(void)
{
    uint8_t out[RT_KEYS_MAX];
    for (int i = 0; i < ROWS(s_hand); i++)
    {
        const HandCase *row = &s_hand[i];
        const RtKeyModes modes = modes_of(row->mode != 'o', row->mode == 'p', 0);
        const int length =
            rt_keys_tdv_press(rt_keys_find_grid(row->grid), row->mods, &modes, out, sizeof out);
        (void)check_answer(length, out, want_code(row->code), NULL, "hand", row->grid, i, length);
    }
    for (int i = 0; i < ROWS(s_vt_hand); i++)
    {
        const VtHand *row = &s_vt_hand[i];
        const RtKeyModes modes = {.app_keypad = row->mode == 'a',
                                  .app_cursor = row->mode == 'c',
                                  .new_line = row->mode == 'l'};
        const int length = rt_keys_vt100_host(row->host, 0u, &modes, out, sizeof out);
        (void)check_answer(length, out, want_code(row->code), NULL, "vt hand", "", row->host, i);
    }
    printf("by hand: %d TDV, %d VT100\n", ROWS(s_hand), ROWS(s_vt_hand));
}

/* One case where a key must give an error. */
static void refuse(const char *grid, unsigned mods, bool pad, int error)
{
    const RtKeyModes modes = modes_of(true, pad, 0);
    uint8_t out[RT_KEYS_MAX];
    const int got = rt_keys_tdv_press(rt_keys_find_grid(grid), mods, &modes, out, sizeof out);
    check(got == error, "error", grid, got, error);
}

/*
 * CTRL with a key of the numeric pad sends nothing, in Numeric and in Function mode (Extended
 * Control on, CSI 80 l and CSI 80 h). Measured 24 December 2026 on the 9 S firmware in RetroCore
 * (Tdv2200NumberPadCtrlTests, RetroCore repository, Nuget/RetroCore.Machines.TDV2200/tests; the PC
 * keys pressed are the 4580 keys A51, B51 to B53, C51 to C54, D51 to D53, A53 and B54), with CTRL
 * and A sending 01 in the same rig. The pad space key D54 was not pressed there, so it is not
 * checked here.
 */
static void test_pad_ctrl(void)
{
    static const char *const k_grids[] = {"A51", "B51", "B52", "B53", "C51", "C52", "C53",
                                          "C54", "D51", "D52", "D53", "A53", "B54"};
    uint8_t out[RT_KEYS_MAX];

    for (int pad = 0; pad < 2; pad++)
    {
        const RtKeyModes modes = modes_of(true, pad != 0, 0);
        for (int g = 0; g < ROWS(k_grids); g++)
        {
            const int key = rt_keys_find_grid(k_grids[g]);
            const int length = rt_keys_tdv_press(key, RT_MOD_CTRL, &modes, out, sizeof out);
            check(length == RT_KEYS_E_NOTHING, "pad ctrl", k_grids[g], pad, length);
        }
        const int length = rt_keys_tdv_press(rt_keys_find_grid("C1"), RT_MOD_CTRL, &modes, out,
                                             sizeof out);
        check((length == 1) && (out[0] == 0x01u), "pad ctrl", "CTRL A", pad, length);
    }
}

static void test_errors(void)
{
    const RtKeyModes modes = modes_of(true, true, 0);
    uint8_t out[RT_KEYS_MAX] = {0xAAu};

    refuse("G14", 0u, false, RT_KEYS_E_LOCAL);
    refuse("G1", 0u, false, RT_KEYS_E_PUSH);
    refuse("G1", RT_MOD_LOCK, false, RT_KEYS_E_PUSH);
    refuse("G53", RT_MOD_LOCK, false, RT_KEYS_E_LOCKED);
    /* src/shared/spec/tdv2200/keys.json: CTRL with a key of the pad, and with FUNK and SLUTT, sends
       nothing (the 2200/9 8 has FUNK and SLUTT act in the terminal; the 2200/9 S sends nothing) */
    refuse("D51", RT_MOD_CTRL, false, RT_KEYS_E_NOTHING);
    refuse("G51", RT_MOD_CTRL, false, RT_KEYS_E_NOTHING);
    refuse("G54", RT_MOD_CTRL, false, RT_KEYS_E_NOTHING);
    refuse("F54", RT_MOD_CTRL, false, RT_KEYS_E_LOCAL); /* CTRL and CLEAR, measured 23 Dec 2026 */
    refuse("D54", RT_MOD_CTRL, false, RT_KEYS_E_NOTHING); /* keys.json: pad with CTRL */
    refuse("Z9", 0u, false, RT_KEYS_E_UNKNOWN);
    check((rt_keys_tdv_code(rt_keys_find_grid("G53"), 0u, &modes, out, 4u) == RT_KEYS_E_SPACE) &&
              (out[0] == 0xAAu),
          "error", "space", 0, 0);
    check(rt_keys_tdv_code(0, 0u, NULL, out, 4u) == RT_KEYS_E_ARGUMENT, "error", "NULL", 0, 0);
    check(rt_keys_tdv_code(-1, 0u, &modes, out, 4u) == RT_KEYS_E_UNKNOWN, "error", "key", 0, 0);
    check(rt_keys_char('a', 0u, RT_LANG_COUNT, RT_ENCODING_8BIT, out, 4u) == RT_KEYS_E_ARGUMENT,
          "error", "language", 0, 0);
    check(rt_keys_char('a', 0u, RT_LANG_USASCII, RT_ENCODING_8BIT, out, 0u) == RT_KEYS_E_SPACE,
          "error", "space", 0, 0);
    check(rt_keys_vt100_host(RT_HOST_PAD_0, 0u, &(RtKeyModes){.language = RT_LANG_USASCII}, out,
                             sizeof out) == RT_KEYS_E_TEXT,
          "error", "pad text", 0, 0);
    for (int error = -9; error < 0; error++)
    {
        check(strcmp(rt_keys_error_name(error), "unknown error") != 0, "error name", "", error, 0);
    }
    check(strcmp(rt_keys_error_name(0), "unknown error") == 0, "error name", "", 0, 0);
}

/* Press a key of the screen keyboard by its number; the answer or the error. */
static int click(RtVKeyboard *keyboard, const char *grid, uint8_t *out)
{
    return rt_vkeyboard_press(keyboard, vkey_index(grid), 0u, out, RT_KEYS_MAX).bytes;
}

static void test_keyboard_state(void)
{
    RtVKeyboard keyboard = {.language = RT_LANG_NORWEGIAN};
    uint8_t out[RT_KEYS_MAX];

    check((click(&keyboard, "B99", out) == RT_KEYS_E_LOCAL) && keyboard.shift, "state", "shift", 0,
          0);
    check(rt_vkeyboard_is_on(&keyboard, vkey_index("B11")), "state", "both shifts", 0, 0);
    check(rt_keys_push_number(rt_keys_find_grid("G8"), rt_vkeyboard_mods(&keyboard)) == 16, "state",
          "P16", 0, 0);
    check((click(&keyboard, "C1", out) == 1) && (out[0] == 'A'), "state", "A", out[0], 0);
    check((click(&keyboard, "C1", out) == 1) && (out[0] == 'a'), "state", "a", out[0], 0);
    check((click(&keyboard, "C0", out) == RT_KEYS_E_LOCAL) && keyboard.lock, "state", "lock", 0, 0);
    check(rt_vkeyboard_has_lamp(vkey_index("C0")) && rt_vkeyboard_has_lamp(vkey_index("E0")) &&
              !rt_vkeyboard_has_lamp(vkey_index("B99")),
          "state", "lamps", 0, 0);
    check(rt_vkeyboard_is_on(&keyboard, vkey_index("C0")) &&
              !rt_vkeyboard_is_on(&keyboard, vkey_index("E0")),
          "state", "lit", 0, 0);
    check((click(&keyboard, "E1", out) == 1) && (out[0] == '!'), "state", "locked !", out[0], 0);
    keyboard.held = vkey_index("C1") + 1;
    check(rt_vkeyboard_is_on(&keyboard, vkey_index("C1")) &&
              !rt_vkeyboard_is_on(&keyboard, vkey_index("C2")),
          "state", "held", 0, 0);
    keyboard.held = 0;
    check(!rt_vkeyboard_is_on(&keyboard, vkey_index("C1")), "state", "not held", 0, 0);
    check(click(&keyboard, "G53", out) == RT_KEYS_E_LOCKED, "state", "locked G53", 0, 0);
    check((click(&keyboard, "C0", out) == RT_KEYS_E_LOCAL) && !keyboard.lock, "state", "unlock", 0,
          0);
    check(click(&keyboard, "D0", out) == RT_KEYS_E_LOCAL, "state", "ctrl", 0, 0);
    check((click(&keyboard, "C1", out) == 1) && (out[0] == 1u), "state", "ctrl A", out[0], 0);
    check(click(&keyboard, "G2", out) == RT_KEYS_E_PUSH, "state", "push", 0, 0);
    check(rt_vkeyboard_press(&keyboard, 999, 0u, out, sizeof out).bytes == RT_KEYS_E_ARGUMENT,
          "state", "index", 0, 0);
    /* The terminal's Extended Control Mode, as the real 2200/9 S (measured 6 December 2026):
       TAB is 09 with the mode off, also with SHIFT, and nothing with CTRL; ESC [ 16 _ with it
       on. Ctrl+A stays 01 with the mode off. */
    RtVKeyboard modal = {.language = RT_LANG_NORWEGIAN};

    check((click(&modal, "F47", out) == 1) && (out[0] == 0x09u), "mode off", "TAB", out[0], 0);
    modal.shift = true;
    check((click(&modal, "F47", out) == 1) && (out[0] == 0x09u), "mode off", "SHIFT TAB", 0, 0);
    modal.ctrl = true;
    check(click(&modal, "F47", out) == RT_KEYS_E_NOTHING, "mode off", "CTRL TAB", 0, 0);
    modal.ctrl = true;
    check((click(&modal, "C1", out) == 1) && (out[0] == 1u), "mode off", "CTRL A", out[0], 0);
    modal.extended = true;
    check((click(&modal, "F47", out) == 5) && (memcmp(out, "\033[16_", 5u) == 0), "mode on",
          "TAB", 0, 0);
}

static void test_modes(void)
{
    RtState state;
    memset(&state, 0, sizeof state);
    state.extended = true;
    state.app_keypad = true;
    const RtKeyModes modes = rt_keys_modes(&state, RT_LANG_SWISS);
    check(modes.extended && modes.app_keypad && !modes.app_cursor && !modes.new_line &&
              (modes.language == RT_LANG_SWISS),
          "modes", "", 0, 0);
}

int main(void)
{
    test_grid();
    test_alt_slots();
    test_tdv_host();
    test_pad_ctrl();
    test_vt_host();
    test_lookups();
    test_labels();
    test_chars();
    test_encodings();
    test_presses();
    test_layout();
    test_lamps();
    test_answers();
    test_hand();
    test_errors();
    test_keyboard_state();
    test_modes();
    printf("%d checks, %d failures\n", g_checks, g_failures);
    return (g_failures == 0) ? 0 : 1;
}

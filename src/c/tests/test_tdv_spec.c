/*
 * test_tdv_spec.c - the terminal library against the TDV 2200/9 S specification measured on the
 * real firmware (src/shared/spec/tdv2200/, version 1.0.0; how to test against it:
 * src/shared/spec/tdv2200/README.md). Every case of the three files is run:
 *
 *   keys.json            each key position, set-up state and modifier: the bytes to the host
 *   host-sequences.json  bytes from the host: the cells that changed, the cursor, the replies
 *   pc-keymap.json       each PC key of the owner's map: the 4580 key it presses
 *
 * A case that does not match fails by its id. There is no tolerance count and no skip list
 * (Ronny, 8 December 2026): known gaps stay red until the library is fixed. A key case with
 * hostBytes null ("the keyboard sends nothing for this key in this state", README.md) has
 * nothing to compare on rt_keys_tdv_press; the PC key and the drawn key must then be silent.
 *
 * The library's cells are mapped to what the terminal stores (README.md, "Numbers and bytes"):
 * the character byte is the cell's tdv_char; a cell equal to the cell after EM (19h) is the
 * cleared cell 00/00; the attribute byte's low four bits come from the RT_ATTR_ bits (1 inverse,
 * 2 low intensity, 4 underline, 8 blink; E a double-width row; F invisible), its upper four bits
 * are the cell's tdv_page.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "json.h"
#include "retroterm/rt_keys.h"
#include "retroterm/rt_term.h"
#include "retroterm/rt_vkeyboard.h"

#ifndef RT_SPEC_DIR
#error RT_SPEC_DIR must name the src/shared/spec/tdv2200 folder (tests/CMakeLists.txt)
#endif

#define HEX_MAX   1024u /* a byte string as hex text */
#define BYTES_MAX 512u
#define CELLS_MAX (25 * 80)
#define ID_MAX    96u
#define HOST_KEYS 400 /* PC key codes tried: past the last RT_HOST_ value (rt_keys.h) */

/* Counts of one file: cases run and cases failed. A case can fail in more than one way (cells,
   cursor, replies); each way is printed, the case is counted once. */
typedef struct
{
    const char *name;
    int run;
    int failed;
    bool case_failed; /* the case running now has failed already */
} FileCount;

/* A cell as the terminal stores it. */
typedef struct
{
    int row;
    int col;
    unsigned ch;
    unsigned attr;
} SpecCell;

/* What a terminal sent to the host while a case ran. */
typedef struct
{
    uint8_t bytes[BYTES_MAX];
    size_t length;
} Sent;

/*
 * Cases where the library differs from the measured terminal on purpose, each with Ronny's
 * decision. They are not counted as failed, but each MUST still fail: one that passes is
 * reported, so a change to it is seen. Everything else fails the test (no tolerance).
 */
typedef struct
{
    const char *id;
    const char *why;
    bool seen; /* failed in this run, as it must */
} Differs;

static Differs s_differs[] = {
    {"B-esc-23-36",
     "ESC # 6: the TDV stores a double row as character, space over 80 cells (U93 279A-2845); "
     "the library keeps 40 cells and a double-width row flag, which looks the same on the "
     "screen (Ronny, 12 December 2026)",
     false},
};

static Differs *differs_of(const char *id)
{
    for (size_t i = 0u; i < (sizeof s_differs / sizeof s_differs[0]); i++)
    {
        if (strcmp(s_differs[i].id, id) == 0)
        {
            return &s_differs[i];
        }
    }
    return NULL;
}

static void fail(FileCount *count, const char *id, const char *what)
{
    Differs *const on_purpose = differs_of(id);

    if (on_purpose != NULL)
    {
        on_purpose->seen = true;
        printf("DIFFERS ON PURPOSE %s %s: %s\n", count->name, id, what);
        return;
    }
    count->failed += count->case_failed ? 0 : 1;
    count->case_failed = true;
    printf("FAIL %s %s: %s\n", count->name, id, what);
}

/* A new case: counted as run, not failed yet. */
static void start_case(FileCount *count)
{
    count->run++;
    count->case_failed = false;
}

/* A whole file, with a NUL after it; NULL when it can not be read. Freed by the caller. */
static char *read_file(const char *name, size_t *length)
{
    char path[512];

    (void)snprintf(path, sizeof path, "%s/%s", RT_SPEC_DIR, name);
    FILE *f = fopen(path, "rb");

    if (f == NULL)
    {
        return NULL;
    }
    char *text = NULL;

    if ((fseek(f, 0, SEEK_END) == 0))
    {
        const long size = ftell(f);

        if ((size > 0) && (fseek(f, 0, SEEK_SET) == 0))
        {
            text = malloc((size_t)size + 1u);
            if ((text != NULL) && (fread(text, 1u, (size_t)size, f) == (size_t)size))
            {
                text[size] = '\0';
                *length = (size_t)size;
            }
            else
            {
                free(text);
                text = NULL;
            }
        }
    }
    (void)fclose(f); /* read only */
    return text;
}

/* A string member; "" when it is missing or not a string. */
static void member_text(JsonValue object, const char *name, char *out, size_t cap)
{
    JsonValue v;

    out[0] = '\0';
    if (!json_member(object, name, &v) || (json_string(v, out, cap) < 0))
    {
        out[0] = '\0';
    }
}

static int member_int(JsonValue object, const char *name)
{
    JsonValue v;
    int n = -1;

    return (json_member(object, name, &v) && json_int(v, &n)) ? n : -1;
}

/* "1B 5B 31" into bytes; -1 for text that is not that. */
static int bytes_of_hex(const char *hex, uint8_t *out, size_t cap)
{
    size_t n = 0u;

    while (*hex != '\0')
    {
        char *end = NULL;
        const unsigned long b = strtoul(hex, &end, 16);

        if ((end == hex) || (b > 0xFFu) || (n >= cap))
        {
            return -1;
        }
        out[n] = (uint8_t)b;
        n++;
        hex = end;
        while (*hex == ' ')
        {
            hex++;
        }
    }
    return (int)n;
}

/* Bytes as "1B 5B 31", as the spec writes them. */
static void hex_of_bytes(const uint8_t *bytes, size_t length, char *out, size_t cap)
{
    size_t used = 0u;

    out[0] = '\0';
    for (size_t i = 0u; (i < length) && ((used + 4u) < cap); i++)
    {
        used += (size_t)snprintf(&out[used], cap - used, (i == 0u) ? "%02X" : " %02X",
                                 (unsigned)bytes[i]);
    }
}

/* The library's switches of set-up state A or B (README.md, "Set-up states A and B"): A is the
   factory set-up, Graphic Rendition Attr. and Extended Control Off; B is SGR and On. Both have
   Nationality Norwegian. */
static RtSwitches switches_of(char state)
{
    RtSwitches s = rt_term_default_switches(RT_MODEL_TDV2200);

    s.extended = (state == 'B');
    s.grm = (state == 'B') ? RT_GRM_SGR : RT_GRM_ATTR;
    s.national = RT_NATIONAL_NORWEGIAN;
    return s;
}

/* ---- keys.json ---- */

static unsigned mods_of(const char *name)
{
    if (strcmp(name, "shift") == 0)
    {
        return (unsigned)RT_MOD_SHIFT;
    }
    if (strcmp(name, "ctrl") == 0)
    {
        return (unsigned)RT_MOD_CTRL;
    }
    if (strcmp(name, "ctrl+shift") == 0)
    {
        return (unsigned)RT_MOD_CTRL | (unsigned)RT_MOD_SHIFT;
    }
    if (strcmp(name, "lock") == 0)
    {
        return (unsigned)RT_MOD_LOCK;
    }
    if (strcmp(name, "caps") == 0)
    {
        return (unsigned)RT_MOD_CAPS;
    }
    return 0u; /* plain */
}

/* The bytes the library sends to the host for a key; "" for a key that sends nothing (a key the
   terminal acts on itself, a PUSH key not yet programmed: README.md, P1-P8 are empty after
   power-on). An error name for anything else. */
static void key_bytes(int key, unsigned mods, char state, char *out, size_t cap)
{
    uint8_t bytes[64];
    const RtKeyModes modes = {.extended = (state == 'B'), .language = RT_LANG_NORWEGIAN};
    const int n = rt_keys_tdv_press(key, mods, &modes, bytes, sizeof bytes);

    if (n >= 0)
    {
        hex_of_bytes(bytes, (size_t)n, out, cap);
        return;
    }
    if ((n == RT_KEYS_E_NOTHING) || (n == RT_KEYS_E_LOCAL) || (n == RT_KEYS_E_PUSH) ||
        (n == RT_KEYS_E_LOCKED))
    {
        out[0] = '\0';
        return;
    }
    (void)snprintf(out, cap, "(%s)", rt_keys_error_name(n));
}

/* The bytes of a press that did not come from rt_keys_tdv_press; "" when nothing is sent. */
static void press_bytes(const RtKeyPress *press, const uint8_t *bytes, char *out, size_t cap)
{
    out[0] = '\0';
    if (press->bytes > 0)
    {
        hex_of_bytes(bytes, (size_t)press->bytes, out, cap);
    }
}

/*
 * The same key pressed the two ways a user has: the PC key that the PC map gives it
 * (rt_keys_tdv_host), and the key of the drawn keyboard. Both must send what the real key sends.
 * Until 14 December 2026 only rt_keys_tdv_press was compared, and a rule in the other two kept
 * Ctrl with RETURN, LF, DEL, HOME and the arrows from sending in state A.
 * LOCK and CAPS are keys of their own on those two ways and are not compared here.
 */
static void run_user_keys(FileCount *count, const char *id, int key, const char *modifiers,
                          char state, const char *want)
{
    const unsigned mods = mods_of(modifiers);
    const RtKeyModes modes = {.extended = (state == 'B'), .language = RT_LANG_NORWEGIAN};
    uint8_t bytes[RT_KEYS_MAX];
    char got[HEX_MAX];
    char what[2u * HEX_MAX + 64u];

    if ((mods & ((unsigned)RT_MOD_LOCK | (unsigned)RT_MOD_CAPS)) != 0u)
    {
        return;
    }
    for (int host = 1; host < HOST_KEYS; host++)
    {
        if (rt_keys_find_host(host) != key)
        {
            continue;
        }
        const RtKeyPress press = rt_keys_tdv_host(host, mods, &modes, bytes, sizeof bytes);

        if ((press.bytes == RT_KEYS_E_TEXT) || (press.key != key))
        {
            continue; /* the window gives the character, or the PC map moves the key */
        }
        press_bytes(&press, bytes, got, sizeof got);
        if (strcmp(got, want) != 0)
        {
            (void)snprintf(what, sizeof what, "PC key %d sent \"%s\", must be \"%s\"", host, got,
                           want);
            fail(count, id, what);
        }
    }
    for (int i = 0; i < rt_vkeyboard_count(); i++)
    {
        RtVKeyboard drawn = {.extended = (state == 'B'), .language = RT_LANG_NORWEGIAN};
        RtVKey vkey;

        if ((rt_vkeyboard_key(i, &vkey) < 0) || (vkey.key != key))
        {
            continue;
        }
        const RtKeyPress press = rt_vkeyboard_press(&drawn, i, mods, bytes, sizeof bytes);

        press_bytes(&press, bytes, got, sizeof got);
        if (strcmp(got, want) != 0)
        {
            (void)snprintf(what, sizeof what, "drawn key sent \"%s\", must be \"%s\"", got, want);
            fail(count, id, what);
        }
    }
}

static void run_key_case(FileCount *count, const char *position, int key, JsonValue c)
{
    char state[4];
    char modifiers[16];
    char want[HEX_MAX];
    char got[HEX_MAX];
    char id[ID_MAX];
    JsonValue host;

    member_text(c, "state", state, sizeof state);
    member_text(c, "modifiers", modifiers, sizeof modifiers);
    (void)snprintf(id, sizeof id, "%s/%s/%s", position, state, modifiers);
    if (!json_member(c, "hostBytes", &host) || json_is(host, 'n'))
    {
        /* The keyboard sends nothing, so nothing may go to the host. Not compared on
           rt_keys_tdv_press (README.md); the ways a user has must be silent. */
        start_case(count);
        run_user_keys(count, id, key, modifiers, state[0], "");
        return;
    }
    (void)json_string(host, want, sizeof want);
    start_case(count);
    if (key < 0)
    {
        fail(count, id, "the library has no key at this position");
        return;
    }
    key_bytes(key, mods_of(modifiers), state[0], got, sizeof got);
    if (strcmp(got, want) != 0)
    {
        char what[2u * HEX_MAX + 32u];

        (void)snprintf(what, sizeof what, "sent \"%s\", must be \"%s\"", got, want);
        fail(count, id, what);
    }
    run_user_keys(count, id, key, modifiers, state[0], want);
}

static void run_keys(FileCount *count, JsonValue root)
{
    JsonValue keys;
    JsonValue k;
    size_t at = 0u;

    if (!json_member(root, "keys", &keys))
    {
        fail(count, "-", "no keys array");
        return;
    }
    while (json_item(keys, &at, &k))
    {
        char position[16];
        JsonValue cases;
        JsonValue c;
        size_t at_case = 0u;

        member_text(k, "position", position, sizeof position);
        const int key = rt_keys_find_grid(position);

        if (!json_member(k, "cases", &cases))
        {
            continue;
        }
        while (json_item(cases, &at_case, &c))
        {
            run_key_case(count, position, key, c);
        }
    }
}

/* ---- host-sequences.json ---- */

static void on_send(void *ctx, const uint8_t *data, size_t length)
{
    Sent *const sent = ctx;

    for (size_t i = 0u; (i < length) && (sent->length < BYTES_MAX); i++)
    {
        sent->bytes[sent->length] = data[i];
        sent->length++;
    }
}

static bool same_cell(const RtCell *a, const RtCell *b)
{
    return (a->codepoint == b->codepoint) && (a->attrs == b->attrs) && (a->font == b->font) &&
           (a->alt_set == b->alt_set) && (a->field == b->field) && (a->fg == b->fg) &&
           (a->bg == b->bg) && (a->tdv_char == b->tdv_char) && (a->tdv_page == b->tdv_page);
}

/* The attribute byte's low four bits (README.md): F invisible, E a double-width row, else
   1 inverse, 2 low intensity, 4 underline, 8 blink. */
static unsigned attr_of(const RtCell *cell, bool double_width)
{
    if ((cell->attrs & (uint16_t)RT_ATTR_HIDDEN) != 0u)
    {
        return 0x0Fu;
    }
    if (double_width)
    {
        return 0x0Eu;
    }
    unsigned a = 0u;

    a |= ((cell->attrs & (uint16_t)RT_ATTR_REVERSE) != 0u) ? 0x01u : 0u;
    a |= ((cell->attrs & (uint16_t)RT_ATTR_DIM) != 0u) ? 0x02u : 0u;
    a |= ((cell->attrs & (uint16_t)RT_ATTR_UNDERLINE) != 0u) ? 0x04u : 0u;
    a |= ((cell->attrs & (uint16_t)RT_ATTR_BLINK) != 0u) ? 0x08u : 0u;
    return a;
}

/* The cells that differ from before, as the terminal stores them, row by row. */
static int changed_cells(const RtTerm *term, const RtCell before[25][80], const RtCell *blank,
                         SpecCell *out)
{
    int n = 0;

    for (int r = 0; (r < rt_term_rows(term)) && (r < 25); r++)
    {
        const RtCell *row = rt_term_row(term, r);
        const bool wide = rt_term_line_size(term, r) != RT_LINE_SINGLE;

        for (int c = 0; (c < rt_term_cols(term)) && (c < 80); c++)
        {
            if (same_cell(&row[c], &before[r][c]))
            {
                continue;
            }
            const bool cleared = same_cell(&row[c], blank);

            out[n] = (SpecCell){r, c, cleared ? 0u : row[c].tdv_char,
                                cleared ? 0u : (row[c].tdv_page | attr_of(&row[c], wide))};
            n++;
        }
    }
    return n;
}

/* The expected cells of a case, row by row as the generator lists them; -1 for a bad case. */
static int expected_cells(JsonValue cells, SpecCell *out)
{
    JsonValue cell;
    size_t at = 0u;
    int n = 0;

    while ((n < CELLS_MAX) && json_item(cells, &at, &cell))
    {
        char ch[8];
        char attr[8];

        member_text(cell, "char", ch, sizeof ch);
        member_text(cell, "attr", attr, sizeof attr);
        out[n] = (SpecCell){member_int(cell, "row"), member_int(cell, "col"),
                            (unsigned)strtoul(ch, NULL, 16), (unsigned)strtoul(attr, NULL, 16)};
        n++;
    }
    return n;
}

static int by_place(const void *a, const void *b)
{
    const SpecCell *x = a;
    const SpecCell *y = b;

    return ((x->row * 80) + x->col) - ((y->row * 80) + y->col);
}

/* The first difference of two cell lists as text; false when they are the same. */
static bool cells_differ(SpecCell *got, int got_n, SpecCell *want, int want_n, char *out,
                         size_t cap)
{
    qsort(got, (size_t)got_n, sizeof got[0], by_place);
    qsort(want, (size_t)want_n, sizeof want[0], by_place);
    for (int i = 0; (i < got_n) || (i < want_n); i++)
    {
        const SpecCell *g = (i < got_n) ? &got[i] : NULL;
        const SpecCell *w = (i < want_n) ? &want[i] : NULL;

        if ((g != NULL) && (w != NULL) && (g->row == w->row) && (g->col == w->col) &&
            (g->ch == w->ch) && (g->attr == w->attr))
        {
            continue;
        }
        (void)snprintf(out, cap,
                       "%d changed cells, must be %d; first difference: got %d,%d %02X/%02X, "
                       "must be %d,%d %02X/%02X",
                       got_n, want_n, (g != NULL) ? g->row : -1, (g != NULL) ? g->col : -1,
                       (g != NULL) ? g->ch : 0u, (g != NULL) ? g->attr : 0u,
                       (w != NULL) ? w->row : -1, (w != NULL) ? w->col : -1,
                       (w != NULL) ? w->ch : 0u, (w != NULL) ? w->attr : 0u);
        return true;
    }
    return false;
}

static void run_host_case(FileCount *count, JsonValue c)
{
    static RtCell s_before[25][80];
    static SpecCell s_got[CELLS_MAX];
    static SpecCell s_want[CELLS_MAX];
    static const uint8_t k_em = 0x19u;
    char id[ID_MAX];
    char state[4];
    char hex[HEX_MAX * 4u];
    uint8_t bytes[BYTES_MAX * 4u];
    char what[512];
    Sent sent = {0};
    JsonValue expected;
    JsonValue cells;
    JsonValue cursor;

    member_text(c, "id", id, sizeof id);
    member_text(c, "state", state, sizeof state);
    member_text(c, "hostBytes", hex, sizeof hex);
    start_case(count);
    const int n = bytes_of_hex(hex, bytes, sizeof bytes);

    if ((n < 0) || !json_member(c, "expected", &expected) ||
        !json_member(expected, "cells", &cells) || !json_member(expected, "cursor", &cursor))
    {
        fail(count, id, "the case can not be read");
        return;
    }
    const RtSwitches sw = switches_of(state[0]);
    const RtCallbacks cb = {.ctx = &sent, .send = on_send};
    RtTerm *term = rt_term_create(RT_MODEL_TDV2200, &sw, &cb);

    if (term == NULL)
    {
        fail(count, id, "no terminal (memory)");
        return;
    }
    rt_term_feed(term, &k_em, 1u);
    const RtCell blank = rt_term_row(term, 0)[0];

    for (int r = 0; r < 25; r++)
    {
        memcpy(s_before[r], rt_term_row(term, r), sizeof s_before[r]);
    }
    sent.length = 0u; /* what EM itself sent is not part of the case */
    rt_term_feed(term, bytes, (size_t)n);

    const int got_n = changed_cells(term, s_before, &blank, s_got);
    const int want_n = expected_cells(cells, s_want);

    if (cells_differ(s_got, got_n, s_want, want_n, what, sizeof what))
    {
        fail(count, id, what);
    }
    RtState st;
    JsonValue shown_v;
    bool shown = true;

    rt_term_state(term, &st);
    (void)(json_member(cursor, "shown", &shown_v) && json_bool(shown_v, &shown));
    if ((st.row != member_int(cursor, "row")) || (st.col != member_int(cursor, "col")) ||
        (st.cursor_visible != shown))
    {
        (void)snprintf(what, sizeof what, "cursor %d,%d %s, must be %d,%d %s", st.row, st.col,
                       st.cursor_visible ? "shown" : "hidden", member_int(cursor, "row"),
                       member_int(cursor, "col"), shown ? "shown" : "hidden");
        fail(count, id, what);
    }
    char want_sent[HEX_MAX];
    char got_sent[HEX_MAX];

    member_text(expected, "terminalSent", want_sent, sizeof want_sent);
    hex_of_bytes(sent.bytes, sent.length, got_sent, sizeof got_sent);
    if (strcmp(got_sent, want_sent) != 0)
    {
        (void)snprintf(what, sizeof what, "sent \"%.200s\", must be \"%.200s\"", got_sent,
                       want_sent);
        fail(count, id, what);
    }
    rt_term_destroy(term);
}

static void run_host(FileCount *count, JsonValue root)
{
    JsonValue cases;
    JsonValue c;
    size_t at = 0u;

    if (!json_member(root, "cases", &cases))
    {
        fail(count, "-", "no cases array");
        return;
    }
    while (json_item(cases, &at, &c))
    {
        run_host_case(count, c);
    }
}

/* ---- pc-keymap.json ---- */

/* RetroCore HostKey names (pc-keymap.json keyNames: Windows virtual-key names) as the library's
   RT_HOST_ codes, which are Windows virtual-key numbers (rt_keys.h). Letters and digits are
   their ASCII codes. -1 for a name not in this table. */
static int host_of(const char *name)
{
    static const struct
    {
        const char *name;
        int host;
    } k_names[] = {
        {"Back", RT_HOST_BACKSPACE}, {"Tab", RT_HOST_TAB},         {"Return", RT_HOST_RETURN},
        {"Escape", RT_HOST_ESCAPE},  {"Space", RT_HOST_SPACE},     {"PageUp", RT_HOST_PAGEUP},
        {"PageDown", RT_HOST_PAGEDOWN}, {"End", RT_HOST_END},      {"Home", RT_HOST_HOME},
        {"Left", RT_HOST_LEFT},      {"Up", RT_HOST_UP},           {"Right", RT_HOST_RIGHT},
        {"Down", RT_HOST_DOWN},      {"Insert", RT_HOST_INSERT},   {"Delete", RT_HOST_DELETE},
        {"CapsLock", RT_HOST_CAPS},  {"Subtract", RT_HOST_PAD_MINUS},
        {"Decimal", RT_HOST_PAD_PERIOD}, {"NumPadEnter", RT_HOST_PAD_ENTER},
        /* Windows SDK 10.0.26100.0 um/WinUser.h: VK_PAUSE, VK_LWIN, VK_SCROLL, VK_OEM_PLUS,
           VK_OEM_COMMA, VK_OEM_MINUS, VK_OEM_PERIOD. */
        {"Pause", 0x13},             {"LWin", 0x5B},               {"Scroll", 0x91},
        {"OemPlus", 0xBB},           {"OemComma", 0xBC},           {"OemMinus", 0xBD},
        {"OemPeriod", 0xBE},
        /* The Nordic keys by their place on the keyboard: RetroCore HostKey.cs names each by
           its position and EvdevKeyMap.cs gives its Linux key (26, 27, 39, 40, 43, 41, 86); the
           Windows key at that place is the WinUser.h VK_OEM_ one its US comment names. */
        {"NordicAA", 0xDB},          {"NordicDiaeresis", 0xDD},    {"NordicAE", 0xBA},
        {"NordicOE", 0xDE},          {"NordicAposAsterisk", 0xDC}, {"NordicPipeSection", 0xC0},
        {"NordicLessGreater", 0xE2},
    };
    char first[32];
    const size_t cut = strcspn(name, "/"); /* "PageUp/Prior": the first name */

    (void)snprintf(first, sizeof first, "%.*s", (int)cut, name);
    for (size_t i = 0u; i < (sizeof k_names / sizeof k_names[0]); i++)
    {
        if (strcmp(first, k_names[i].name) == 0)
        {
            return k_names[i].host;
        }
    }
    if ((strlen(first) == 1u) && (first[0] >= 'A') && (first[0] <= 'Z'))
    {
        return first[0];
    }
    if ((strlen(first) == 2u) && (first[0] == 'D') && (first[1] >= '0') && (first[1] <= '9'))
    {
        return first[1]; /* D0 to D9: the digit keys */
    }
    if ((strncmp(first, "NumPad", 6u) == 0) && (first[6] >= '0') && (first[6] <= '9') &&
        (first[7] == '\0'))
    {
        return RT_HOST_PAD_0 + (first[6] - '0');
    }
    if ((first[0] == 'F') && (atoi(&first[1]) >= 1) && (atoi(&first[1]) <= 24))
    {
        return RT_HOST_F1 + (atoi(&first[1]) - 1);
    }
    return -1;
}

/* The bytes of a PC key that is pressed, in both set-up states, against the bytes the spec's
   keys.json measured for the 4580 key it stands for: the owner's decisions of 2026-12-11 (Tab,
   Ctrl+Tab, Backspace, Left). The map's own cases only compare which key is pressed. */
static int check_pc_bytes(void)
{
    static const struct
    {
        const char *id;
        int host;
        unsigned mods;
        bool extended;
        const char *want;
    } k_cases[] = {
        {"Tab/A", RT_HOST_TAB, 0u, false, "09"}, /* A49 */
        {"Tab/B", RT_HOST_TAB, 0u, true, "1B 5B 34 30 5F"},
        {"Shift+Tab/B", RT_HOST_TAB, RT_MOD_SHIFT, true, "1B 5B 34 31 5F"},
        {"Ctrl+Tab/A", RT_HOST_TAB, RT_MOD_CTRL, false, "09"}, /* F47 */
        {"Ctrl+Tab/B", RT_HOST_TAB, RT_MOD_CTRL, true, "1B 5B 31 36 5F"},
        {"Ctrl+Shift+Tab/B", RT_HOST_TAB, (unsigned)RT_MOD_CTRL | (unsigned)RT_MOD_SHIFT, true,
         "1B 5B 31 37 5F"},
        {"Back/A", RT_HOST_BACKSPACE, 0u, false, "7F"}, /* E14 */
        {"Back/B", RT_HOST_BACKSPACE, 0u, true, "7F"},
        {"Left/A", RT_HOST_LEFT, 0u, false, "08"}, /* B47 */
        {"Left/B", RT_HOST_LEFT, 0u, true, "08"},
    };
    const int count = (int)(sizeof k_cases / sizeof k_cases[0]);
    int failed = 0;

    for (int i = 0; i < count; i++)
    {
        uint8_t bytes[64];
        char got[HEX_MAX];
        const RtKeyModes modes = {.extended = k_cases[i].extended, .language = RT_LANG_NORWEGIAN};
        const RtKeyPress press =
            rt_keys_tdv_host(k_cases[i].host, k_cases[i].mods, &modes, bytes, sizeof bytes);

        hex_of_bytes(bytes, (press.bytes > 0) ? (size_t)press.bytes : 0u, got, sizeof got);
        if (strcmp(got, k_cases[i].want) != 0)
        {
            printf("FAIL PC key %s: sent \"%s\", must be \"%s\"\n", k_cases[i].id, got,
                   k_cases[i].want);
            failed++;
        }
    }
    printf("%-20s %5d run, %5d passed, %5d failed\n", "PC key bytes", count, count - failed,
           failed);
    return failed;
}

static void run_pc_case(FileCount *count, JsonValue k)
{
    char pc_key[48];
    char pc_mods[16];
    char position[16];
    char id[ID_MAX];
    char what[256];
    uint8_t bytes[64];

    member_text(k, "pcKey", pc_key, sizeof pc_key);
    member_text(k, "pcModifiers", pc_mods, sizeof pc_mods);
    member_text(k, "position", position, sizeof position);
    (void)snprintf(id, sizeof id, "%s%s%s", pc_mods, (pc_mods[0] != '\0') ? "+" : "", pc_key);
    start_case(count);
    const int host = host_of(pc_key);
    const int want = rt_keys_find_grid(position);

    if (host < 0)
    {
        fail(count, id, "the PC key name is not one the test knows (host_of)");
        return;
    }
    if (want < 0)
    {
        fail(count, id, "the library has no key at the map's position");
        return;
    }
    int got = RT_KEYS_E_UNKNOWN;

    if (strcmp(pc_mods, "Alt") == 0)
    {
        got = rt_keys_find_alt(host, false);
    }
    else
    {
        const unsigned mods = (strcmp(pc_mods, "Ctrl") == 0) ? (unsigned)RT_MOD_CTRL : 0u;
        const RtKeyModes modes = {.extended = true, .language = RT_LANG_NORWEGIAN};
        const RtKeyPress press = rt_keys_tdv_host(host, mods, &modes, bytes, sizeof bytes);

        got = press.key;
    }
    if (got != want)
    {
        const RtKeyInfo *info = (got >= 0) ? rt_keys_info(got) : NULL;

        (void)snprintf(what, sizeof what, "presses %s, must be %s",
                       (info != NULL) ? info->grid : "no key", position);
        fail(count, id, what);
    }
}

static void run_pc(FileCount *count, JsonValue root)
{
    JsonValue keys;
    JsonValue k;
    size_t at = 0u;

    if (!json_member(root, "keys", &keys))
    {
        fail(count, "-", "no keys array");
        return;
    }
    while (json_item(keys, &at, &k))
    {
        run_pc_case(count, k);
    }
}

/* One file: read, parse, run; its counts printed. */
static void run_file(FileCount *count, void (*run)(FileCount *, JsonValue))
{
    size_t length = 0u;
    char *text = read_file(count->name, &length);
    JsonValue root;

    if ((text == NULL) || !json_parse(text, length, &root))
    {
        fail(count, "-", "the file can not be read as JSON");
        free(text);
        return;
    }
    run(count, root);
    free(text);
}

int main(void)
{
    FileCount files[3] = {{"keys.json", 0, 0, false},
                          {"host-sequences.json", 0, 0, false},
                          {"pc-keymap.json", 0, 0, false}};

    /* The spec's map has the Windows key as FUNK, as on the board (windowsKeyRule). */
    rt_keys_set_windows_key(true);
    int failed = 0;

    run_file(&files[0], run_keys);
    run_file(&files[1], run_host);
    run_file(&files[2], run_pc);
    printf("\n");
    for (int i = 0; i < 3; i++)
    {
        printf("%-20s %5d run, %5d passed, %5d failed\n", files[i].name, files[i].run,
               files[i].run - files[i].failed, files[i].failed);
        failed += files[i].failed;
    }
    failed += check_pc_bytes();
    for (size_t i = 0u; i < (sizeof s_differs / sizeof s_differs[0]); i++)
    {
        printf("differs on purpose: %s %s\n", s_differs[i].id,
               s_differs[i].seen ? "(still differs)" : "PASSES NOW: take it off the list");
        failed += s_differs[i].seen ? 0 : 1;
    }
    return (failed == 0) ? 0 : 1;
}

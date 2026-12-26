/*
 * test_tdv.c - the TDV 2200/9 against its manuals; the section is named at each test.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "retroterm/rt_keys.h"
#include "retroterm/rt_render.h"
#include "retroterm/rt_screen.h"
#include "retroterm/rt_vkeyboard.h"
#include "test_support.h"

static const RtSwitches k_wrap = {.end_wrap = true, .extended = true, .grm = RT_GRM_SGR};

/* "Who are you" (ESC Z, CSI c, CSI 0 c): the real 9 S gives no answer (host-sequences.json
   B-esc-Z, B-csi-c, B-csi-0c); with the switch answers_who it answers as a VT100 does, for vttest
   (Ronny, 12 December 2026). */
static void test_who_are_you(void)
{
    static const RtSwitches k_answers = {.extended = true, .grm = RT_GRM_SGR, .answers_who = true};
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "\x1bZ\x1b[c\x1b[0c");
    CHECK_STR(f.sent, "");
    close_fixture(&f);
    f = open_fixture(RT_MODEL_TDV2200, &k_answers);
    put(&f, "\x1bZ\x1b[c");
    CHECK_STR(f.sent, "\x1b[?1;2c\x1b[?1;2c");
    close_fixture(&f);
}

/* ESC P T A ESC \ and ESC P T C ESC \ (read the cell at the cursor): the real 9 S answers nothing
   and changes nothing. U32 8C72 reads the cell, then waits for ESC with 21F1, which only ordinary
   characters reach, so the check at 8C8D always fails and the digits (8B8C) are never sent.
   Measured 23 December 2026 on the firmware in RetroCore (Tdv2200ReadCellTests). */
static void test_read_cell(void)
{
    static const RtSwitches k_extended = {.extended = true, .grm = RT_GRM_SGR};
    Fixture f = open_fixture(RT_MODEL_TDV2200, &k_extended);

    int next_before;

    put(&f, "Q\b");
    next_before = (int)rt_cell_unicode(&rt_term_row(f.t, 0)[1]);
    put(&f, "\x1bPTA\x1b\\\x1bPTC\x1b\\");
    CHECK_STR(f.sent, "");
    CHECK_INT((int)rt_cell_unicode(&rt_term_row(f.t, 0)[0]), 0x51); /* Q */
    CHECK_INT((int)rt_cell_unicode(&rt_term_row(f.t, 0)[1]), next_before);
    close_fixture(&f);
}

/* Margin bell: rings once, on the 72nd character of a single-width line; CSI 54 h stops it and
   CSI 54 l brings it back. Measured on the TDV 2200/9 S firmware on 23 December 2026 (RetroCore
   Tdv2200MarginBellTests); 2215 8.7.1 mode 54 MB, RM on, SM off. */
static int margin_rings(Fixture *f, char *at, size_t cap)
{
    size_t used = 0u;

    at[0] = 0;
    for (int n = 1; n <= 80; n++)
    {
        const int before = f->bells;

        put(f, "a");
        if ((f->bells != before) && (used + 4u < cap))
        {
            used += (size_t)snprintf(at + used, cap - used, "%d ", n);
        }
    }
    return (int)used;
}

static void test_margin_bell(void)
{
    static const RtSwitches k_extended = {.extended = true, .grm = RT_GRM_SGR};
    char at[64];
    Fixture f = open_fixture(RT_MODEL_TDV2200, &k_extended);

    (void)margin_rings(&f, at, sizeof at);
    CHECK_STR(at, "72 ");
    put(&f, "\x1b[54h\r\n");
    (void)margin_rings(&f, at, sizeof at);
    CHECK_STR(at, "");
    put(&f, "\x1b[54l\r\n");
    (void)margin_rings(&f, at, sizeof at);
    CHECK_STR(at, "72 ");
    close_fixture(&f);
}

/* Mode 53, Key Click: RM is ON and SM is OFF (2215 8.7.1). A TDV 2200 starts Off: a fresh 9 S
   terminal unpacks 5F14 as 01, and the menu order is "On, Off" (measured 23 December 2026, RetroCore
   Tdv2200DefaultSetupTests). The 2215 manual's "Key Click On" (5.3) is for the 2215 only. */
static void test_mode_53_key_click(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);
    RtState state;

    rt_term_state(f.t, &state);
    CHECK(!state.key_click);
    put(&f, "\x1b[53l");
    rt_term_state(f.t, &state);
    CHECK(state.key_click);
    put(&f, "\x1b[53h");
    rt_term_state(f.t, &state);
    CHECK(!state.key_click);
    close_fixture(&f);
}

/* The Bell set-up (5F16, On / Off) set to Off: BEL rings nothing (9 S firmware findings, 07 BEL:
   "bell ..., unless the Bell set-up says off") and neither does the margin bell (TDV 2215 manual 4.2.2:
   "In the OFF state the BEL code will be ignored, and the margin bell will be disabled regardless of
   the Margin Bell Switch setting"). */
static void test_bell_setup_off(void)
{
    /* The defaults with only the Bell set-up changed: all switches zero is TDV 2115 operation
       (Extended Control off), which rings no BEL either, so this check would pass for the
       wrong reason. */
    RtSwitches bell_off = rt_term_default_switches(RT_MODEL_TDV2200);
    char at[64];

    bell_off.bell_off = true;
    Fixture f = open_fixture(RT_MODEL_TDV2200, &bell_off);

    put(&f, "\x07");
    CHECK_INT(f.bells, 0);
    (void)margin_rings(&f, at, sizeof at);
    CHECK_STR(at, "");
    close_fixture(&f);

    f = open_fixture(RT_MODEL_TDV2200, NULL);
    put(&f, "\x07");
    CHECK_INT(f.bells, 1); /* On, the default */
    close_fixture(&f);
}

/* CSI i prints the screen (U93 3526, U32 9923): CR, then each row and CR LF. With no printer
   the terminal reads no host bytes until CLEAR, as the real one waits on its printer. */
static void test_print_screen(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "AB\x1b[i*");
    CHECK_ROW(&f, 0, "AB"); /* no printer: the * waits */
    rt_term_clear_key(f.t);
    CHECK_ROW(&f, 0, "AB*");
    close_fixture(&f);
}

/* A printer that takes everything, for the print-screen tests below. */
typedef struct
{
    uint8_t bytes[4096];
    size_t length;
} Paper;

static bool paper_take(void *ctx, const uint8_t *data, size_t length)
{
    Paper *paper = ctx;

    if ((paper->length + length) > sizeof paper->bytes)
    {
        return false;
    }
    memcpy(&paper->bytes[paper->length], data, length);
    paper->length += length;
    return true;
}

/* Feed text to a terminal with that printer and give what was printed. */
static void print_screen_of(const RtSwitches *sw, const char *text, Paper *paper)
{
    const RtCallbacks callbacks = {.ctx = paper, .print = paper_take};
    RtTerm *t = rt_term_create(RT_MODEL_TDV2200, sw, &callbacks);

    paper->length = 0u;
    CHECK(t != NULL);
    if (t != NULL)
    {
        rt_term_feed(t, (const uint8_t *)text, strlen(text));
        rt_term_destroy(t);
    }
}

/* Add text to a NUL-ended text of size bytes; what does not fit is left off. */
static void add_text(char *text, size_t size, const char *more)
{
    size_t used = strlen(text);

    for (size_t i = 0u; (more[i] != '\0') && ((used + 1u) < size); i++)
    {
        text[used++] = more[i];
    }
    text[used] = '\0';
}

/*
 * CSI 5 i, relay to the printer: "data received from line transfers directly to printer without
 * affecting screen", CSI 4 i stops it (TDV 2215 manual 8.7, MC, the same text as the TDV 2115 manual;
 * 9 S firmware findings: "5 printer relay until exactly ESC [ 4 i"). The ESC [ 4 i is not printed and
 * a part of it that does not go on to match is printed (2215 firmware read, ghidra-command-lists.md,
 * printer_passthrough_byte 35AE), as RetroTerm's PrinterControllerFilter.
 */
static void test_printer_relay(void)
{
    static Paper paper;
    const RtCallbacks callbacks = {.ctx = &paper, .print = paper_take};
    RtTerm *t = rt_term_create(RT_MODEL_TDV2200, NULL, &callbacks);
    static const char k_in[] = "\x1b[5iAB\x1b[1;5H\x1b[x\x1b[4iC";
    static const char k_paper[] = "AB\x1b[1;5H\x1b[x";
    char got[64];

    paper.length = 0u;
    CHECK(t != NULL);
    if (t == NULL)
    {
        return;
    }
    rt_term_feed(t, (const uint8_t *)k_in, sizeof k_in - 1u);
    memcpy(got, paper.bytes, paper.length);
    got[paper.length] = '\0';
    CHECK_STR(got, k_paper);
    CHECK(rt_cell_unicode(&rt_term_row(t, 0)[0]) == 0x43u); /* C, on the screen, at column 1 */
    CHECK(rt_cell_unicode(&rt_term_row(t, 0)[1]) == 0x20u); /* nothing relayed reached the screen */
    CHECK(rt_cell_unicode(&rt_term_row(t, 0)[4]) == 0x20u);
    rt_term_destroy(t);
}

/* The bytes printed for a screen whose row 1 is "first" and every other row is empty. */
static void check_paper(const Paper *paper, const char *before, const char *first,
                        const char *after, int line)
{
    char want[4096] = "";
    char got[4096];

    add_text(want, sizeof want, before);
    add_text(want, sizeof want, "\r");
    add_text(want, sizeof want, first);
    for (int row = 0; row < 25; row++)
    {
        add_text(want, sizeof want, "\r\n");
    }
    add_text(want, sizeof want, after);
    memcpy(got, paper->bytes, paper->length);
    got[paper->length] = '\0';
    check_str(got, want, line);
}

/*
 * CSI 72 h and l, the Printer Form-feed set-up (5F2F: None, Before, After, Both; table 91BA, 9 S
 * firmware findings). Like every mode of that table with more than two choices, SM steps one choice
 * up and stays at the last, RM goes back to the first (2215 8.7 SM; measured for 61 and 62 on the
 * 9 S on 23 December 2026, docs/spec/TDV1200/ROM/measured-open-cases-2026-12-23.txt in the RetroTerm
 * repository). Print screen sends FF before when bit 0 is set and after when bit 1 is (U32 9923).
 */
static void test_mode_72_printer_form_feed(void)
{
    static const char *const k_steps[] = {
        "first\x1b[72h\x1b[i",
        "first\x1b[72h\x1b[72h\x1b[i",
        "first\x1b[72h\x1b[72h\x1b[72h\x1b[i",
        "first\x1b[72h\x1b[72h\x1b[72h\x1b[72h\x1b[i",
        "first\x1b[72h\x1b[72h\x1b[72l\x1b[i",
    };
    static const char *const k_before[] = {"\f", "", "\f", "\f", ""};
    static const char *const k_after[] = {"", "\f", "\f", "\f", ""};
    static Paper paper;

    for (size_t i = 0u; i < (sizeof k_steps / sizeof k_steps[0]); i++)
    {
        print_screen_of(NULL, k_steps[i], &paper);
        check_paper(&paper, k_before[i], "first", k_after[i], __LINE__);
    }
}

/*
 * Mode 69, Printer Mode (5F28: Local/Rem., Remote, Log; CSI 69 h steps, table 91BA). In LOG, LF, CR with
 * the CRLF set-up and FF print the cursor's row before they move (U93 257F, 25A8, 259A call U32 9587,
 * which calls 9918: the row with print screen's cell rules, then CR LF; read 23 December 2026), and
 * every CSI i is ignored (U93 3BAC, 5F28 = 2), CSI 5 i too (TDV 2115 manual, MC: "The command will be
 * ignored in the LOG mode"). 2215 4.2.14: "data will be transferred to the printer on a line-by-line
 * basis. The printing is started when the cursor advances to the next line."
 */
static void test_mode_69_printer_log(void)
{
    static Paper paper;
    char got[256];

    print_screen_of(NULL, "\x1b[69h\x1b[69hfirst\r\nsecond\x1b[i\x1b[5iZ\x0c", &paper);
    memcpy(got, paper.bytes, paper.length);
    got[paper.length] = '\0';
    CHECK_STR(got, "first\r\nsecondZ\r\n");

    /* Remote (one step) and Local/Rem. (RM) print nothing line by line. */
    print_screen_of(NULL, "\x1b[69hfirst\r\n", &paper);
    CHECK_INT((int)paper.length, 0);
    print_screen_of(NULL, "\x1b[69h\x1b[69h\x1b[69lfirst\r\n", &paper);
    CHECK_INT((int)paper.length, 0);
}

/*
 * What print screen sends, U32 9923 (read in the ROM, 22 December 2026; firmware findings
 * "Printing the screen"): a form feed first when bit 0 of Printer Form-feed (5F2F) is set, CR,
 * each of rows 1 to 25 and CR LF, a form feed last when bit 1 is set (993E). Per cell (994F-9989):
 * a cell whose stored attribute byte has top bits 2 or 3, or low six bits 0Fh (an attribute
 * mark), is a blank; with top bits 0 a character below 21h or from 80h up is a blank; blanks are
 * sent as spaces only before the next printed character (99A7), so none end a row.
 */
static void test_print_screen_bytes(void)
{
    RtSwitches before = rt_term_default_switches(RT_MODEL_TDV2200);
    RtSwitches both = before;
    RtSwitches attr = before;
    Paper paper;

    attr.grm = RT_GRM_ATTR;

    before.printer_form_feed = 1u;
    both.printer_form_feed = 3u;

    print_screen_of(NULL, "AB  C\x1b[H\x1b[i", &paper);
    check_paper(&paper, "", "AB  C", "", __LINE__);
    print_screen_of(&before, "A\x1b[i", &paper);
    check_paper(&paper, "\f", "A", "", __LINE__);
    print_screen_of(&both, "A\x1b[i", &paper);
    check_paper(&paper, "\f", "A", "\f", __LINE__);
    /* an attribute mark (SO Y SI, stored 14/0F) prints as a blank; the cleared cells between
       A and B (stored 00) too */
    print_screen_of(&attr, "A\x0eY\x0f" "B\x1b[1;6HC\x1b[i", &paper);
    check_paper(&paper, "", "A B  C", "", __LINE__);
    /* a national position is stored on page 1 (attribute 40h) and goes through the printer
       table 9A16 (99E6): with Norwegian (national column 0) [ is stored 02 and printed 5B */
    print_screen_of(NULL, "\x1b%N[x]\x1b[i", &paper);
    check_paper(&paper, "", "[x]", "", __LINE__);
}

/* The stored bytes of the cell at row 1, column col. */
static void check_national_cell(const Fixture *f, int col, uint8_t stored, int line)
{
    const RtCell *cell = &rt_term_row(f->t, 0)[col];

    check_int(cell->tdv_char, stored, line, "stored character");
    check_int(cell->tdv_page, 0x40, line, "stored attribute");
}

/*
 * CSI n U, U93 34F0 (read in the ROM, 22 December 2026; firmware findings CSI table): 20 puts
 * back the set-up choice (5F36), 1 to 16 choose national column n - 1 (RAM 5821), 17 and up
 * are dropped. A national position (# $ % & ' @ [ \ ] ^ _ ` { | } ~, 2B2C) is stored on page 1
 * as the table at 2A2C gives it for the column. How the cell is drawn is not changed here.
 */
static void test_national_set(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "["); /* the set-up choice: USASCII, column 4 */
    check_national_cell(&f, 0, 0x2Du, __LINE__);
    put(&f, "\x1b[1U["); /* Norwegian, column 0 */
    check_national_cell(&f, 1, 0x02u, __LINE__);
    put(&f, "\x1b[3U["); /* Swedish, column 2 */
    check_national_cell(&f, 2, 0x0Bu, __LINE__);
    put(&f, "\x1b[17U["); /* dropped: still Swedish */
    check_national_cell(&f, 3, 0x0Bu, __LINE__);
    put(&f, "\x1b[12U\\"); /* Icelandic, column 11 */
    check_national_cell(&f, 4, 0x76u, __LINE__);
    put(&f, "\x1b[16U~"); /* column 15: the table holds 00 */
    check_national_cell(&f, 5, 0x00u, __LINE__);
    put(&f, "\x1b[20U["); /* back to the set-up choice */
    check_national_cell(&f, 6, 0x2Du, __LINE__);
    CHECK_INT(f.unhandled, 0);
    close_fixture(&f);
}

/* The printer reads its table 9A16 by the national column of CSI n U too (99E6): Swedish [
   is stored 0B and printed 5B; Icelandic \ is stored 76h and printed as a backslash (9A08). */
static void test_national_set_printed(void)
{
    Paper paper;

    print_screen_of(NULL, "\x1b[3U[\x1b[i", &paper);
    check_paper(&paper, "", "[", "", __LINE__);
    print_screen_of(NULL, "\x1b[12U\\\x1b[i", &paper);
    check_paper(&paper, "", "\\", "", __LINE__);
}

/* Parameters reach the limits of 2215 7.9.3; the screen is 80 x 25 (2215 9). */
static void test_size(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    CHECK_INT(rt_term_rows(f.t), 25);
    CHECK_INT(rt_term_cols(f.t), 80);
    CHECK(rt_term_row(f.t, 25) == NULL);
    put(&f, "\x1b[25;80HX");
    CHECK_CELL(&f, 24, 79, 'X', 0);
    close_fixture(&f);
}

/* 2215 4.2.7: STOP overwrites the last position. */
static void test_end_of_line_stop(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "\x1b[1;80HABC");
    CHECK_CURSOR(&f, 0, 79);
    CHECK_CELL(&f, 0, 79, 'C', 0);
    CHECK_CELL(&f, 1, 0, ' ', 0);
    close_fixture(&f);
}

/* 2215 4.2.7 and 4.2.8: WRAP moves at once, and rolls from the bottom line. */
static void test_end_of_line_wrap(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, &k_wrap);

    put(&f, "\x1b[1;80HA");
    CHECK_CURSOR(&f, 1, 0);
    put(&f, "\x1b[25;80HB");
    CHECK_CURSOR(&f, 24, 0);
    CHECK_CELL(&f, 23, 79, 'B', 0);
    CHECK_INT(f.lines_off, 1);
    put(&f, "\x1b[47h\x1b[25;80HCD");
    CHECK_CURSOR(&f, 24, 79);
    CHECK_CELL(&f, 24, 79, 'D', 0);
    CHECK_INT(f.lines_off, 1);
    close_fixture(&f);
}

/* 2215 8.4: the C0 codes. */
static void test_control_codes(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "ABC\x08\x08");
    CHECK_CURSOR(&f, 0, 1);
    put(&f, "\x18");
    CHECK_CURSOR(&f, 0, 2);
    put(&f, "\x0b\x0b\x1c");
    CHECK_CURSOR(&f, 1, 2);
    put(&f, "\x1c\x1c\x1c");
    CHECK_CURSOR(&f, 0, 2);
    put(&f, "\x0aZ\x04");
    CHECK_CURSOR(&f, 1, 0);
    CHECK_ROW(&f, 1, "");
    put(&f, "\x1b[25;1HQ\x0b\x0b");
    CHECK_CURSOR(&f, 24, 1);
    CHECK_ROW(&f, 24, "Q");
    put(&f, "\x0c");
    CHECK_ROW(&f, 23, "Q");
    CHECK_CURSOR(&f, 24, 1);
    put(&f, "\x17\x17");
    CHECK_ROW(&f, 24, "");
    CHECK_CURSOR(&f, 24, 1);
    put(&f, "\x1d");
    CHECK_CURSOR(&f, 0, 0);
    put(&f, "text\x19");
    CHECK_ROW(&f, 0, "");
    CHECK_CURSOR(&f, 0, 0);
    put(&f, "\x07");
    CHECK_INT(f.bells, 1);
    close_fixture(&f);
}

/* 2215 4.2.8: PAGE does not roll on LF; ROLL does. */
static void test_roll_and_page(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "top\x1b[25;1H\x0a");
    CHECK_ROW(&f, 0, "");
    put(&f, "\x1b[47h\x1b[1;1Htop\x1b[25;1H\x0a");
    CHECK_ROW(&f, 0, "top");
    CHECK_CURSOR(&f, 24, 0);
    close_fixture(&f);
}

/* 2215 4.2.5 and 4.2.6. */
static void test_return_and_begin_wrap(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "ab\r");
    CHECK_CURSOR(&f, 0, 0);
    put(&f, "\x08");
    CHECK_CURSOR(&f, 0, 0);
    put(&f, "\x1b[32hab\r");
    CHECK_CURSOR(&f, 1, 0);
    put(&f, "\x1b[31h\x08");
    CHECK_CURSOR(&f, 0, 79);
    close_fixture(&f);
}

/* 2215 8.4 and 7.9.1: DLE takes two binary bytes, also ESC and NUL, and has a range. */
static void test_cursor_load(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put_bytes(&f, "\x10\x05\x1b", 3);
    CHECK_CURSOR(&f, 5, 27);
    put_bytes(&f, "\x10\x00\x00", 3);
    CHECK_CURSOR(&f, 0, 0);
    put_bytes(&f, "\x10\x19\x00", 3);
    CHECK_CURSOR(&f, 0, 0);
    put_bytes(&f, "\x10\x00\x50", 3);
    CHECK_CURSOR(&f, 0, 0);
    CHECK_INT(f.unhandled, 2);
    put_bytes(&f, "\x10\x18", 2);
    put_bytes(&f, "\x4f", 1);
    CHECK_CURSOR(&f, 24, 79);
    close_fixture(&f);
}

/* 2215 8.4 and 4.2.10: lamps L1 to L3; video. CSI ? A, B, C as the C# emulator. */
static void test_lamps(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);
    RtState state;

    put(&f, "\x05\x06\x15");
    CHECK_INT(rt_term_lamp(f.t, 0), RT_LAMP_ON);
    CHECK_INT(rt_term_lamp(f.t, 2), RT_LAMP_ON);
    CHECK_INT(rt_term_lamp(f.t, 3), RT_LAMP_OFF);
    put(&f, "\x16");
    CHECK_INT(rt_term_lamp(f.t, 0), RT_LAMP_OFF);
    put(&f, "\x1b[?2;4B\x1b[?3C");
    CHECK_INT(rt_term_lamp(f.t, 1), RT_LAMP_ON);
    CHECK_INT(rt_term_lamp(f.t, 3), RT_LAMP_ON);
    CHECK_INT(rt_term_lamp(f.t, 2), RT_LAMP_BLINK);
    put(&f, "\x1b[?2A");
    CHECK_INT(rt_term_lamp(f.t, 1), RT_LAMP_OFF);
    CHECK_INT(rt_term_lamp(f.t, 2), RT_LAMP_BLINK);
    put(&f, "\x1b[?B");
    CHECK_INT(rt_term_lamp(f.t, 0), RT_LAMP_ON);
    CHECK_INT(rt_term_lamp(f.t, 3), RT_LAMP_ON);
    put(&f, "\x1b[?C");
    CHECK_INT(rt_term_lamp(f.t, 2), RT_LAMP_BLINK);
    put(&f, "\x1b[?A\x1b[?5B");
    CHECK_INT(rt_term_lamp(f.t, 2), RT_LAMP_OFF);
    CHECK_INT(f.unhandled, 0);
    put(&f, "\x1b[61h\x05\x16");
    CHECK_INT(rt_term_lamp(f.t, 0), RT_LAMP_ON);
    rt_term_clear_key(f.t);
    CHECK_INT(rt_term_lamp(f.t, 0), RT_LAMP_OFF);
    put(&f, "\x1b[?1B\x1b[?2C");
    CHECK_INT(rt_term_lamp(f.t, 0), RT_LAMP_ON);
    CHECK_INT(rt_term_lamp(f.t, 1), RT_LAMP_BLINK);
    put(&f, "\x1b[?0A\x02");
    CHECK_INT(rt_term_lamp(f.t, 1), RT_LAMP_OFF);
    rt_term_state(f.t, &state);
    CHECK(!state.video_on);
    put(&f, "\x03");
    rt_term_state(f.t, &state);
    CHECK(state.video_on);
    close_fixture(&f);
}

/* 2215 8.7 and 7.9.3: accepted renditions and combinations only. */
static void test_sgr(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "\x1b[2;4;7mA\x1b[4mB\x1b[0;5;7mC\x1b[mD");
    CHECK_CELL(&f, 0, 0, 'A', RT_ATTR_DIM | RT_ATTR_UNDERLINE | RT_ATTR_REVERSE);
    CHECK_CELL(&f, 0, 1, 'B', RT_ATTR_UNDERLINE);
    CHECK_CELL(&f, 0, 2, 'C', RT_ATTR_BLINK | RT_ATTR_REVERSE);
    CHECK_CELL(&f, 0, 3, 'D', 0);
    CHECK_INT(f.unhandled, 0);
    put(&f, "\x1b[7m\x1b[2;4;5mE\x1b[1mF\x1b[31;4mG\x1b[8mH");
    CHECK_CELL(&f, 0, 4, 'E', RT_ATTR_REVERSE);
    CHECK_CELL(&f, 0, 5, 'F', RT_ATTR_REVERSE);
    CHECK_CELL(&f, 0, 6, 'G', RT_ATTR_UNDERLINE);
    CHECK_CELL(&f, 0, 7, 'H', RT_ATTR_HIDDEN);
    CHECK_INT(f.unhandled, 3);
    put(&f, "\x1b[50m\x1b[1;1HX\x1b[0mY");
    CHECK_CELL(&f, 0, 0, 'X', RT_ATTR_DIM | RT_ATTR_UNDERLINE | RT_ATTR_REVERSE);
    CHECK_CELL(&f, 0, 1, 'Y', 0);
    close_fixture(&f);
}

/* 2215 4.2.3 and 4.2.4: SO and SI underline, UR picks the rendition. */
static void test_underline_mode(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "lost\x1b[62l\x1b[62h\x1b[1;1HA\x0e"
            "B\x0f"
            "C");
    CHECK_ROW(&f, 0, "ABC");
    CHECK_CELL(&f, 0, 0, 'A', 0);
    CHECK_CELL(&f, 0, 1, 'B', RT_ATTR_UNDERLINE);
    CHECK_CELL(&f, 0, 2, 'C', 0);
    put(&f, "\x1b[56;56h\x0e"
            "D\x0f");
    CHECK_CELL(&f, 0, 3, 'D', RT_ATTR_REVERSE);
    put(&f, "\x1b[7mE");
    CHECK_CELL(&f, 0, 4, 'E', 0);
    close_fixture(&f);
}

/* 2215 4.2.3, figure 4.1, and 7.6.2: attribute characters. */
static void test_attribute_mode(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "\x1b[62l\x1b[1;1HA\x0e"
            "A\x0f"
            "BC\x1b[3;1H\x0eq\x0f");
    CHECK_CELL(&f, 0, 0, 'A', 0);
    CHECK_CELL(&f, 0, 1, ' ', RT_ATTR_REVERSE);
    CHECK_CELL(&f, 0, 2, 'B', RT_ATTR_REVERSE);
    CHECK_CELL(&f, 1, 79, ' ', RT_ATTR_REVERSE);
    CHECK_CELL(&f, 2, 0, ' ', 0);
    CHECK_CURSOR(&f, 2, 1);
    put(&f, "\x1b[1;1H\x1b[K");
    CHECK_ROW(&f, 0, "  BC");
    CHECK_CELL(&f, 0, 2, 'B', RT_ATTR_REVERSE);
    put(&f, "\x1b[L\x1b[M");
    CHECK_CELL(&f, 0, 2, 'B', RT_ATTR_REVERSE);
    put(&f, "\x1b[1;2HX");
    CHECK_CELL(&f, 0, 2, 'B', 0);
    put(&f, "\x0e\x0f\x1b[1;1H\x0e"
            "a\x1d"
            "Q\x1b\x0f");
    CHECK_CELL(&f, 0, 0, ' ', RT_ATTR_UNDERLINE);
    close_fixture(&f);
}

/* 2215 3.1, 7.9.2 and 7.9.3: 2115 operation, and ESC Q back. */
static void test_extended_control(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);
    RtState state;

    put(&f, "X\x1b[66l");
    rt_term_state(f.t, &state);
    CHECK(!state.extended);
    CHECK_INT(state.grm, RT_GRM_ATTR);
    CHECK_ROW(&f, 0, "");
    put(&f, "\x1d\x1b[2J");
    CHECK_ROW(&f, 0, "[2J");
    put(&f, "\x1bQ\x1b[2J");
    rt_term_state(f.t, &state);
    CHECK(state.extended);
    CHECK_ROW(&f, 0, "");
    close_fixture(&f);
}

/* Mode 68: block or line cursor. Measured
 * (src/shared/spec/tdv2200/font/png/cursor-block-on-A-phase-*.png and
 * cursor-line-on-A-phase-*.png): the block does not blink, the line does. */
static void test_cursor_type(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);
    static RtScreen screen;
    RtState state;

    rt_term_state(f.t, &state);
    CHECK_INT(state.cursor_style, RT_CURSOR_BLOCK);
    (void)rt_term_copy(f.t, &screen);
    CHECK(rt_render_next(&screen, 0u) == UINT32_MAX); /* nothing blinks */
    put(&f, "\x1b[68l");
    rt_term_state(f.t, &state);
    CHECK_INT(state.cursor_style, RT_CURSOR_BLINK_UNDERLINE);
    (void)rt_term_copy(f.t, &screen);
    CHECK(rt_render_next(&screen, 0u) <= 500u); /* the cursor changes within half a second */
    put(&f, "\x1b[68h");
    rt_term_state(f.t, &state);
    CHECK_INT(state.cursor_style, RT_CURSOR_BLOCK);
    close_fixture(&f);
}

/* 2215 8.7: editing; counts that are too large are ignored, except for lines. */
static void test_editing(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "ABCDEF\x1b[1;2H\x1b[2@");
    CHECK_ROW(&f, 0, "A  BCDEF");
    put(&f, "\x1b[2P");
    CHECK_ROW(&f, 0, "ABCDEF");
    put(&f, "\x1b[80P\x1b[80@");
    CHECK_ROW(&f, 0, "ABCDEF");
    CHECK_INT(f.unhandled, 2);
    put(&f, "\x1b[3X");
    CHECK_ROW(&f, 0, "A   EF");
    put(&f, "\x1b[1;80H\x1b[2XZ\x1b[2;1HY\x1b[1;80H\x1b[2X");
    CHECK_ROW(&f, 1, "");
    put(&f, "\x1b[1;1H1\x1b[2;1H2\x1b[3;1H3\x1b[2;1H\x1b[200L");
    CHECK_CELL(&f, 0, 0, '1', 0);
    CHECK_ROW(&f, 2, "");
    put(&f, "\x1b[1;1H\x1b[J\x1b[1;1H1\x1b[2;1H2\x1b[3;1H3\x1b[7h\x1b[2;1H\x1b[M");
    CHECK_ROW(&f, 0, "");
    CHECK_ROW(&f, 1, "1");
    CHECK_ROW(&f, 2, "3");
    put(&f, "\x1b[L");
    CHECK_ROW(&f, 0, "1");
    CHECK_ROW(&f, 1, "");
    CHECK_CURSOR(&f, 1, 0);
    put(&f, "\x1b[2;7H\x1b[L"); /* the column stays, measured (B-csi-4C) */
    CHECK_CURSOR(&f, 1, 6);
    put(&f, "\x1b[2;7H\x1b[M");
    CHECK_CURSOR(&f, 1, 6);
    put(&f, "\x1b[3J\x1b[3K");
    CHECK_INT(f.unhandled, 4);
    close_fixture(&f);
}

/* 2215 7.8: wide lines have 39 positions. */
static void test_wide_line(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "\x1b[7mA\x1b[1;50HB\x1b#6");
    CHECK_INT(rt_term_line_size(f.t, 0), RT_LINE_WIDE);
    CHECK_CURSOR(&f, 0, 38);
    CHECK_CELL(&f, 0, 0, 'A', 0);
    CHECK_CELL(&f, 0, 49, ' ', 0);
    put(&f, "\x1b[1;1HC\x1b[2;1HD");
    CHECK_CELL(&f, 0, 0, 'C', 0);
    CHECK_CELL(&f, 1, 0, 'D', RT_ATTR_REVERSE);
    put(&f, "\x1b[1;1H\x1b#5");
    CHECK_INT(rt_term_line_size(f.t, 0), RT_LINE_SINGLE);
    put(&f, "\x1b#6\x1b[2J");
    CHECK_INT(rt_term_line_size(f.t, 0), RT_LINE_SINGLE);
    close_fixture(&f);
}

/* 2215 8.5 and 8.7: tabulators. */
static void test_tabs(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    /* Measured on the TDV 2200/9 S (src/shared/spec/tdv2200/host-sequences.json, tab): every column
       is a stop at first; CSI 3 g clears them all and HT then goes to the last column; CSI 0 g
       (CSI g) clears the stop where the cursor is. ESC H is not a tab set on the TDV. */
    put(&f, "\t\t");
    CHECK_CURSOR(&f, 0, 2);
    put(&f, "\x1b[1;5H\x1b[g\x1b[1;4H\t");
    CHECK_CURSOR(&f, 0, 5);
    put(&f, "\x1b[Z\x1b[Z"); /* 5 to 3 (4 is cleared), then 2 */
    CHECK_CURSOR(&f, 0, 2);
    put(&f, "\x1b[3g\r\t");
    CHECK_CURSOR(&f, 0, 79);
    put(&f, "\x1b[Z");
    CHECK_CURSOR(&f, 0, 0);
    put(&f, "\x1b[5g\t");
    CHECK_CURSOR(&f, 0, 79);
    CHECK_INT(f.unhandled, 1);
    close_fixture(&f);
}

/* 2215 7.5, 7.9.2: PUSH keys. */
static void test_push_keys(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);
    size_t length = 0u;
    const uint8_t *text;

    put(&f, "\x1bPP014C495354\x1b\\");
    text = rt_term_push_key(f.t, 1, &length);
    CHECK_INT((int)length, 4);
    CHECK((text != NULL) && (memcmp(text, "LIST", 4) == 0));
    put(&f, "\x1bPP010g");
    CHECK_INT(f.unhandled, 1);
    put(&f, "\x1bPP0141\x1b[1;1H");
    (void)rt_term_push_key(f.t, 1, &length); /* only the length is of interest */
    CHECK_INT((int)length, 4);
    put(&f, "\x1bPP0141414141414141414141414141\x1b\\");
    (void)rt_term_push_key(f.t, 1, &length); /* only the length is of interest */
    CHECK_INT((int)length, 4);
    put(&f, "\x1bPP0941414141414141414141414141\x1b\\");
    (void)rt_term_push_key(f.t, 9, &length); /* only the length is of interest */
    CHECK_INT((int)length, 13);
    put(&f, "\x1bPP1741\x1b\\");
    CHECK(rt_term_push_key(f.t, 17, &length) == NULL);
    close_fixture(&f);
}

/* ESC n and ESC o: two bytes that do nothing on the TDV 2200/9 S
   (src/shared/spec/tdv2200/host-sequences.json B-esc-6E, B-esc-6F). On the ND-1200 they are the
   locking shifts to the second and third set (ND-12054-1 5.34) and SI goes back to the first
   (5.68). */
static void test_locking_shifts(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "\x1bna\x1boa");
    CHECK_CURSOR(&f, 0, 2);
    CHECK_INT(rt_term_row(f.t, 0)[0].font, 0);
    CHECK_INT(rt_term_row(f.t, 0)[1].font, 0);
    close_fixture(&f);

    f = open_fixture(RT_MODEL_ND1200, NULL);
    put(&f, "\x1bnaa\x0f"
            "a\x1boa\x0f"
            "a");
    CHECK_INT(rt_term_row(f.t, 0)[0].font, 2);
    CHECK_INT(rt_term_row(f.t, 0)[1].font, 2);
    CHECK_INT(rt_term_row(f.t, 0)[2].font, 0);
    CHECK_INT(rt_term_row(f.t, 0)[3].font, 3);
    CHECK_INT(rt_term_row(f.t, 0)[4].font, 0);
    close_fixture(&f);
}

/* 2215 8.5: single shifts. ND-1200 5.54: NDSS. */
static void test_character_sets(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "\x1bN!a\x1bO0\x1bO!b\x1b"
            "1x");
    put(&f, "\x1bOp"); /* 70: above what SS3 takes, 30 to 6F on the 9 S (U93 28D1) */
    CHECK_CURSOR(&f, 0, 5);
    CHECK_INT(rt_term_row(f.t, 0)[0].font, 2);
    CHECK_INT(rt_term_row(f.t, 0)[1].font, 0);
    CHECK_INT(rt_term_row(f.t, 0)[2].font, 3);
    CHECK_INT((int)rt_term_row(f.t, 0)[3].codepoint, 'b');
    CHECK_INT(rt_term_row(f.t, 0)[4].alt_set, 1);
    CHECK_INT((int)rt_cell_unicode(&rt_term_row(f.t, 0)[4]), 0);
    put(&f, "\x1b%N[}\x1b%S{\x1b%G~\x1b%I[");
    CHECK_INT((int)rt_cell_unicode(&rt_term_row(f.t, 0)[5]), 0xC6);
    CHECK_INT((int)rt_cell_unicode(&rt_term_row(f.t, 0)[6]), 0xE5);
    CHECK_INT((int)rt_cell_unicode(&rt_term_row(f.t, 0)[7]), 0xE4);
    CHECK_INT((int)rt_cell_unicode(&rt_term_row(f.t, 0)[8]), 0xDF);
    CHECK_INT((int)rt_cell_unicode(&rt_term_row(f.t, 0)[9]), '[');
    close_fixture(&f);
}

/* 2215 8.3.2 and 7.9.3: cursor report. The limits of a sequence. */
static void test_reports_and_limits(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "\x1b[3;7H\x1b[6n");
    CHECK_STR(f.sent, "\x1b[03;07R"); /* two digits each, measured (B-csi-6n-r3c7) */
    f.sent[0] = '\0';
    put(&f, "\x1b[n\x1b[5n");
    CHECK_STR(f.sent, "");
    put(&f, "\x1b[256;1HA");
    CHECK_CELL(&f, 2, 6, 'A', 0);
    put(&f, "\x1b[1;1;1;1;1;1;1;1;1;1;1;1;1;1;1;1HB");
    CHECK_CELL(&f, 2, 7, 'B', 0);
    put(&f, "\x1b[1\x0a");
    CHECK_CURSOR(&f, 2, 8);
    CHECK_INT(f.unhandled, 5);
    close_fixture(&f);
}

/* ND-1200 5.36 to 5.53. */
static void test_rectangles(void)
{
    Fixture f = open_fixture(RT_MODEL_ND1200, NULL);

    put(&f, "\x1b[2;3;3;4;65;66}");
    CHECK_ROW(&f, 1, "  AB");
    CHECK_ROW(&f, 2, "  AB");
    put(&f, "\x1b[2;3;2;4;7z\x1b[2;4;2;4;4{\x1b[2;3;2;3;7|");
    CHECK_CELL(&f, 1, 2, 'A', 0);
    CHECK_CELL(&f, 1, 3, 'B', RT_ATTR_REVERSE | RT_ATTR_UNDERLINE);
    put(&f, "\x1b[2;3;3;4u\x1b[2J\x1b[1v");
    CHECK_ROW(&f, 1, "  AB");
    CHECK_STR(f.sent, "\x1b[8v");
    f.sent[0] = '\0';
    put(&f, "\x1b[v\x1b[v");
    CHECK_STR(f.sent, "\x1b[8v\x1b[9v");
    put(&f, "\x1b[5;5;4;5z");
    CHECK_INT(f.unhandled, 1);
    close_fixture(&f);
}

/* ND-1200 5.39 to 5.45. */
static void test_work_area(void)
{
    Fixture f = open_fixture(RT_MODEL_ND1200, NULL);

    put(&f, "\x1b[1;1H111\x1b[2;1H222\x1b[3;1H333\x1b[1;2;3;2~\x1b[1;2p");
    CHECK_ROW(&f, 0, "111");
    CHECK_ROW(&f, 1, "2 2");
    CHECK_ROW(&f, 2, "323");
    put(&f, "\x1b[1;1q");
    CHECK_ROW(&f, 0, "1 1");
    CHECK_ROW(&f, 1, "222");
    put(&f, "\x1b[4p");
    CHECK_INT(f.unhandled, 1);
    put(&f, "\x1b[5;1HABCDEF\x1b[5;2H\x1b[1;4s");
    CHECK_ROW(&f, 4, "A BCEF");
    put(&f, "\x1b[1;4t");
    CHECK_ROW(&f, 4, "ABC EF");
    put(&f, "\x1b[5;5r\x1b[5;1H\x0a\x1b[r");
    CHECK_ROW(&f, 4, "");
    CHECK_ROW(&f, 1, "222");
    put(&f, "\x1b[5;1HABC EF");
    put(&f, "\x1b[1\"q\x1b[2 q");
    CHECK_ROW(&f, 4, "ABC EF");
    close_fixture(&f);
}

/*
 * ND-1200 with Origin Mode on and a work area, ND-12054-1 5.41: "the upper left corner of the work
 * area becomes the home position with coordinates 1,1 and all other screen coordinates are
 * relative to the home position. In this mode, the cursor cannot be placed outside the work
 * area". The work area here is lines 5 to 10, columns 11 to 30: rows 4 to 9, columns 10 to 29.
 */
static Fixture origin_fixture(void)
{
    Fixture f = open_fixture(RT_MODEL_ND1200, NULL);

    put(&f, "\x1b[5;11;10;30~\x1b[?6h");
    return f;
}

/* Home, CUP, HVP, VPA, CHA and CPR count from the corner; outside the area they are ignored
   (5.15 CUP, 5.75 VPA, 5.4 CHA, 5.8 CPR; HVP is "Interpreted as CUP", table 2). */
static void test_origin_addressing(void)
{
    Fixture f = origin_fixture();

    CHECK_CURSOR(&f, 4, 10);
    CHECK_INT(f.unhandled, 0);
    put(&f, "\x1b[2;3H");
    CHECK_CURSOR(&f, 5, 12);
    put(&f, "\x1b[7;3H\x1b[1;21H");
    CHECK_CURSOR(&f, 5, 12);
    f.sent[0] = '\0';
    put(&f, "\x1b[6n");
    CHECK_STR(f.sent, "\x1b[02;03R");
    put(&f, "\x1b[3;4f");
    CHECK_CURSOR(&f, 6, 13);
    put(&f, "\x1b[1d");
    CHECK_CURSOR(&f, 4, 13);
    put(&f, "\x1b[7d");
    CHECK_CURSOR(&f, 4, 13);
    put(&f, "\x1b[5G");
    CHECK_CURSOR(&f, 4, 14);
    put(&f, "\x1b[21G");
    CHECK_CURSOR(&f, 4, 14);
    put(&f, "\x1b[H");
    CHECK_CURSOR(&f, 4, 10);
    put(&f, "\x1b[?6l\x1b[2;3H");
    CHECK_CURSOR(&f, 1, 2); /* Origin Mode off: the screen again */
    close_fixture(&f);
}

/* CUU stops at the upper margin (5.16), CUD and CNL on the last line (5.13, 5.6), CPL outside is
   ignored (5.7), CUF with the End Of Line Wrap switch at STOP stops at the right margin (5.14). A
   CUF that would wrap and a CUB past the left margin are not built: reported, and the cursor
   stays. */
static void test_origin_moves(void)
{
    Fixture f = origin_fixture();

    put(&f, "\x1b[3A");
    CHECK_CURSOR(&f, 4, 10);
    put(&f, "\x1b[1;5H\x1b[9B");
    CHECK_CURSOR(&f, 9, 14);
    put(&f, "\x1b[2E");
    CHECK_CURSOR(&f, 9, 10);
    put(&f, "\x1b[9F");
    CHECK_CURSOR(&f, 9, 10);
    put(&f, "\x1b[2F");
    CHECK_CURSOR(&f, 7, 10);
    put(&f, "\x1b[1;5H\x1b[50C");
    CHECK_CURSOR(&f, 4, 29);
    CHECK_INT(f.unhandled, 0);
    put(&f, "\x1b[36h\x1b[1;5H\x1b[50C");
    CHECK_CURSOR(&f, 4, 14);
    CHECK_INT(f.unhandled, 1);
    put(&f, "\x1b[1;1H\x1b[D");
    CHECK_CURSOR(&f, 4, 10);
    CHECK_INT(f.unhandled, 2);
    close_fixture(&f);
}

/* CR goes to position 1 of the line (5.9); BS at home stays, and at the left margin goes to the
   last position of the previous line with Beginning of Line Wrap, or stays (5.2). */
static void test_origin_return_and_backspace(void)
{
    Fixture f = origin_fixture();

    put(&f, "\x1b[2;5H\r");
    CHECK_CURSOR(&f, 5, 10);
    put(&f, "\x08");
    CHECK_CURSOR(&f, 5, 10);
    put(&f, "\x1b[31h\x08");
    CHECK_CURSOR(&f, 4, 29);
    put(&f, "\x1b[H\x08");
    CHECK_CURSOR(&f, 4, 10);
    close_fixture(&f);
}

/* On the last line LF scrolls the work area, on the first RI scrolls it down; the rest of the
   screen stays (5.33, 5.62, 1.2). In page mode both are ignored. */
static void test_origin_scrolls_the_area(void)
{
    Fixture f = open_fixture(RT_MODEL_ND1200, NULL);

    put(&f, "\x1b[5;1HAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");
    put(&f, "\x1b[10;1HBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB");
    put(&f, "\x1b[5;11;10;30~\x1b[?6h");
    put(&f, "\x1b[6;1H\n");
    CHECK_CURSOR(&f, 9, 10);
    CHECK_CELL(&f, 4, 9, 'A', 0u);
    CHECK_CELL(&f, 4, 10, ' ', 0u); /* line 6 of the area moved up into line 5 */
    CHECK_CELL(&f, 4, 30, 'A', 0u);
    CHECK_CELL(&f, 8, 10, 'B', 0u);
    CHECK_CELL(&f, 9, 10, ' ', 0u);
    CHECK_CELL(&f, 9, 9, 'B', 0u);
    put(&f, "\x1b[1;1H\x1bM");
    CHECK_CURSOR(&f, 4, 10);
    CHECK_CELL(&f, 9, 10, 'B', 0u);
    CHECK_CELL(&f, 4, 10, ' ', 0u);
    CHECK_CELL(&f, 4, 9, 'A', 0u);
    put(&f, "\x1b[47h\x1bM");
    CHECK_CELL(&f, 9, 10, 'B', 0u);
    put(&f, "\x1b[6;1H\n");
    CHECK_CURSOR(&f, 9, 10);
    CHECK_CELL(&f, 9, 10, 'B', 0u);
    close_fixture(&f);
}

/* ED works within the work area (5.24), EL within the left and right margins (5.25). */
static void test_origin_erase(void)
{
    Fixture f = open_fixture(RT_MODEL_ND1200, NULL);

    put(&f, "\x1b[1;1;25;80;88}\x1b[5;11;10;30~\x1b[?6h");
    put(&f, "\x1b[2;5H\x1b[K");
    CHECK_CELL(&f, 5, 13, 'X', 0u);
    CHECK_CELL(&f, 5, 14, ' ', 0u);
    CHECK_CELL(&f, 5, 29, ' ', 0u);
    CHECK_CELL(&f, 5, 30, 'X', 0u);
    put(&f, "\x1b[3;5H\x1b[1K");
    CHECK_CELL(&f, 6, 9, 'X', 0u);
    CHECK_CELL(&f, 6, 10, ' ', 0u);
    CHECK_CELL(&f, 6, 14, ' ', 0u);
    CHECK_CELL(&f, 6, 15, 'X', 0u);
    put(&f, "\x1b[5;20H\x1b[J");
    CHECK_CELL(&f, 8, 28, 'X', 0u);
    CHECK_CELL(&f, 8, 29, ' ', 0u);
    CHECK_CELL(&f, 9, 10, ' ', 0u);
    CHECK_CELL(&f, 9, 30, 'X', 0u);
    CHECK_CELL(&f, 10, 10, 'X', 0u);
    put(&f, "\x1b[2J");
    CHECK_CELL(&f, 4, 10, ' ', 0u);
    CHECK_CELL(&f, 4, 9, 'X', 0u);
    CHECK_CELL(&f, 3, 10, 'X', 0u);
    CHECK_CELL(&f, 7, 29, ' ', 0u);
    CHECK_CELL(&f, 7, 30, 'X', 0u);
    put(&f, "\x1b[?6l\x1b[2J");
    CHECK_CELL(&f, 0, 0, ' ', 0u); /* Origin Mode off: the whole screen */
    close_fixture(&f);
}

/* What PED sends to terminal type 93 at start and at exit; row 25 is used. */
static void test_ped(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);
    RtState state;

    put(&f, "\x1bQ\x1b[30;7;80l\x1b[62;62h\x1bPL10\x1b\\\x1bPL20\x1b\\\x1bPL30\x1b\\\x1bPL40\x1b\\"
            "\x1b[001;001H\x1b[2J\x1b[025;001Hmenu");
    rt_term_state(f.t, &state);
    CHECK(state.extended);
    CHECK_INT(state.grm, RT_GRM_SGR);
    CHECK_ROW(&f, 24, "menu");
    CHECK_INT(f.unhandled, 1); /* mode 30 */
    put(&f, "\x1b[1;2;3;4R\x1b[66;62;80l");
    rt_term_state(f.t, &state);
    CHECK(!state.extended);
    close_fixture(&f);
}

/* 2215 8.5 and 7.9.2: privacy message. */
static void test_privacy_message(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "\x1b[25;1Hbottom\x1b^secret\x1b\\\x1b[1;1Hlater");
    CHECK_ROW(&f, 24, "secret");
    CHECK_ROW(&f, 0, "");
    rt_term_clear_key(f.t);
    CHECK_ROW(&f, 24, "bottom");
    CHECK_ROW(&f, 0, "later");
    /* the TDV 2200/9 S drops an ESC inside the message and keeps the byte after it as text
       (U93 28F8); only ESC \ ends it */
    put(&f, "\x1b^oops\x1b[2;1Hgone on\x1b\\");
    CHECK_ROW(&f, 24, "oops[2;1Hgone on");
    CHECK_INT(f.unhandled, 0);
    rt_term_clear_key(f.t);
    CHECK_ROW(&f, 24, "bottom");
    close_fixture(&f);

    /* the ND-1200 keeps the manual's rule (2215 8.5): an ESC with another byte ends the
       message; its ROM is not read */
    f = open_fixture(RT_MODEL_ND1200, NULL);
    put(&f, "\x1b[25;1Hbottom\x1b^oops\x1b[2;1Hgone on");
    CHECK_ROW(&f, 24, "bottom");
    CHECK_ROW(&f, 1, "gone on");
    CHECK_INT(f.unhandled, 1);
    close_fixture(&f);
}

static void check_lamps(Fixture *f, int l1, int l2, int l3, int l4)
{
    CHECK_INT(rt_term_lamp(f->t, 0), l1);
    CHECK_INT(rt_term_lamp(f->t, 1), l2);
    CHECK_INT(rt_term_lamp(f->t, 2), l3);
    CHECK_INT(rt_term_lamp(f->t, 3), l4);
}

/* CSI S at 3527, R at 355E and T at 3595 of the TDV 2200/9 S firmware, Rev. Lev. 22: lamps on, off
 * and blinking. No scrolling. The numbers go last to first, 9 and higher end the sequence. */
static void test_csi_lamps(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "one\r\ntwo\r\nthree\x1b[S\x1b[T\x1b[0S\x1b[0T");
    check_lamps(&f, RT_LAMP_OFF, RT_LAMP_OFF, RT_LAMP_OFF, RT_LAMP_OFF);
    put(&f, "\x1b[2S\x1b[1;3T");
    check_lamps(&f, RT_LAMP_BLINK, RT_LAMP_ON, RT_LAMP_BLINK, RT_LAMP_OFF);
    put(&f, "\x1b[2R");
    check_lamps(&f, RT_LAMP_BLINK, RT_LAMP_OFF, RT_LAMP_BLINK, RT_LAMP_OFF);
    put(&f, "\x1b[R");
    check_lamps(&f, RT_LAMP_OFF, RT_LAMP_OFF, RT_LAMP_OFF, RT_LAMP_OFF);
    put(&f, "\x1b[1;2;3;4S\x1b[1;2;3;4R");
    check_lamps(&f, RT_LAMP_OFF, RT_LAMP_OFF, RT_LAMP_OFF, RT_LAMP_OFF);
    put(&f, "\x1b[1;2;3;4S\x1b[0R");
    check_lamps(&f, RT_LAMP_OFF, RT_LAMP_OFF, RT_LAMP_OFF, RT_LAMP_OFF);
    put(&f, "\x1b[4;9;2S");
    check_lamps(&f, RT_LAMP_OFF, RT_LAMP_ON, RT_LAMP_OFF, RT_LAMP_OFF);
    put(&f, "\x1b[5;6;7;8;1S\x1b[5T\x1b[8R");
    check_lamps(&f, RT_LAMP_ON, RT_LAMP_ON, RT_LAMP_OFF, RT_LAMP_OFF);
    CHECK_ROW(&f, 0, "one");
    CHECK_ROW(&f, 1, "two");
    CHECK_ROW(&f, 2, "three");
    CHECK_CURSOR(&f, 2, 5);
    CHECK_INT(f.unhandled, 0);
    close_fixture(&f);
}

/* The set-ups of measured-open-cases-2026-12-23.txt (RetroTerm repository, docs/spec/TDV1200/ROM),
   measured on the TDV 2200/9 S firmware on 23 December 2026: state A is the factory set-up,
   state B the same with Extended Control on and SGR. */
static Fixture measured_open_case(bool state_b)
{
    const RtSwitches sw = {.extended = state_b,
                           .grm = state_b ? RT_GRM_SGR : RT_GRM_ATTR,
                           .national = RT_NATIONAL_NORWEGIAN};

    return open_fixture(RT_MODEL_TDV2200, &sw);
}

/* STX puts the video off: the whole picture is blank, the screen memory and the cursor are kept.
   ETX puts it on again. The same in state A and B (case 3: control port 2 bit 3 set after STX,
   clear after ETX, row 1 still HELLO, cursor column 6 from 1). */
static void test_measured_stx_etx(void)
{
    for (int b = 0; b < 2; b++)
    {
        Fixture f = measured_open_case(b != 0);
        RtState state;

        put(&f, "HELLO");
        rt_term_state(f.t, &state);
        CHECK(state.video_on);
        put(&f, "\x02");
        rt_term_state(f.t, &state);
        CHECK(!state.video_on);
        CHECK_ROW(&f, 0, "HELLO");
        CHECK_CURSOR(&f, 0, 5);
        put(&f, "\x03");
        rt_term_state(f.t, &state);
        CHECK(state.video_on);
        CHECK_ROW(&f, 0, "HELLO");
        CHECK_CURSOR(&f, 0, 5);
        CHECK_STR(f.sent, "");
        close_fixture(&f);
    }
}

/* CSI 62 l in state B (SGR to Attribute mode): the screen is erased and the cursor goes home; the
   next character is drawn in row 1 column 1. In state A ESC [ is no sequence and 62h is text
   (case 4). */
static void test_measured_grm_change(void)
{
    Fixture f = measured_open_case(true);

    put(&f, "HELLO\x1b[62l");
    for (int row = 0; row < rt_term_rows(f.t); row++)
    {
        CHECK_ROW(&f, row, "");
    }
    CHECK_CURSOR(&f, 0, 0);
    put(&f, "X");
    CHECK_ROW(&f, 0, "X");
    CHECK_CURSOR(&f, 0, 1);
    close_fixture(&f);

    f = measured_open_case(false);
    put(&f, "HELLO\x1b[62hX");
    CHECK_ROW(&f, 0, "HELLO[62hX");
    CHECK_CURSOR(&f, 0, 10);
    close_fixture(&f);
}

/* The CLEAR key, F54, as the library gives it in state B: plain and with SHIFT a code for the
   host, with CTRL nothing for the host and the terminal's own CLEAR. */
static void check_clear_key(int key)
{
    const RtKeyModes modes = {.extended = true, .language = RT_LANG_NORWEGIAN};
    uint8_t bytes[RT_KEYS_MAX];
    int n = rt_keys_tdv_press(key, 0u, &modes, bytes, sizeof bytes);

    CHECK_INT(n, 5);
    CHECK(memcmp(bytes, "\x1b[58_", 5u) == 0);
    n = rt_keys_tdv_press(key, RT_MOD_SHIFT, &modes, bytes, sizeof bytes);
    CHECK_INT(n, 5);
    CHECK(memcmp(bytes, "\x1b[59_", 5u) == 0);
    n = rt_keys_tdv_press(key, RT_MOD_CTRL, &modes, bytes, sizeof bytes);
    CHECK_INT(n, RT_KEYS_E_LOCAL);
    CHECK_INT(rt_keys_local(key, RT_MOD_CTRL), RT_LOCAL_CLEAR);

    /* the key drawn on the screen keyboard, pressed with its own CTRL */
    for (int i = 0; i < rt_vkeyboard_count(); i++)
    {
        RtVKey vkey;

        if ((rt_vkeyboard_key(i, &vkey) < 0) || (vkey.key != key))
        {
            continue;
        }
        RtVKeyboard drawn = {.extended = true, .language = RT_LANG_NORWEGIAN};
        const RtKeyPress press = rt_vkeyboard_press(&drawn, i, RT_MOD_CTRL, bytes, sizeof bytes);

        CHECK_INT(press.bytes, RT_KEYS_E_LOCAL);
        CHECK_INT(press.local, RT_LOCAL_CLEAR);
    }
}

/* The lamps and the Clear Lamps set-up (CSI 61 h steps it: Both, Key, Syn), state B, lamps 1 to 4
   on with CSI 1;2;3;4 S (case 5). The CLEAR key plain (keyboard byte 9B) sends ESC [ 5 8 _ and
   with SHIFT (BF) ESC [ 5 9 _, and neither puts a lamp out. CTRL and CLEAR (FB) sends nothing and
   puts lamps 1 to 3 out with Both and Key, not with Syn. The host's SYN puts lamps 1 to 3 out with
   Both and Syn, not with Key. Lamp 4 is never put out by either. */
static void test_measured_clear_lamps(void)
{
    const int key = rt_keys_find_grid("F54");

    CHECK(key >= 0);
    check_clear_key(key);
    for (int cll = 0; cll < 3; cll++)
    {
        for (int by_key = 0; by_key < 2; by_key++)
        {
            Fixture f = measured_open_case(true);

            for (int i = 0; i < cll; i++)
            {
                put(&f, "\x1b[61h");
            }
            put(&f, "\x1b[1;2;3;4S");
            check_lamps(&f, RT_LAMP_ON, RT_LAMP_ON, RT_LAMP_ON, RT_LAMP_ON);
            bool cleared;
            if (by_key != 0)
            {
                rt_term_clear_key(f.t);
                cleared = (cll != 2);
            }
            else
            {
                put(&f, "\x16");
                cleared = (cll != 1);
            }
            const int lit = cleared ? RT_LAMP_OFF : RT_LAMP_ON;
            check_lamps(&f, lit, lit, lit, RT_LAMP_ON);
            CHECK_STR(f.sent, "");
            close_fixture(&f);
        }
    }
}

/* ND-12054-1 5.62, RI (ESC M), on the ND-1200: "If page mode is set, the sequence is ignored" when
   the cursor is on the first line within the cursor boundary. In scroll mode it rolls down. */
static void test_nd1200_reverse_index_in_page_mode(void)
{
    Fixture f = open_fixture(RT_MODEL_ND1200, NULL);

    put(&f, "top\x1b[2;1Hsecond\x1b[1;2H\x1bM");
    CHECK_ROW(&f, 0, "");
    CHECK_ROW(&f, 1, "top");
    CHECK_CURSOR(&f, 0, 1);
    close_fixture(&f);

    f = open_fixture(RT_MODEL_ND1200, NULL);
    put(&f, "\x1b[47htop\x1b[2;1Hsecond\x1b[1;2H\x1bM");
    CHECK_ROW(&f, 0, "top");
    CHECK_ROW(&f, 1, "second");
    CHECK_CURSOR(&f, 0, 1);
    put(&f, "\x1b[2;3H\x1bM"); /* not on the first line: up one row, as in scroll mode */
    CHECK_CURSOR(&f, 0, 2);
    close_fixture(&f);
}

/* DCS L n s ST at 8B9E of the same firmware: lamp n, 1 to 4, off, on or blinking. */
static void test_dcs_lamps(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "\x1bPL11\x1b\\\x1bPL42\x1b\\\x1bPL31\x1b\\");
    check_lamps(&f, RT_LAMP_ON, RT_LAMP_OFF, RT_LAMP_ON, RT_LAMP_BLINK);
    put(&f, "\x1bPL10\x1b\\\x1bPL40\x1b\\\x1bPL33\x1b\\");
    check_lamps(&f, RT_LAMP_OFF, RT_LAMP_OFF, RT_LAMP_ON, RT_LAMP_OFF);
    CHECK_INT(f.unhandled, 0);
    CHECK_ROW(&f, 0, "");
    put(&f, "\x1bPL2\x1b\\");
    CHECK_INT(f.unhandled, 1);
    put(&f, "\x1bPL1x1ab");
    CHECK_ROW(&f, 0, "ab"); /* the byte after s is not ESC: taken, the string ends (8BB1) */
    put(&f, "\r\x1bPL5yz");
    CHECK_ROW(&f, 0, "yz"); /* no lamp 5: what follows is ordinary input (8BA4) */
    put(&f, "\r\x1bPL0vw");
    CHECK_ROW(&f, 0, "vw"); /* 8BA3 */
    CHECK_INT(f.unhandled, 4);
    check_lamps(&f, RT_LAMP_OFF, RT_LAMP_OFF, RT_LAMP_ON, RT_LAMP_OFF);
    close_fixture(&f);
}

/* Unknown sequences are counted and named, never silent. */
static void test_unhandled(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    /* CSI 3 i: media copy takes only 0, 4 and 5 (TDV 2115 manual, MC: "Parameters other than 0,
       5 and default will cause the command to be ignored"). CSI 5 i used to stand here, until
       the relay to the printer was built.
       CSI U with no number is 0, which the firmware stores as FFh (U93 34FD): not read, so
       reported. ESC _ is not a string on the TDV (host-sequences.json B-esc-5F): ESC _ and ESC \\ are
       ignored, "hello" is text. */
    put(&f, "\x1b[3i\x1b[U\x1b_hello\x1b\\\x1b[?40h\x1b[1;2`");
    CHECK_INT(f.unhandled, 4);
    CHECK_INT((int)rt_term_unhandled(f.t), 4);
    CHECK_STR(f.last_unhandled, "CSI 1;2`");
    close_fixture(&f);
}

/* Versions: of the rows, and of what is not in a row. Reset does not set them back. */
static void test_versions(void)
{
    static const char *const k_changes[] = {
        "\x1b[3;3H", "\x1b[?25l", "\x1b[?25h", "\x1b[4 q", "\x05",
        "\x16",      "\x02",      "\x03",      "\x1b[?1h", "\x1b%N",
    };
    Fixture f = open_fixture(RT_MODEL_ND1200, NULL);
    uint32_t row_2 = rt_term_row_version(f.t, 2);
    uint32_t row_3 = rt_term_row_version(f.t, 3);

    CHECK(rt_term_version(f.t) != 0u);
    CHECK_INT(rt_term_row_version(f.t, 25), 0);
    CHECK_INT(rt_term_row_version(f.t, -1), 0);
    put(&f, "\x1b[4;1Hx");
    CHECK(rt_term_row_version(f.t, 3) != row_3);
    CHECK(rt_term_row_version(f.t, 2) == row_2);
    for (size_t i = 0; i < (sizeof k_changes / sizeof k_changes[0]); i++)
    {
        uint32_t before = rt_term_version(f.t);

        row_3 = rt_term_row_version(f.t, 3);
        put(&f, k_changes[i]);
        CHECK_STR((rt_term_version(f.t) != before) ? "" : k_changes[i] + 1, "");
        CHECK(rt_term_row_version(f.t, 3) == row_3);
        before = rt_term_version(f.t);
        put(&f, "\x1b[0m");
        CHECK_INT(rt_term_version(f.t), before);
    }
    uint32_t last = rt_term_version(f.t);

    rt_term_reset(f.t);
    CHECK(rt_term_version(f.t) > last);
    CHECK(rt_term_row_version(f.t, 24) > last);
    close_fixture(&f);
}

/* Two copies of one terminal; only changed rows are copied. */
static void test_copy(void)
{
    static RtScreen a;
    static RtScreen b;
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    memset(&a, 0, sizeof a);
    memset(&b, 0, sizeof b);
    put(&f, "first\r\nsecond");
    CHECK(rt_term_copy(f.t, &a));
    CHECK(!rt_term_copy(f.t, &a));
    CHECK_INT(a.model, RT_MODEL_TDV2200);
    CHECK_INT(a.rows, 25);
    CHECK_INT(a.cols, 80);
    CHECK_INT(a.state.col, 6);
    CHECK_INT(a.cells[1][0].codepoint, 's');
    a.cells[0][0].codepoint = '#';
    put(&f, "\r\nthird\x1b#6\x05");
    CHECK(rt_term_copy(f.t, &a));
    CHECK_INT(a.cells[0][0].codepoint, '#'); /* row 0 did not change */
    CHECK_INT(a.cells[2][4].codepoint, 'd');
    CHECK_INT(a.sizes[2], RT_LINE_WIDE);
    CHECK_INT(a.lamps[0], RT_LAMP_ON);
    CHECK(rt_term_copy(f.t, &b)); /* what a copied is still new for b */
    CHECK_INT(b.cells[0][0].codepoint, 'f');
    CHECK_INT(b.sizes[2], RT_LINE_WIDE);
    put(&f, "\x1b[1;1H");
    CHECK(rt_term_copy(f.t, &b));
    CHECK_INT(b.state.row, 0);
    close_fixture(&f);
}

/* A terminal in the caller's memory. */
static void test_memory(void)
{
    uint8_t *memory = malloc(rt_term_size() + 1u);

    CHECK(memory != NULL);
    if (memory == NULL)
    {
        return;
    }
    CHECK(rt_term_init(NULL, rt_term_size(), RT_MODEL_VT100, NULL, NULL) == NULL);
    CHECK(rt_term_init(memory, rt_term_size() - 1u, RT_MODEL_VT100, NULL, NULL) == NULL);
    CHECK(rt_term_init(memory + 1, rt_term_size(), RT_MODEL_VT100, NULL, NULL) == NULL);
    memset(memory, 0xA5, rt_term_size());
    RtTerm *t = rt_term_init(memory, rt_term_size(), RT_MODEL_VT100, NULL, NULL);

    CHECK((void *)t == (void *)memory);
    CHECK_INT(rt_term_model(t), RT_MODEL_VT100);
    rt_term_feed(t, (const uint8_t *)"A\x1b[6n", 5u); /* no callbacks: silent */
    CHECK_INT(rt_term_row(t, 0)[0].codepoint, 'A');
    CHECK_INT(rt_term_row(t, 23)[79].codepoint, ' ');
    free(memory);
}

/* All of 20 to 7E in the three sets against TdvCharacterGenerator.cs of the C# emulator, for the
 * TDV 2200. */
static void test_national(void)
{
    static const struct
    {
        RtNational set;
        uint32_t code;
        uint32_t want;
    } k_letters[] = {
        {RT_NATIONAL_NORWEGIAN, 0x5B, 0xC6}, {RT_NATIONAL_NORWEGIAN, 0x5C, 0xD8},
        {RT_NATIONAL_NORWEGIAN, 0x5D, 0xC5}, {RT_NATIONAL_NORWEGIAN, 0x7B, 0xE6},
        {RT_NATIONAL_NORWEGIAN, 0x7C, 0xF8}, {RT_NATIONAL_NORWEGIAN, 0x7D, 0xE5},
        {RT_NATIONAL_SWEDISH, 0x5B, 0xC4},   {RT_NATIONAL_SWEDISH, 0x5C, 0xD6},
        {RT_NATIONAL_SWEDISH, 0x5D, 0xC5},   {RT_NATIONAL_SWEDISH, 0x7B, 0xE4},
        {RT_NATIONAL_SWEDISH, 0x7C, 0xF6},   {RT_NATIONAL_SWEDISH, 0x7D, 0xE5},
        {RT_NATIONAL_GERMAN, 0x5B, 0xC4},    {RT_NATIONAL_GERMAN, 0x5C, 0xD6},
        {RT_NATIONAL_GERMAN, 0x5D, 0xDC},    {RT_NATIONAL_GERMAN, 0x7B, 0xE4},
        {RT_NATIONAL_GERMAN, 0x7C, 0xF6},    {RT_NATIONAL_GERMAN, 0x7D, 0xFC},
        {RT_NATIONAL_GERMAN, 0x7E, 0xDF},
    };

    for (int set = RT_NATIONAL_ASCII; set <= RT_NATIONAL_GERMAN; set++)
    {
        for (uint32_t code = 0x20u; code <= 0x7Eu; code++)
        {
            RtCell cell = {.codepoint = code, .font = (uint8_t)((set > 0) ? 4 + set : 0)};
            uint32_t want = code;

            for (size_t i = 0; i < (sizeof k_letters / sizeof k_letters[0]); i++)
            {
                if (((int)k_letters[i].set == set) && (k_letters[i].code == code))
                {
                    want = k_letters[i].want;
                }
            }
            CHECK_INT(rt_cell_unicode(&cell), want);
            CHECK_INT(rt_national_unicode((RtNational)set, code), want);
        }
    }
}

/* ND-1200 5.69 and 5.70: SL and SR move the columns, 40 when no number is given; the cursor
 * stays; with Origin Mode only the work area moves; more columns than there are is an error. */
static void test_scroll_columns(void)
{
    Fixture f = open_fixture(RT_MODEL_ND1200, NULL);

    put(&f, "\x1b[1;1Habcdef\x1b[2;41Hxy\x1b[3;5H\x1b[2 @");
    CHECK_ROW(&f, 0, "cdef");
    CHECK_CELL(&f, 1, 38, 'x', 0);
    CHECK_CURSOR(&f, 2, 4);
    put(&f, "\x1b[3 A");
    CHECK_ROW(&f, 0, "   cdef");
    CHECK_CELL(&f, 1, 41, 'x', 0);
    put(&f, "\x1b[ @");
    CHECK_ROW(&f, 0, "");
    CHECK_CELL(&f, 1, 1, 'x', 0);
    CHECK_INT(f.unhandled, 0);
    put(&f, "\x1b[81 @");
    CHECK_CELL(&f, 1, 1, 'x', 0);
    CHECK_INT(f.unhandled, 1);
    put(&f, "\x1b[80 A");
    CHECK_ROW(&f, 1, "");
    close_fixture(&f);
}

/* Sets 2 and 3 as Unicode, by ToUnicode of TdvCharacterGenerator.cs of the C# emulator. */
static void test_sets_unicode(void)
{
    static const struct
    {
        RtCell cell;
        uint32_t want;
    } k_cells[] = {
        {{.codepoint = 0x21u, .font = 2u}, 0x03B1u}, /* alpha */
        {{.codepoint = 0x61u, .font = 2u}, 0x2514u}, /* corner */
        {{.codepoint = 0x7Eu, .font = 2u}, 0x2261u},
        {{.codepoint = 0x45u, .font = 2u}, 0u}, /* a bar: not in Unicode */
        {{.codepoint = 0x20u, .font = 2u}, 0x20u},
        {{.codepoint = 0x7Fu, .font = 2u}, 0u},
        {{.codepoint = 0x1Fu, .font = 2u}, 0u},
        {{.codepoint = 0x40u, .font = 3u}, 0x00C0u},
        {{.codepoint = 0x7Eu, .font = 3u}, 0x00B8u},
        {{.codepoint = 0x20u, .font = 3u}, 0x20u},
        {{.codepoint = 0x41u, .font = 4u}, 0u},
        {{.codepoint = 0x61u, .font = 2u, .alt_set = 1u}, 0u},
    };

    for (size_t i = 0; i < (sizeof k_cells / sizeof k_cells[0]); i++)
    {
        CHECK_INT(rt_cell_unicode(&k_cells[i].cell), k_cells[i].want);
    }
}

/* The text of a screen: rows joined with LF, no blanks at the end, national letters as UTF-8. */
static void test_screen_text(void)
{
    static const RtSwitches k_norwegian = {
        .extended = true, .grm = RT_GRM_SGR, .national = RT_NATIONAL_NORWEGIAN};
    Fixture f = open_fixture(RT_MODEL_TDV2200, &k_norwegian);
    static RtScreen screen;
    char text[256];
    char small[4];
    const RtSelection line = {.on = true, .row0 = 0, .col0 = 1, .row1 = 1, .col1 = 0};
    const RtSelection back = {.on = true, .row0 = 1, .col0 = 0, .row1 = 0, .col1 = 1};
    const RtSelection block = {
        .on = true, .block = true, .row0 = 1, .col0 = 2, .row1 = 0, .col1 = 1};

    memset(&screen, 0, sizeof screen);
    put(&f, "\x1b[1;1HA[C  \x1b[2;1Hxyz");
    (void)rt_term_copy(f.t, &screen);
    CHECK_INT(rt_screen_text(&screen, &line, text, sizeof text), 5);
    CHECK_STR(text, "\xC3\x86"
                    "C\nx");
    CHECK_INT(rt_screen_text(&screen, &back, text, sizeof text), 5);
    CHECK_INT(rt_screen_text(&screen, &block, text, sizeof text), 6);
    CHECK_STR(text, "\xC3\x86"
                    "C\nyz");
    CHECK_INT(rt_screen_text(&screen, &line, small, sizeof small), 5);
    CHECK_STR(small, "\xC3\x86"
                     "C");
    CHECK_INT(rt_screen_text(&screen, &line, NULL, 0), 5);
    /* The whole screen: 4 bytes of row 1, 3 of row 2 and 24 LF. */
    CHECK_INT(rt_screen_text(&screen, NULL, text, sizeof text), 4 + 3 + 24);
    screen.cells[0][0].font = 2u;
    screen.cells[0][0].codepoint = 0x45u;
    CHECK_INT(rt_screen_text(&screen, &line, text, sizeof text), 5);
    (void)rt_screen_text(&screen, NULL, text, sizeof text);
    CHECK(strncmp(text, "\xEF\xBF\xBD", 3) == 0);
    close_fixture(&f);
}

/*
 * Measured on the TDV 2200/9 S firmware, 22 December 2026 (docs/spec/TDV1200/ROM/
 * measured-cr-lf-so-csi-x-2026-12-22.txt in the C# RetroTerm repository, "Q2"): in state A
 * (Extended Control Off, Graphic Rendition Attr) host 0E 41 42 43 44 0F 45. Every byte between
 * SO and SI writes an attribute mark, stored 11/0F, and moves the cursor; from the first mark on,
 * the rest of the screen has attribute 01 (reverse); E is drawn in column 4 (log column 5) and
 * stored 45. Rows and columns count from 0 here.
 */
static void test_measured_so_block(void)
{
    const RtSwitches sw = {.grm = RT_GRM_ATTR, .national = RT_NATIONAL_NORWEGIAN};
    Fixture f = open_fixture(RT_MODEL_TDV2200, &sw);

    put(&f, "\x0e");
    CHECK_CURSOR(&f, 0, 0);
    put(&f, "ABCD");
    CHECK_CURSOR(&f, 0, 4);
    put(&f, "\x0f");
    CHECK_CURSOR(&f, 0, 4);
    put(&f, "E");
    CHECK_CURSOR(&f, 0, 5);
    for (int col = 0; col < 4; col++)
    {
        const RtCell *cell = &rt_term_row(f.t, 0)[col];

        check_int(cell->tdv_char, 0x11, __LINE__, "mark stored");
        check_int(cell->tdv_page, 0x0F, __LINE__, "mark attribute");
        check_true(cell->field != 0u, __LINE__, "an attribute mark");
    }
    check_int(rt_term_row(f.t, 0)[4].tdv_char, 0x45, __LINE__, "E stored");
    CHECK_CELL(&f, 0, 4, 'E', RT_ATTR_REVERSE);
    CHECK_CELL(&f, 0, 5, ' ', RT_ATTR_REVERSE);
    CHECK_CELL(&f, 24, 79, ' ', RT_ATTR_REVERSE);
    close_fixture(&f);
}

/* Fill rows 1 to 25 (log numbering) as the measurement did: row 1 a, rows 23, 24, 25 b, c, d,
   columns 1 to 79, column 80 left empty. */
static void fill_for_erase(Fixture *f)
{
    static const char k_fill[] = {'a', 'b', 'c', 'd'};
    static const int k_rows[] = {1, 23, 24, 25};
    char text[96];

    for (size_t i = 0u; i < 4u; i++)
    {
        int at = snprintf(text, sizeof text, "\x1b[%d;1H", k_rows[i]);

        memset(&text[at], k_fill[i], 79u);
        text[at + 79] = '\0';
        put(f, text);
    }
}

/*
 * CSI n X, measured on the TDV 2200/9 S firmware, 22 December 2026 (same log, "Q3", state B):
 * the erase starts at the cursor, runs on over the row ends, and stops after row 25 when n is
 * larger than what is left: it does not wrap to row 1 and is not refused. The cursor stays, and
 * an erased cell is stored 00.
 */
static void test_measured_erase_chars_past_rows(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    fill_for_erase(&f);
    put(&f, "\x1b[25;70H\x1b[20X");
    CHECK_CURSOR(&f, 24, 69);
    for (int col = 59; col < 69; col++)
    {
        CHECK_CELL(&f, 24, col, 'd', 0);
    }
    for (int col = 69; col < 80; col++)
    {
        CHECK_CELL(&f, 24, col, ' ', 0);
        check_int(rt_term_row(f.t, 24)[col].tdv_char, 0, __LINE__, "erased cell stored");
    }
    CHECK_CELL(&f, 0, 0, 'a', 0);
    CHECK_CELL(&f, 0, 78, 'a', 0);
    close_fixture(&f);

    f = open_fixture(RT_MODEL_TDV2200, NULL);
    fill_for_erase(&f);
    put(&f, "\x1b[24;70H\x1b[100X");
    CHECK_CURSOR(&f, 23, 69);
    CHECK_CELL(&f, 23, 68, 'c', 0);
    for (int col = 69; col < 80; col++)
    {
        CHECK_CELL(&f, 23, col, ' ', 0);
    }
    CHECK_ROW(&f, 24, "");
    CHECK_CELL(&f, 22, 78, 'b', 0);
    CHECK_CELL(&f, 0, 0, 'a', 0);
    CHECK_CELL(&f, 0, 78, 'a', 0);
    close_fixture(&f);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"size", test_size},
        {"measured_so_block", test_measured_so_block},
        {"measured_erase_chars_past_rows", test_measured_erase_chars_past_rows},
        {"end_of_line_stop", test_end_of_line_stop},
        {"end_of_line_wrap", test_end_of_line_wrap},
        {"control_codes", test_control_codes},
        {"roll_and_page", test_roll_and_page},
        {"return_and_begin_wrap", test_return_and_begin_wrap},
        {"cursor_load", test_cursor_load},
        {"lamps", test_lamps},
        {"sgr", test_sgr},
        {"underline_mode", test_underline_mode},
        {"attribute_mode", test_attribute_mode},
        {"extended_control", test_extended_control},
        {"who_are_you", test_who_are_you},
        {"read_cell", test_read_cell},
        {"margin_bell", test_margin_bell},
        {"mode_69_printer_log", test_mode_69_printer_log},
        {"mode_53_key_click", test_mode_53_key_click},
        {"mode_72_printer_form_feed", test_mode_72_printer_form_feed},
        {"bell_setup_off", test_bell_setup_off},
        {"printer_relay", test_printer_relay},
        {"print_screen", test_print_screen},
        {"print_screen_bytes", test_print_screen_bytes},
        {"national_set", test_national_set},
        {"national_set_printed", test_national_set_printed},
        {"cursor_type", test_cursor_type},
        {"editing", test_editing},
        {"wide_line", test_wide_line},
        {"tabs", test_tabs},
        {"push_keys", test_push_keys},
        {"locking_shifts", test_locking_shifts},
        {"character_sets", test_character_sets},
        {"reports_and_limits", test_reports_and_limits},
        {"rectangles", test_rectangles},
        {"work_area", test_work_area},
        {"origin_addressing", test_origin_addressing},
        {"origin_moves", test_origin_moves},
        {"origin_return_and_backspace", test_origin_return_and_backspace},
        {"origin_scrolls_the_area", test_origin_scrolls_the_area},
        {"origin_erase", test_origin_erase},
        {"ped", test_ped},
        {"privacy_message", test_privacy_message},
        {"csi_lamps", test_csi_lamps},
        {"dcs_lamps", test_dcs_lamps},
        {"measured_stx_etx", test_measured_stx_etx},
        {"measured_grm_change", test_measured_grm_change},
        {"measured_clear_lamps", test_measured_clear_lamps},
        {"nd1200_reverse_index_in_page_mode", test_nd1200_reverse_index_in_page_mode},
        {"unhandled", test_unhandled},
        {"versions", test_versions},
        {"copy", test_copy},
        {"memory", test_memory},
        {"national", test_national},
        {"scroll_columns", test_scroll_columns},
        {"sets_unicode", test_sets_unicode},
        {"screen_text", test_screen_text},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

/*
 * test_vt100.c - the VT100 model; the source is named at each test.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "test_support.h"

static void test_size(void)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    CHECK_INT(rt_term_rows(f.t), 24);
    CHECK_INT(rt_term_cols(f.t), 80);
    put(&f, "\x1b[?3h");
    CHECK_INT(rt_term_cols(f.t), (RT_MAX_COLS >= 132) ? 132 : 80);
    CHECK_INT(f.unhandled, (RT_MAX_COLS >= 132) ? 0 : 1);
    put(&f, "\x1b[1;132HX\x1b[?3l");
    CHECK_INT(rt_term_cols(f.t), 80);
    CHECK_ROW(&f, 0, "");
    close_fixture(&f);
}

/* The wrap waits for the next character. */
static void test_wrap(void)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    put(&f, "\x1b[24;80HA");
    CHECK_CURSOR(&f, 23, 79);
    CHECK_INT(f.lines_off, 0);
    put(&f, "\rB\x1b[24;80HC"
            "D");
    CHECK_CURSOR(&f, 23, 1);
    CHECK_INT(f.lines_off, 1);
    CHECK_CELL(&f, 22, 79, 'C', 0);
    put(&f, "\x1b[?7l\x1b[1;80HXYZ");
    CHECK_CELL(&f, 0, 79, 'Z', 0);
    CHECK_CURSOR(&f, 0, 79);
    close_fixture(&f);
}

/* LNM: the line feed goes to the first column (VT420 p. 189). */
static void test_new_line_mode(void)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    put(&f, "ab\r");
    CHECK_CURSOR(&f, 0, 0);
    put(&f, "ab\n");
    CHECK_CURSOR(&f, 1, 2);
    put(&f, "\x1b[20h\x0b");
    CHECK_CURSOR(&f, 2, 0);
    put(&f, "ab\r");
    CHECK_CURSOR(&f, 2, 0);
    close_fixture(&f);
}

/* Scrolling region: IL, DL, CUU and CUD keep to it (VT420 p. 134, 150 and 180). */
static void test_region(void)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    put(&f, "\x1b[5;1HE\x1b[2;4r");
    CHECK_CURSOR(&f, 0, 0);
    put(&f, "\x1b[2;1HB\x1b[4;1HD\x1b[3;1H\x1b[M");
    CHECK_ROW(&f, 2, "D");
    CHECK_ROW(&f, 4, "E");
    /* FinishLineEdit of the C# emulator: column 1, outside the region too */
    put(&f, "\x1b[3;7H\x1b[L");
    CHECK_CURSOR(&f, 2, 0);
    put(&f, "\x1b[3;7H\x1b[M");
    CHECK_CURSOR(&f, 2, 0);
    put(&f, "\x1b[7;7H\x1b[M");
    CHECK_CURSOR(&f, 6, 0);
    put(&f, "\x1b[3;1H\x1b[9A");
    CHECK_CURSOR(&f, 1, 0);
    put(&f, "\x1b[9B");
    CHECK_CURSOR(&f, 3, 0);
    put(&f, "\n");
    CHECK_ROW(&f, 1, "D");
    CHECK_ROW(&f, 4, "E");
    put(&f, "\x1b[1;1H\x1b[L");
    CHECK_ROW(&f, 1, "D");
    put(&f, "\x1b[2;1H\x1bM");
    CHECK_ROW(&f, 2, "D");
    put(&f, "\x1b[3;2r");
    CHECK_INT(f.unhandled, 1);
    close_fixture(&f);
}

/* DECOM (VT420 p. 135); DECSC keeps it (p. 270). */
static void test_origin(void)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    put(&f, "\x1b[5;10r\x1b[?6h");
    CHECK_CURSOR(&f, 4, 0);
    put(&f, "\x1b[2;3H\x1b[6n");
    CHECK_CURSOR(&f, 5, 2);
    CHECK_STR(f.sent, "\x1b[2;3R");
    put(&f, "\x1b[20;1H");
    CHECK_CURSOR(&f, 9, 0);
    put(&f, "\x1b"
            "7\x1b[?6l");
    CHECK_CURSOR(&f, 0, 0);
    put(&f, "\x1b"
            "8\x1b[H");
    CHECK_CURSOR(&f, 4, 0);
    close_fixture(&f);
}

/* DECSC keeps rendition and character sets (VT420 p. 270). */
static void test_save(void)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    put(&f, "\x1b[7m\x1b(0\x1b"
            "7\x1b[m\x1b(B\x1b[5;5H\x1b"
            "8q");
    CHECK_CELL(&f, 0, 0, 0x2500, RT_ATTR_REVERSE);
    close_fixture(&f);
}

static void test_sets(void)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    put(&f, "\x1b)0q\x0eq\x0fq\x1b(A#");
    CHECK_CELL(&f, 0, 0, 'q', 0);
    CHECK_CELL(&f, 0, 1, 0x2500, 0);
    CHECK_CELL(&f, 0, 2, 'q', 0);
    CHECK_CELL(&f, 0, 3, 0xA3, 0);
    close_fixture(&f);
}

static void test_answers(void)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    put(&f, "\x1b[c\x1bZ\x1b[5n\x1b[6n");
    CHECK_STR(f.sent, "\x1b[?1;2c\x1b[?1;2c\x1b[0n\x1b[1;1R");
    put(&f, "\x1b[>c\x1b[>0c\x1b[>1c"); /* TerminalProfile.VT100; only 0 is a question */
    CHECK_STR(f.sent, "\x1b[?1;2c\x1b[?1;2c\x1b[0n\x1b[1;1R\x1b[>0;10;0c\x1b[>0;10;0c");
    close_fixture(&f);
}

/* DECLL, DECALN (VT420 p. 291), line sizes. */
static void test_lamps_and_lines(void)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    put(&f, "\x1b[1;3q");
    CHECK_INT(rt_term_lamp(f.t, 0), RT_LAMP_ON);
    CHECK_INT(rt_term_lamp(f.t, 2), RT_LAMP_ON);
    put(&f, "\x1b[q");
    CHECK_INT(rt_term_lamp(f.t, 0), RT_LAMP_OFF);
    put(&f, "\x1b[5;9r\x1b[7;7H\x1b#8");
    CHECK_CURSOR(&f, 0, 0);
    CHECK_CELL(&f, 23, 79, 'E', 0);
    put(&f, "\x1b#3\x1b[2;1H\x1b#4\x1b[3;1H\x1b#6");
    CHECK_INT(rt_term_line_size(f.t, 0), RT_LINE_TALL_TOP);
    CHECK_INT(rt_term_line_size(f.t, 1), RT_LINE_TALL_BOTTOM);
    CHECK_INT(rt_term_line_size(f.t, 2), RT_LINE_WIDE);
    put(&f, "\x1b#5");
    CHECK_INT(rt_term_line_size(f.t, 2), RT_LINE_SINGLE);
    close_fixture(&f);
}

/* A control code inside a sequence is carried out; CAN and SUB end the sequence. */
static void test_controls_inside(void)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    put(&f, "\x1b[2\n;5H");
    CHECK_CURSOR(&f, 1, 4);
    put(&f, "\x1b[2\x18J");
    CHECK_CELL(&f, 1, 4, 'J', 0);
    close_fixture(&f);
}

static void test_modes(void)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);
    RtState state;

    put(&f, "\x1b[?1;5;25h\x1b[?25l\x1b=\x1b[20h\x1b[3 q");
    rt_term_state(f.t, &state);
    CHECK(state.app_cursor && state.reverse_screen && !state.cursor_visible);
    CHECK(state.app_keypad && state.new_line);
    CHECK_INT(state.cursor_style, RT_CURSOR_BLINK_UNDERLINE);
    /* The alternate screen as the C# emulator: 1049 starts empty with the cursor at home and
       brings the cursor back; 47 is not erased; 1047 is erased when it is left; ED 3 leaves
       the screen. */
    put(&f, "AB\x1b[?1049h");
    CHECK_ROW(&f, 0, "");
    CHECK_CURSOR(&f, 0, 0);
    put(&f, "\x1b[5;5Hq\x1b[?1049l");
    CHECK_ROW(&f, 0, "AB");
    CHECK_CURSOR(&f, 0, 2);
    put(&f, "\x1b[?47h");
    CHECK_CELL(&f, 4, 4, 'q', 0);
    put(&f, "\x1b[?47l\x1b[?1047h");
    CHECK_CELL(&f, 4, 4, 'q', 0);
    put(&f, "\x1b[?1047l\x1b[?47h");
    CHECK_CELL(&f, 4, 4, ' ', 0);
    put(&f, "\x1b[?47l\x1b[3J");
    CHECK_ROW(&f, 0, "AB");
    put(&f, "\x1b[4h\x1b[1;1HX");
    CHECK_ROW(&f, 0, "XAB");
    CHECK_INT(f.unhandled, 0);
    put(&f, "\x1b[?2l\x1b[99z");
    CHECK_INT(f.unhandled, 2);
    close_fixture(&f);
}

static void test_colors(void)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    put(&f, "\x1b[1;31;44mA\x1b[38;5;200mB\x1b[48;2;1;2;3mC\x1b[39;49;22mD");
    CHECK_INT(rt_term_row(f.t, 0)[0].fg, 0x101);
    CHECK_INT(rt_term_row(f.t, 0)[0].bg, 0x401);
    CHECK_INT(rt_term_row(f.t, 0)[1].fg, 0xC801);
    CHECK_INT(rt_term_row(f.t, 0)[2].bg, 0x03020102);
    CHECK_INT(rt_term_row(f.t, 0)[3].fg, 0);
    CHECK_CELL(&f, 0, 3, 'D', 0);
    close_fixture(&f);
}

/* UTF-8, also cut in two and wrong. */
static void test_utf8(void)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    put_bytes(&f, "\xC3", 1);
    put_bytes(&f,
              "\x86\xE2\x94\x80\xC3"
              "A\xFF",
              7);
    CHECK_CELL(&f, 0, 0, 0xC6, 0);
    CHECK_CELL(&f, 0, 1, 0x2500, 0);
    CHECK_CELL(&f, 0, 2, 0xFFFD, 0);
    CHECK_CELL(&f, 0, 3, 'A', 0);
    CHECK_CELL(&f, 0, 4, 0xFFFD, 0);
    close_fixture(&f);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"size", test_size},
        {"wrap", test_wrap},
        {"new_line_mode", test_new_line_mode},
        {"region", test_region},
        {"origin", test_origin},
        {"save", test_save},
        {"sets", test_sets},
        {"answers", test_answers},
        {"lamps_and_lines", test_lamps_and_lines},
        {"controls_inside", test_controls_inside},
        {"modes", test_modes},
        {"colors", test_colors},
        {"utf8", test_utf8},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

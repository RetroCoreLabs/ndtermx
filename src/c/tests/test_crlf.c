/*
 * test_crlf.c - CR and LF from the host, and the Return keys, against the TDV 2200/9 S firmware.
 *
 * What the real terminal does (src/shared/spec/tdv2200, measured on the firmware):
 *   CR  goes to column 0 of the same row                        host-sequences.json ?-c0-top-0D
 *   LF  goes one row down and KEEPS the column                  ?-c0-top-0A
 *   LF  on the bottom row rolls, the column is kept             ?-row24-lf
 *   CR LF after 80 characters goes to the start of the next row ?-col79-crlf
 *   RETURN and the keypad's ENTER send CR and nothing else      keys.json C13, B54
 *   LF key and CTRL+J send LF, CTRL+M sends CR                  keys.json D13, C7, B7
 * test_tdv_spec runs those cases one by one. Here are the streams a host really sends: long
 * listings, reads cut at any byte, and the late LF of a terminal that sends CR LF for Return.
 * CR or LF inside ESC [, CSI 32 h and l, and RETURN with Echo Internal: the test_measured_ cases
 * at the end, measured on the firmware on 22 December 2026.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "test_support.h"

#include <stdio.h>
#include <string.h>

#include "retroterm/rt_keys.h"
#include "retroterm/rt_screen.h"

static const RtModel k_models[] = {RT_MODEL_TDV2200, RT_MODEL_VT100};
#define MODELS (sizeof k_models / sizeof k_models[0])

/* CR, LF and both orders of the two, on every terminal kind. */
static void test_basics(void)
{
    for (size_t m = 0u; m < MODELS; m++)
    {
        Fixture f = open_fixture(k_models[m], NULL);

        put(&f, "ABCD\r");
        CHECK_CURSOR(&f, 0, 0);
        put(&f, "X\n"); /* LF keeps the column */
        CHECK_CURSOR(&f, 1, 1);
        put(&f, "Y\r\nZ");
        CHECK_CURSOR(&f, 2, 1);
        put(&f, "\n\rQ"); /* LF CR ends at the same place as CR LF */
        CHECK_CURSOR(&f, 3, 1);
        put(&f, "\r\r\nR"); /* a second CR changes nothing */
        CHECK_CURSOR(&f, 4, 1);
        CHECK_ROW(&f, 0, "XBCD");
        CHECK_ROW(&f, 1, " Y");
        CHECK_ROW(&f, 2, "Z");
        CHECK_ROW(&f, 3, "Q");
        CHECK_ROW(&f, 4, "R");
        close_fixture(&f);
    }
}

/* A listing longer than the screen: every line starts in column 0, before and after it rolls. */
static void test_listing(void)
{
    for (size_t m = 0u; m < MODELS; m++)
    {
        Fixture f = open_fixture(k_models[m], NULL);
        const int rows = rt_term_rows(f.t);
        char line[32];

        for (int i = 0; i < 60; i++)
        {
            (void)snprintf(line, sizeof line, "FILE-%02d:SYMB;1\r\n", i);
            put(&f, line);
        }
        for (int row = 0; row < (rows - 1); row++)
        {
            (void)snprintf(line, sizeof line, "FILE-%02d:SYMB;1", 60 - (rows - 1) + row);
            CHECK_ROW(&f, row, line);
        }
        CHECK_CURSOR(&f, rows - 1, 0);
        close_fixture(&f);
    }
}

/* A line of exactly 80 characters and CR LF: no empty row between, and none eaten. */
static void test_full_line(void)
{
    char line[81];

    memset(line, 'A', sizeof line - 1u);
    line[80] = '\0';
    for (size_t m = 0u; m < MODELS; m++)
    {
        Fixture f = open_fixture(k_models[m], NULL);

        put(&f, line);
        put(&f, "\r\nNEXT\r\n");
        CHECK_ROW(&f, 0, line);
        CHECK_ROW(&f, 1, "NEXT");
        CHECK_CURSOR(&f, 2, 0);
        close_fixture(&f);
    }
}

/* The network and the serial line cut a stream anywhere: CR in one read and LF in the next. The
   screen must be the same as from one read, for a cut at every byte and for single bytes. */
static void test_cut_anywhere(void)
{
    static const char k_stream[] = "@LIST-FILES\r\n\r\nFILE  1 : (PACK-ONE:SYSTEM)\r\n"
                                   "\x1b[1mBOLD\x1b[0m\r\n\x1b[4;10HMID\r\n\nLAST\r";
    const size_t length = sizeof k_stream - 1u;

    for (size_t m = 0u; m < MODELS; m++)
    {
        static RtScreen whole;
        static RtScreen cut;
        Fixture a = open_fixture(k_models[m], NULL);

        memset(&whole, 0, sizeof whole);
        put_bytes(&a, k_stream, length);
        (void)rt_term_copy(a.t, &whole);
        for (size_t at = 0u; at <= length; at++)
        {
            Fixture b = open_fixture(k_models[m], NULL);

            if (at < length)
            {
                put_bytes(&b, k_stream, at);
                put_bytes(&b, &k_stream[at], length - at);
            }
            else
            {
                for (size_t i = 0u; i < length; i++)
                {
                    put_bytes(&b, &k_stream[i], 1u);
                }
            }
            memset(&cut, 0, sizeof cut);
            (void)rt_term_copy(b.t, &cut);
            bool same = true;

            for (int row = 0; row < whole.rows; row++)
            {
                for (int col = 0; col < whole.cols; col++)
                {
                    same = same && (whole.cells[row][col].codepoint ==
                                    cut.cells[row][col].codepoint);
                }
            }
            check_int((long)(same ? 0u : (at + 1u)), 0, __LINE__, "cut at byte + 1");
            close_fixture(&b);
        }
        close_fixture(&a);
    }
}

/* What Ronny saw on the board (14 December 2026): Return set to send CR LF. The host takes the
   CR; the LF is the first byte typed at the next prompt and comes back alone, and the line after
   it starts under the prompt instead of at the left. The real terminal draws these bytes the same
   way, so the terminal is right and Return must send CR alone. */
static void test_late_linefeed(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "@DIR\r\nFILE-1\r\n@"); /* Return sent CR */
    CHECK_ROW(&f, 2, "@");
    CHECK_CURSOR(&f, 2, 1);
    put(&f, "\n"
            "UNKNOWN\r\n@"); /* the late LF, echoed */
    CHECK_ROW(&f, 3, " UNKNOWN");
    CHECK_ROW(&f, 4, "@");
    close_fixture(&f);
}

/* The keys of the PC that send CR and LF, with Extended Control on and off. */
static void test_keys_send(void)
{
    static const struct
    {
        int host;
        unsigned mods;
        uint8_t byte;
    } k_keys[] = {
        {RT_HOST_RETURN, 0u, 0x0Du},
        {RT_HOST_RETURN, RT_MOD_SHIFT, 0x0Du},
        {RT_HOST_RETURN, RT_MOD_CTRL, 0x0Du},
        {RT_HOST_RETURN, RT_MOD_CTRL | RT_MOD_SHIFT, 0x0Du},
        {RT_HOST_PAD_ENTER, 0u, 0x0Du},
        {RT_HOST_PAD_ENTER, RT_MOD_SHIFT, 0x0Du},
        {'M', RT_MOD_CTRL, 0x0Du},
        {'J', RT_MOD_CTRL, 0x0Au},
    };

    for (size_t i = 0u; i < (sizeof k_keys / sizeof k_keys[0]); i++)
    {
        for (int extended = 0; extended < 2; extended++)
        {
            const RtKeyModes modes = {.extended = extended != 0};
            uint8_t bytes[RT_KEYS_MAX];
            const RtKeyPress press =
                rt_keys_tdv_host(k_keys[i].host, k_keys[i].mods, &modes, bytes, sizeof bytes);

            check_int(press.bytes, 1, __LINE__, "one byte");
            check_int(bytes[0], k_keys[i].byte, __LINE__, "CR or LF");
        }
    }
    /* the keypad's ENTER with Ctrl: the keyboard sends nothing */
    for (int extended = 0; extended < 2; extended++)
    {
        const RtKeyModes modes = {.extended = extended != 0};
        uint8_t bytes[RT_KEYS_MAX];

        CHECK_INT(
            rt_keys_tdv_host(RT_HOST_PAD_ENTER, RT_MOD_CTRL, &modes, bytes, sizeof bytes).bytes,
            RT_KEYS_E_NOTHING);
    }
}

/*
 * The cases measured on the TDV 2200/9 S firmware on 22 December 2026 (RetroCore runs U93 and U32,
 * a fresh boot per case, the host bytes one at a time; the raw log is
 * docs/spec/TDV1200/ROM/measured-cr-lf-so-csi-x-2026-12-22.txt in the C# RetroTerm repository).
 * State A is set-up Extended Control Off with Graphic Rendition Attr, state B Extended Control On
 * with Graphic Rendition SGR. Rows and columns here count from 0; the log counts from 1.
 */
static Fixture measured_fixture(bool state_b, bool crlf)
{
    const RtSwitches sw = {.extended = state_b,
                           .grm = state_b ? RT_GRM_SGR : RT_GRM_ATTR,
                           .cr_is_crlf = crlf,
                           .national = RT_NATIONAL_NORWEGIAN}; /* the set-ups measured */

    return open_fixture(RT_MODEL_TDV2200, &sw);
}

/* The two stored bytes of a cell. */
static void check_stored(const Fixture *f, int row, int col, int stored, int page, int line)
{
    const RtCell *cell = &rt_term_row(f->t, row)[col];

    check_int(cell->tdv_char, stored, line, "stored character");
    check_int(cell->tdv_page, page, line, "stored attribute");
}

/* Host 41 42 0D 43: CR goes to column 0, and with set-up CRLF to column 0 of the next row. Log
   "(b) host 41 42 0D 43" of all four set-ups. */
static void test_measured_host_cr(void)
{
    for (int b = 0; b < 2; b++)
    {
        for (int crlf = 0; crlf < 2; crlf++)
        {
            Fixture f = measured_fixture(b != 0, crlf != 0);

            put(&f, "AB\rC");
            if (crlf != 0)
            {
                CHECK_ROW(&f, 0, "AB");
                CHECK_ROW(&f, 1, "C");
                CHECK_CURSOR(&f, 1, 1);
            }
            else
            {
                CHECK_ROW(&f, 0, "CB");
                CHECK_CURSOR(&f, 0, 1);
            }
            close_fixture(&f);
        }
    }
}

/* CSI 32 h sets CRLF and CSI 32 l sets CR, in state B: nothing is sent and the cursor stays.
   Log "(c) after CSI 32h" and "(c) after CSI 32l" of set-ups B CR and B CRLF. */
static void test_measured_csi_32(void)
{
    for (int crlf = 0; crlf < 2; crlf++)
    {
        Fixture f = measured_fixture(true, crlf != 0);

        put(&f, "\x1b[32h");
        CHECK_CURSOR(&f, 0, 0);
        CHECK_STR(f.sent, "");
        put(&f, "AB\rC");
        CHECK_ROW(&f, 1, "C");
        CHECK_CURSOR(&f, 1, 1);
        close_fixture(&f);

        f = measured_fixture(true, crlf != 0);
        put(&f, "\x1b[32l");
        CHECK_CURSOR(&f, 0, 0);
        CHECK_STR(f.sent, "");
        put(&f, "AB\rC");
        CHECK_ROW(&f, 0, "CB");
        CHECK_CURSOR(&f, 0, 1);
        close_fixture(&f);
    }
}

/* State B: CR or LF inside ESC [ does not act, and ends the sequence; what follows is text.
   41 42 1B 5B 0D 31 6D 41 shows A B 1 m A with the cursor after it, with CR and with CRLF.
   Without the control, ESC [ 1 m is SGR and only A is shown. Log "(d)" of set-ups B CR, B CRLF. */
static void test_measured_control_in_csi_state_b(void)
{
    static const char *const k_controls[] = {"\r", "\n"};

    for (int crlf = 0; crlf < 2; crlf++)
    {
        for (size_t c = 0u; c < 2u; c++)
        {
            Fixture f = measured_fixture(true, crlf != 0);
            char text[16];

            (void)snprintf(text, sizeof text, "AB\x1b[%s1mA", k_controls[c]);
            put(&f, text);
            CHECK_ROW(&f, 0, "AB1mA");
            CHECK_ROW(&f, 1, "");
            CHECK_CURSOR(&f, 0, 5);
            close_fixture(&f);
        }
        Fixture f = measured_fixture(true, crlf != 0);

        put(&f, "AB\x1b[1mA");
        CHECK_ROW(&f, 0, "ABA");
        CHECK_CURSOR(&f, 0, 3);
        close_fixture(&f);
    }
}

/* State A: ESC [ is no sequence, the [ is drawn (stored 02/40, the national position) and CR and
   LF after it act as anywhere. Log "(d)" of set-ups A CR and A CRLF. */
static void test_measured_control_after_esc_state_a(void)
{
    for (int crlf = 0; crlf < 2; crlf++)
    {
        Fixture f = measured_fixture(false, crlf != 0);

        put(&f, "AB\x1b[1mA");
        CHECK_ROW(&f, 0, "AB[1mA");
        check_stored(&f, 0, 2, 0x02, 0x40, __LINE__);
        CHECK_CURSOR(&f, 0, 6);
        close_fixture(&f);

        f = measured_fixture(false, crlf != 0);
        put(&f, "AB\x1b[\r1mA");
        if (crlf != 0)
        {
            CHECK_ROW(&f, 0, "AB[");
            CHECK_ROW(&f, 1, "1mA");
            CHECK_CURSOR(&f, 1, 3);
        }
        else
        {
            CHECK_ROW(&f, 0, "1mA");
            CHECK_CURSOR(&f, 0, 3);
        }
        close_fixture(&f);

        f = measured_fixture(false, crlf != 0);
        put(&f, "AB\x1b[\n1mA");
        CHECK_ROW(&f, 0, "AB[");
        CHECK_ROW(&f, 1, "   1mA");
        CHECK_CURSOR(&f, 1, 6);
        close_fixture(&f);
    }
}

/* RETURN sends 0D alone in every set-up and after CSI 32 h or l (log "(a) RETURN C13" and
   "(c) RETURN after CSI 32h/l"); the key does not look at the terminal's switches. With Echo
   Internal and CRLF the cursor goes to column 0 of the next row (log "Q1(e) echo"): the program's
   local echo feeds the sent 0D to the terminal (shared/ui/session.c), so the CR of the terminal
   does that; here the 0D is fed as the echo would. */
static void test_measured_return_and_echo(void)
{
    for (int crlf = 0; crlf < 2; crlf++)
    {
        for (int extended = 0; extended < 2; extended++)
        {
            const RtKeyModes modes = {.extended = extended != 0};
            uint8_t bytes[RT_KEYS_MAX];
            const RtKeyPress press =
                rt_keys_tdv_host(RT_HOST_RETURN, 0u, &modes, bytes, sizeof bytes);

            check_int(press.bytes, 1, __LINE__, "one byte");
            check_int(bytes[0], 0x0D, __LINE__, "CR");
        }
        Fixture f = measured_fixture(false, crlf != 0);

        put(&f, "\r");
        CHECK_CURSOR(&f, (crlf != 0) ? 1 : 0, 0);
        close_fixture(&f);
    }
}

/* State B: CR or LF after a parameter inside ESC [ does not act and ends the sequence; the final
   byte that follows is text. 41 42 1B 5B 31 0D 6D 41, the same with 0A, and 41 42 1B 5B 31 3B 0D
   6D 41 show A B m A with the cursor in column 5 (from 1), with set-up CR and CRLF alike.
   Measured 23 December 2026 on the 9 S firmware (measured-open-cases-2026-12-23.txt, cases 1.0
   to 1.5, in the RetroTerm repository, docs/spec/TDV1200/ROM). */
static void test_measured_control_after_parameter_state_b(void)
{
    static const char *const k_streams[] = {"AB\x1b[1\rmA", "AB\x1b[1\nmA", "AB\x1b[1;\rmA"};

    for (int crlf = 0; crlf < 2; crlf++)
    {
        for (size_t s = 0u; s < (sizeof k_streams / sizeof k_streams[0]); s++)
        {
            Fixture f = measured_fixture(true, crlf != 0);

            put(&f, k_streams[s]);
            CHECK_ROW(&f, 0, "ABmA");
            CHECK_ROW(&f, 1, "");
            CHECK_CURSOR(&f, 0, 4);
            CHECK_STR(f.sent, "");
            close_fixture(&f);
        }
    }
}

/* State B: CR or LF after an intermediate byte inside ESC [ ends the sequence the same way and
   does not act; the byte that follows is text. HELLO, then ESC [ SP CR, ESC [ SP LF, ESC [ 1 SP CR,
   ESC [ 1 SP LF or ESC [ ! CR, then X: row 1 is HELLOX with the cursor in row 1 column 7 (from 1).
   Measured 24 December 2026 on the 9 S firmware in RetroCore (Tdv2200CrLfAfterIntermediateTests,
   RetroCore repository, Nuget/RetroCore.Machines.TDV2200/tests; RetroTerm commit d340ff22). */
static void test_measured_control_after_intermediate_state_b(void)
{
    static const char *const k_cases[] = {"\x1b[ \r", "\x1b[ \n", "\x1b[1 \r", "\x1b[1 \n",
                                          "\x1b[!\r"};

    for (size_t c = 0u; c < (sizeof k_cases / sizeof k_cases[0]); c++)
    {
        Fixture f = measured_fixture(true, false);

        put(&f, "HELLO");
        put(&f, k_cases[c]);
        put(&f, "X");
        CHECK_ROW(&f, 0, "HELLOX");
        CHECK_ROW(&f, 1, "");
        CHECK_CURSOR(&f, 0, 6);
        CHECK_STR(f.sent, "");
        close_fixture(&f);
    }
}

/* CR on row 25 in state B: CSI 25;5 H, A, CR, B. Set-up CRLF and Roll: the screen rolls one row
   (row 25 goes to row 24, row 1 is lost) and B is in column 1 of row 25. Set-up CRLF after
   CSI 47 h (Page): nothing rolls, B goes over column 1 of row 25. Set-up CR: no roll either.
   Measured 23 December 2026 on the 9 S firmware (measured-open-cases-2026-12-23.txt, cases 2.0
   to 2.2). */
static void test_measured_cr_on_row_25(void)
{
    for (int c = 0; c < 3; c++)
    {
        const bool crlf = (c != 2);
        const bool page = (c == 1);
        Fixture f = measured_fixture(true, crlf);

        if (page)
        {
            put(&f, "\x1b[47h");
        }
        put(&f, "\x1b[1;1HROW1TEXT\x1b[25;1HROW25XYZ\x1b[25;5HA\r");
        CHECK_CURSOR(&f, 24, 0);
        put(&f, "B");
        CHECK_CURSOR(&f, 24, 1);
        if (crlf && !page)
        {
            CHECK_ROW(&f, 0, "");
            CHECK_ROW(&f, 23, "ROW2AXYZ");
            CHECK_ROW(&f, 24, "B");
        }
        else
        {
            CHECK_ROW(&f, 0, "ROW1TEXT");
            CHECK_ROW(&f, 23, "");
            CHECK_ROW(&f, 24, "BOW2AXYZ");
        }
        close_fixture(&f);
    }
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"basics", test_basics},           {"listing", test_listing},
        {"full_line", test_full_line},     {"cut_anywhere", test_cut_anywhere},
        {"late_linefeed", test_late_linefeed}, {"keys_send", test_keys_send},
        {"measured_host_cr", test_measured_host_cr},
        {"measured_csi_32", test_measured_csi_32},
        {"measured_control_in_csi_state_b", test_measured_control_in_csi_state_b},
        {"measured_control_after_esc_state_a", test_measured_control_after_esc_state_a},
        {"measured_return_and_echo", test_measured_return_and_echo},
        {"measured_control_after_parameter_state_b",
         test_measured_control_after_parameter_state_b},
        {"measured_control_after_intermediate_state_b",
         test_measured_control_after_intermediate_state_b},
        {"measured_cr_on_row_25", test_measured_cr_on_row_25},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

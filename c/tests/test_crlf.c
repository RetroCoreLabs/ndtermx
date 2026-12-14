/*
 * test_crlf.c - CR and LF from the host, and the Return keys, against the TDV 2200/9 S firmware.
 *
 * What the real terminal does (spec/tdv2200, measured on the firmware):
 *   CR  goes to column 0 of the same row                        host-sequences.json ?-c0-top-0D
 *   LF  goes one row down and KEEPS the column                  ?-c0-top-0A
 *   LF  on the bottom row rolls, the column is kept             ?-row24-lf
 *   CR LF after 80 characters goes to the start of the next row ?-col79-crlf
 *   RETURN and the keypad's ENTER send CR and nothing else      keys.json C13, B54
 *   LF key and CTRL+J send LF, CTRL+M sends CR                  keys.json D13, C7, B7
 * test_tdv_spec runs those cases one by one. Here are the streams a host really sends: long
 * listings, reads cut at any byte, and the late LF of a terminal that sends CR LF for Return.
 * Not measured, so not tested: CR or LF in the middle of an escape sequence.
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

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"basics", test_basics},           {"listing", test_listing},
        {"full_line", test_full_line},     {"cut_anywhere", test_cut_anywhere},
        {"late_linefeed", test_late_linefeed}, {"keys_send", test_keys_send},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

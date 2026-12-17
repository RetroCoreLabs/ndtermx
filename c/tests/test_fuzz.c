/*
 * test_fuzz.c - random bytes, mostly sequences; after each the state must make sense. The point
 * is a run under valgrind and the sanitizers.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <stdio.h>

#include "retroterm/rt_screen.h"
#include "test_support.h"

#define ROUNDS 200
#define TOKENS 300

static uint32_t s_seed = 0x5EED2200u;

static uint32_t next_random(uint32_t limit)
{
    s_seed ^= s_seed << 13u;
    s_seed ^= s_seed >> 17u;
    s_seed ^= s_seed << 5u;
    return s_seed % limit;
}

/* Write one random sequence, control code or text into a buffer; returns its length. */
static size_t make_token(char *out, size_t size)
{
    static const char *const k_marks[] = {"", "", "", "", "?", ">"};
    static const char k_lead[] = "#()*+%";
    int written = 0;

    switch (next_random(6))
    {
    case 0:
    case 1:
        written = snprintf(out, size, "\x1b[%s%u;%u;%u;%u%c", k_marks[next_random(6)],
                           (unsigned)next_random(30), (unsigned)next_random(140),
                           (unsigned)next_random(30), (unsigned)next_random(90),
                           (char)(0x40u + next_random(63)));
        break;
    case 2:
        written = snprintf(out, size, "\x1b[%s%u%c", k_marks[next_random(6)],
                           (unsigned)next_random(300), (char)(0x20u + next_random(95)));
        break;
    case 3:
        written = snprintf(out, size, "\x1b%c", (char)(0x20u + next_random(95)));
        break;
    case 4:
        written = snprintf(out, size, "\x1b%c%c", k_lead[next_random(6)],
                           (char)(0x30u + next_random(16)));
        break;
    default:
        for (; written < 12; written++)
        {
            out[written] = (char)next_random(256);
        }
        break;
    }
    return (size_t)written;
}

static void check_state(const RtTerm *t)
{
    RtState state;
    bool ok;

    rt_term_state(t, &state);
    ok = (state.row >= 0) && (state.row < rt_term_rows(t)) && (state.col >= 0) &&
         (state.col < rt_term_cols(t));
    for (int row = 0; ok && (row < rt_term_rows(t)); row++)
    {
        const RtCell *cells = rt_term_row(t, row);

        for (int col = 0; col < rt_term_cols(t); col++)
        {
            ok = ok && ((cells[col].font <= 7u) || (cells[col].font == RT_FONT_PAGE)) &&
                 (cells[col].alt_set <= 9u);
        }
    }
    CHECK(ok);
}

static bool is_same_cell(const RtCell *a, const RtCell *b)
{
    return (a->codepoint == b->codepoint) && (a->attrs == b->attrs) && (a->font == b->font) &&
           (a->alt_set == b->alt_set) && (a->field == b->field) && (a->fg == b->fg) &&
           (a->bg == b->bg);
}

/* A copy kept up to date holds what the terminal holds. */
static void check_copy(const RtTerm *t, RtScreen *screen)
{
    RtState state;
    bool ok;

    (void)rt_term_copy(t, screen); /* whether anything changed is not checked here */
    rt_term_state(t, &state);
    ok = (screen->rows == rt_term_rows(t)) && (screen->cols == rt_term_cols(t)) &&
         (screen->state.row == state.row) && (screen->state.col == state.col) &&
         (screen->state.reverse_screen == state.reverse_screen);
    for (int lamp = 0; lamp < RT_LAMPS; lamp++)
    {
        ok = ok && (screen->lamps[lamp] == rt_term_lamp(t, lamp));
    }
    for (int row = 0; ok && (row < rt_term_rows(t)); row++)
    {
        ok = screen->sizes[row] == rt_term_line_size(t, row);
        for (int col = 0; ok && (col < rt_term_cols(t)); col++)
        {
            ok = is_same_cell(&screen->cells[row][col], &rt_term_row(t, row)[col]);
        }
    }
    CHECK(ok);
}

static void run_model(RtModel model)
{
    for (int round = 0; round < ROUNDS; round++)
    {
        static RtScreen screen;
        Fixture f = open_fixture(model, NULL);

        memset(&screen, 0, sizeof screen);
        for (int i = 0; i < TOKENS; i++)
        {
            char token[64];
            size_t length = make_token(token, sizeof token);

            put_bytes(&f, token, length);
            rt_term_clear_key(f.t); /* a privacy message would keep the rest waiting */
            if ((i % 8) == 0)
            {
                check_copy(f.t, &screen);
            }
        }
        check_copy(f.t, &screen);
        check_state(f.t);
        CHECK_INT(rt_term_unhandled(f.t) <= (uint32_t)f.unhandled, true);
        close_fixture(&f);
    }
}

static void test_tdv2200(void)
{
    run_model(RT_MODEL_TDV2200);
}

static void test_vt100(void)
{
    run_model(RT_MODEL_VT100);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {{"tdv2200", test_tdv2200}, {"vt100", test_vt100}};

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

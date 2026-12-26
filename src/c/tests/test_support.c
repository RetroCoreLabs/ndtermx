/*
 * test_support.c - checks and a terminal with recording callbacks for the test programs.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "test_support.h"

#include <stdio.h>
#include <stdlib.h>

struct Recorder
{
    char sent[1024];
    char last_unhandled[128];
    int bells;
    int lines_off;
    int unhandled;
};

static int s_failures;
static int s_checks;

static void on_send(void *ctx, const uint8_t *data, size_t length)
{
    struct Recorder *r = ctx;
    size_t used = strlen(r->sent);

    if ((used + length) < sizeof r->sent)
    {
        memcpy(&r->sent[used], data, length);
        r->sent[used + length] = '\0';
    }
}

static void on_bell(void *ctx)
{
    ((struct Recorder *)ctx)->bells++;
}

static void on_line_off(void *ctx, const RtCell *cells, int cols)
{
    (void)cells;
    (void)cols;
    ((struct Recorder *)ctx)->lines_off++;
}

static void on_unhandled(void *ctx, const char *name)
{
    struct Recorder *r = ctx;

    r->unhandled++;
    /* A cut name only makes a check fail. */
    (void)snprintf(r->last_unhandled, sizeof r->last_unhandled, "%s", name);
}

Fixture open_fixture(RtModel model, const RtSwitches *sw)
{
    struct Recorder *r = calloc(1, sizeof *r);
    RtCallbacks callbacks = {.ctx = r,
                             .send = on_send,
                             .bell = on_bell,
                             .line_off = on_line_off,
                             .unhandled = on_unhandled};
    Fixture f = {.recorder = r};

    f.t = (r != NULL) ? rt_term_create(model, sw, &callbacks) : NULL;
    if (f.t == NULL)
    {
        printf("no memory\n");
        exit(2);
    }
    f.sent = r->sent;
    f.last_unhandled = r->last_unhandled;
    return f;
}

void close_fixture(Fixture *f)
{
    rt_term_destroy(f->t);
    free(f->recorder);
}

void put_bytes(Fixture *f, const char *bytes, size_t length)
{
    rt_term_feed(f->t, (const uint8_t *)bytes, length);
    f->bells = f->recorder->bells;
    f->lines_off = f->recorder->lines_off;
    f->unhandled = f->recorder->unhandled;
}

void put(Fixture *f, const char *text)
{
    put_bytes(f, text, strlen(text));
}

void check_true(bool ok, int line, const char *text)
{
    s_checks++;
    if (!ok)
    {
        s_failures++;
        printf("  line %d: %s\n", line, text);
    }
}

void check_int(long got, long want, int line, const char *text)
{
    char message[200];

    /* A cut message is still a message. */
    (void)snprintf(message, sizeof message, "%s is %ld, expected %ld", text, got, want);
    check_true(got == want, line, message);
}

void check_str(const char *got, const char *want, int line)
{
    check_true(strcmp(got, want) == 0, line, "text differs");
    if (strcmp(got, want) != 0)
    {
        printf("  got \"%s\", expected \"%s\"\n", got, want);
    }
}

void check_cell(const Fixture *f, int row, int col, long cp, long attrs, int line)
{
    const RtCell *cell = &rt_term_row(f->t, row)[col];

    check_int((long)cell->codepoint, cp, line, "character");
    check_int((long)cell->attrs, attrs, line, "attributes");
}

void check_row(const Fixture *f, int row, const char *want, int line)
{
    char text[RT_MAX_COLS + 1];
    int cols = rt_term_cols(f->t);

    for (int col = 0; col < cols; col++)
    {
        uint32_t cp = rt_term_row(f->t, row)[col].codepoint;

        text[col] = (char)(((cp >= 0x20u) && (cp < 0x7Fu)) ? cp : '?');
    }
    while ((cols > 0) && (text[cols - 1] == ' '))
    {
        cols--;
    }
    text[cols] = '\0';
    check_str(text, want, line);
}

void check_cursor(const Fixture *f, int row, int col, int line)
{
    RtState state;

    rt_term_state(f->t, &state);
    check_int(state.row, row, line, "cursor row");
    check_int(state.col, col, line, "cursor column");
}

int run_tests(const TestCase *tests, size_t count, const char *filter)
{
    int run = 0;
    int failed = 0;

    for (size_t i = 0; i < count; i++)
    {
        int before = s_failures;

        if ((filter != NULL) && (strstr(tests[i].name, filter) == NULL))
        {
            continue;
        }
        run++;
        tests[i].run();
        if (s_failures != before)
        {
            failed++;
            printf("FAILED %s\n", tests[i].name);
        }
    }
    printf("%d tests run, %d failed, %d checks\n", run, failed, s_checks);
    return ((failed == 0) && (run > 0)) ? 0 : 1;
}

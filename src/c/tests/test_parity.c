/*
 * test_parity.c - feed the streams of cases.txt and compare with what the TypeScript emulators
 * did. known-differences.txt names the cases where a manual says something else than TS; such a
 * case must differ, and the manual's value is checked in test_tdv.c and test_vt100.c.
 *
 * cases-csharp.txt holds the same streams and what the C# emulators did, written by the tool
 * CParityCases of the RetroTerm repository. Its line "format unicode" makes this program write a
 * cell as that tool does: the Unicode character, but for sets 2 to 4 the code, and a national
 * letter in set 0.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "retroterm/rt_term.h"

#define TEXT_MAX  65536
#define KNOWN_MAX 400

typedef struct
{
    char text[TEXT_MAX];
    size_t used;
} Text;

typedef struct
{
    char sent[2048];
    char title[256];
    int bells;
} Host;

static char s_known[KNOWN_MAX][64];
static int s_known_count;
static bool s_unicode; /* the case file has "format unicode" */

static void append(Text *out, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void append(Text *out, const char *format, ...)
{
    va_list args;
    int written;

    va_start(args, format);
    written = vsnprintf(&out->text[out->used], sizeof out->text - out->used, format, args);
    va_end(args);
    if ((written < 0) || ((size_t)written >= (sizeof out->text - out->used)))
    {
        printf("text too long\n");
        exit(2);
    }
    out->used += (size_t)written;
}

static void on_send(void *ctx, const uint8_t *data, size_t length)
{
    Host *host = ctx;
    size_t used = strlen(host->sent);

    for (size_t i = 0; (i < length) && ((used + 3u) < sizeof host->sent); i++)
    {
        used += (size_t)snprintf(&host->sent[used], sizeof host->sent - used, "%02x", data[i]);
    }
}

static void on_bell(void *ctx)
{
    ((Host *)ctx)->bells++;
}

static void on_title(void *ctx, const char *text)
{
    Host *host = ctx;

    /* Titles of the cases are short. */
    (void)snprintf(host->title, sizeof host->title, "%s", text);
}

static void dump_row(Text *out, const RtTerm *t, int row)
{
    char previous[64] = "";
    bool any = false;

    for (int col = 0; col < rt_term_cols(t); col++)
    {
        const RtCell *cell = &rt_term_row(t, row)[col];
        char pen[64];

        /* Three numbers and commas fit. */
        const bool rom_set = (cell->font >= 2u) && (cell->font <= 4u);
        const bool raw = !s_unicode || (cell->alt_set != 0u) || rom_set;
        const uint32_t code = raw ? cell->codepoint : rt_cell_unicode(cell);
        const unsigned font = (s_unicode && (cell->font >= 5u)) ? 0u : cell->font;

        (void)snprintf(pen, sizeof pen, "%x,%u,%u,%u", cell->attrs, (unsigned)cell->fg,
                       (unsigned)cell->bg, font);
        if ((code == 0x20u) && (strcmp(pen, "0,0,0,0") == 0))
        {
            previous[0] = '\0';
            continue;
        }
        if (!any)
        {
            append(out, "row %d", row);
            any = true;
        }
        if (strcmp(pen, previous) != 0)
        {
            append(out, " %d:%s:", col, pen);
            memcpy(previous, pen, sizeof previous);
        }
        else
        {
            append(out, ",");
        }
        append(out, "%x", (unsigned)code);
    }
    if (rt_term_line_size(t, row) != RT_LINE_SINGLE)
    {
        if (!any)
        {
            append(out, "row %d", row);
        }
        append(out, " size %d", (int)rt_term_line_size(t, row));
        any = true;
    }
    if (any)
    {
        append(out, "\n");
    }
}

/* Run one stream and write the state as gen-cases.mjs does. */
static void run_case(const char *model, const char *hex, Text *out)
{
    bool tdv = (strcmp(model, "tdv2200") == 0);
    RtModel kind = tdv ? RT_MODEL_TDV2200 : RT_MODEL_VT100;
    RtSwitches switches = rt_term_default_switches(kind);
    Host host = {.bells = 0};
    RtCallbacks callbacks = {.ctx = &host, .send = on_send, .bell = on_bell, .title = on_title};
    RtState state;
    unsigned byte = 0u;

    switches.end_wrap = true; /* TS starts with wrap on */
    RtTerm *t = rt_term_create(kind, &switches, &callbacks);

    if (t == NULL)
    {
        printf("no memory\n");
        exit(2);
    }
    for (; sscanf(hex, "%2x", &byte) == 1; hex += 2)
    {
        uint8_t data = (uint8_t)byte;

        rt_term_feed(t, &data, 1u);
    }
    rt_term_state(t, &state);
    append(out, "cursor %d %d %d\nsent %s\nbell %d\ntitle %s\n", state.row, state.col,
           state.cursor_visible ? 1 : 0, host.sent, host.bells, host.title);
    for (int row = 0; row < rt_term_rows(t); row++)
    {
        dump_row(out, t, row);
    }
    rt_term_destroy(t);
}

static int load_known(const char *path)
{
    FILE *file = fopen(path, "r");
    char line[512];

    if (file == NULL)
    {
        return -1;
    }
    while ((s_known_count < KNOWN_MAX) && (fgets(line, sizeof line, file) != NULL))
    {
        if ((line[0] != '#') && (sscanf(line, "%63s", s_known[s_known_count]) == 1))
        {
            s_known_count++;
        }
    }
    return fclose(file);
}

static bool is_known(const char *id)
{
    for (int i = 0; i < s_known_count; i++)
    {
        if (strcmp(s_known[i], id) == 0)
        {
            return true;
        }
    }
    return false;
}

/* Read a case's expected lines up to "end". */
static void read_expected(FILE *file, char *line, size_t size, Text *want)
{
    want->used = 0u;
    want->text[0] = '\0';
    while ((fgets(line, (int)size, file) != NULL) && (strcmp(line, "end\n") != 0))
    {
        append(want, "%s", line);
    }
}

int main(int argc, char **argv)
{
    static char line[TEXT_MAX];
    static Text want;
    static Text got;
    static char id[64];
    static char model[16];
    static char hex[TEXT_MAX];
    int cases = 0;
    int differ = 0;
    int failed = 0;
    FILE *file = (argc > 2) ? fopen(argv[1], "r") : NULL;

    if ((file == NULL) || (load_known(argv[2]) != 0))
    {
        printf("usage: test_parity cases.txt known-differences.txt [-v]\n");
        return 2;
    }
    while (fgets(line, sizeof line, file) != NULL)
    {
        if (strcmp(line, "format unicode\n") == 0)
        {
            s_unicode = true;
        }
        if (sscanf(line, "case %63s %15s %65535s", id, model, hex) != 3)
        {
            continue;
        }
        read_expected(file, line, sizeof line, &want);
        got.used = 0u;
        run_case(model, hex, &got);
        bool same = (strcmp(want.text, got.text) == 0);

        cases++;
        differ += same ? 0 : 1;
        if (same != is_known(id))
        {
            continue;
        }
        failed++;
        printf("FAILED %s: %s\n", id, same ? "listed as a difference, but equal" : "differs");
        if (!same && (argc > 3))
        {
            printf("--- %s\n%s--- C\n%s", s_unicode ? "C#" : "TypeScript", want.text, got.text);
        }
    }
    printf("%d cases run, %d equal to %s, %d listed as different, %d failed\n", cases,
           cases - differ, s_unicode ? "C#" : "TypeScript", s_known_count, failed);
    return ((fclose(file) == 0) && (failed == 0) && (cases > 0)) ? 0 : 1;
}

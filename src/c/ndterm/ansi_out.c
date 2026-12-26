/*
 * ansi_out.c - a copied screen written as ANSI codes and UTF-8.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "ansi_out.h"

#include <stdio.h>
#include <string.h>

#include "writer.h"

#define REPLACEMENT   0xFFFDu
#define PICTURE_FIRST 0x2400u /* SYMBOL FOR NULL; the pictures of 01 to 1F follow */
#define PICTURE_DEL   0x2421u
#define PEN_MAX       64u

uint32_t ansi_out_char(const RtCell *cell)
{
    if ((cell == NULL) || (cell->codepoint == 0u))
    {
        return 0x20u;
    }
    const uint32_t c = rt_cell_unicode(cell);

    if (c == 0u)
    {
        return REPLACEMENT;
    }
    if (c < 0x20u)
    {
        return PICTURE_FIRST + c;
    }
    if (c == 0x7Fu)
    {
        return PICTURE_DEL;
    }
    if (((c >= 0x80u) && (c < 0xA0u)) || ((c >= 0xD800u) && (c <= 0xDFFFu)) || (c > 0x10FFFFu))
    {
        return REPLACEMENT;
    }
    return c;
}

/* The SGR parameters of a colour; base is 30 for the text, 40 for the background. */
static void put_color(Writer *w, RtColor color, int base)
{
    const unsigned kind = color & 0xFFu;
    const int index = (int)((color >> 8u) & 0xFFu);

    if ((kind == 1u) && (index < 8))
    {
        writer_text(w, ";");
        writer_number(w, base + index);
    }
    else if ((kind == 1u) && (index < 16))
    {
        writer_text(w, ";");
        writer_number(w, base + 60 + index - 8); /* 90 to 97, 100 to 107 */
    }
    else if (kind == 1u)
    {
        writer_text(w, ";");
        writer_number(w, base + 8);
        writer_text(w, ";5;");
        writer_number(w, index);
    }
    else if (kind == 2u)
    {
        writer_text(w, ";");
        writer_number(w, base + 8);
        writer_text(w, ";2;");
        writer_number(w, index);
        writer_text(w, ";");
        writer_number(w, (int)((color >> 16u) & 0xFFu));
        writer_text(w, ";");
        writer_number(w, (int)(color >> 24u));
    }
    else
    {
        /* the default colour: SGR 0 has set it */
    }
}

/* The whole pen of a cell as one SGR, starting from 0, so that nothing is left of the last. */
static void put_pen(Writer *w, const RtCell *cell, bool reverse_screen)
{
    static const struct
    {
        uint16_t attr;
        const char *sgr;
    } k_attrs[] = {
        {RT_ATTR_BOLD, ";1"},      {RT_ATTR_DIM, ";2"},   {RT_ATTR_ITALIC, ";3"},
        {RT_ATTR_UNDERLINE, ";4"}, {RT_ATTR_BLINK, ";5"}, {RT_ATTR_HIDDEN, ";8"},
        {RT_ATTR_STRIKE, ";9"},
    };
    const bool reverse = ((cell->attrs & RT_ATTR_REVERSE) != 0u) != reverse_screen;

    writer_text(w, "\x1b[0");
    for (size_t i = 0u; i < (sizeof k_attrs / sizeof k_attrs[0]); i++)
    {
        if ((cell->attrs & k_attrs[i].attr) != 0u)
        {
            writer_text(w, k_attrs[i].sgr);
        }
    }
    if (reverse)
    {
        writer_text(w, ";7");
    }
    put_color(w, cell->fg, 30);
    put_color(w, cell->bg, 40);
    writer_text(w, "m");
}

static void put_line_size(Writer *w, RtLineSize size)
{
    static const char *const k_sizes[] = {"\x1b#5", "\x1b#6", "\x1b#3", "\x1b#4"};

    writer_text(w, k_sizes[((unsigned)size < 4u) ? (unsigned)size : 0u]);
}

/* One row, from its first column, into its own writer. */
static void write_row(Writer *w, const RtScreen *screen, int row, int win_cols)
{
    static const RtCell k_blank = {.codepoint = 0x20u};
    char pen[PEN_MAX] = "";
    const bool single = (screen->sizes[row] == RT_LINE_SINGLE);
    const int cells = single ? screen->cols : (screen->cols / 2);
    const int shown = single ? win_cols : (win_cols / 2);

    writer_cursor(w, row, 0);
    put_line_size(w, screen->sizes[row]);
    for (int col = 0; (col < cells) && (col < shown); col++)
    {
        /* With the video off (STX and ETX of the TDV) the window shows only the background. */
        const RtCell *cell = screen->state.video_on ? &screen->cells[row][col] : &k_blank;
        char next[PEN_MAX];
        Writer p = {next, sizeof next - 1u, 0u, false};

        put_pen(&p, cell, screen->state.reverse_screen);
        next[p.used] = '\0';
        if (strcmp(next, pen) != 0)
        {
            writer_text(w, next);
            memcpy(pen, next, sizeof pen);
        }
        writer_utf8(w, ansi_out_char(cell));
    }
    writer_text(w, "\x1b[0m");
    if (cells < shown)
    {
        writer_text(w, "\x1b[K"); /* what an earlier, longer row left */
    }
}

static void write_status(Writer *w, const char *status, int row, int win_rows, int win_cols)
{
    /* One window row for each line of the text (lines end with LF), as many as fit below the
       screen: the status line and the key row (Ronny, 6 December 2026). */
    for (const char *line = status; (line != NULL) && (row < win_rows); row++)
    {
        int col = 0;

        writer_cursor(w, row, 0);
        writer_text(w, "\x1b#5\x1b[0;7m");
        for (; (line[col] != '\0') && (line[col] != '\n') && (col < win_cols); col++)
        {
            const char c = line[col];

            writer_utf8(w, ((c >= 0x20) && (c <= 0x7E)) ? (uint32_t)c : (uint32_t)'?');
        }
        for (int fill = col; fill < win_cols; fill++)
        {
            writer_text(w, " ");
        }
        writer_text(w, "\x1b[0m");
        line = strchr(line, '\n');
        line = (line != NULL) ? (line + 1) : NULL;
    }
}

/* DECSCUSR: 1 blinking block, 2 block, 3 blinking underline, 4 underline, 5 and 6 the bar. */
static int cursor_shape(RtCursorStyle style)
{
    static const int k_shapes[] = {2, 4, 6, 1, 3, 5};

    return k_shapes[((unsigned)style < 6u) ? (unsigned)style : 0u];
}

void ansi_out_reset(AnsiOut *out)
{
    if (out != NULL)
    {
        out->valid = false;
    }
}

/* Write the rows that changed; a row that does not fit is left for the next frame. */
static bool write_rows(AnsiOut *out, Writer *w, const RtScreen *screen, int rows, int win_cols)
{
    bool any = false;

    for (int row = 0; row < rows; row++)
    {
        if (out->row_written[row] && (out->row_version[row] == screen->row_version[row]))
        {
            continue;
        }
        Writer r = {out->row_bytes, sizeof out->row_bytes, 0u, false};

        write_row(&r, screen, row, win_cols);
        writer_bytes(w, out->row_bytes, r.used);
        if (w->full)
        {
            return any;
        }
        out->row_written[row] = true;
        out->row_version[row] = screen->row_version[row];
        any = true;
    }
    return any;
}

static bool write_cursor(AnsiOut *out, Writer *w, const RtScreen *screen, int rows, bool moved)
{
    const RtState *state = &screen->state;
    const bool shown = state->cursor_visible && state->video_on && (state->row < rows) &&
                       (state->col < out->win_cols);
    const int row = shown ? state->row : -1;
    const int col = shown ? state->col : -1;
    const int style = (int)state->cursor_style;

    if (!moved && (row == out->cursor_row) && (col == out->cursor_col) &&
        (style == out->cursor_style))
    {
        return false;
    }
    if (style != out->cursor_style)
    {
        writer_text(w, "\x1b[");
        writer_number(w, cursor_shape(state->cursor_style));
        writer_text(w, " q");
    }
    if (shown)
    {
        writer_cursor(w, row, col);
        writer_text(w, "\x1b[?25h");
    }
    out->cursor_row = row;
    out->cursor_col = col;
    out->cursor_style = style;
    return true;
}

size_t ansi_out_frame(AnsiOut *out, const RtScreen *screen, const char *status, int win_rows,
                      int win_cols, char *buf, size_t cap)
{
    if ((out == NULL) || (screen == NULL) || (buf == NULL) || (win_rows < 1) || (win_cols < 1))
    {
        return 0u;
    }
    Writer w = {buf, cap, 0u, false};
    const int rows = (screen->rows < win_rows) ? screen->rows : win_rows;
    const bool has_status = (status != NULL) && (win_rows > screen->rows);

    if (!out->valid || (out->win_rows != win_rows) || (out->win_cols != win_cols))
    {
        out->valid = false;
        out->win_rows = win_rows;
        out->win_cols = win_cols;
        out->status[0] = '\0';
        out->cursor_row = -1;
        out->cursor_style = -1;
        memset(out->row_written, 0, sizeof out->row_written);
        writer_text(&w, "\x1b[?25l\x1b[0m\x1b[H\x1b[2J");
    }
    const size_t start = w.used;

    writer_text(&w, "\x1b[?25l"); /* no cursor jumping about while rows are written */
    bool any = write_rows(out, &w, screen, rows, win_cols);

    out->valid = true;
    if (has_status && (strncmp(status, out->status, ANSI_STATUS_MAX) != 0) && !w.full)
    {
        write_status(&w, status, screen->rows, win_rows, win_cols);
        if (!w.full)
        {
            (void)snprintf(out->status, sizeof out->status, "%s", status);
            any = true;
        }
    }
    /* A cursor that is to stay hidden needs only the DECTCEM written above. */
    const bool cursor = write_cursor(out, &w, screen, rows, any);

    if (!any && !cursor)
    {
        w.used = start; /* nothing changed: not even the hiding of the cursor is sent */
    }
    return w.used;
}

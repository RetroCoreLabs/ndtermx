/*
 * screen.c - a copy of the screen, for drawing it outside the lock of the terminal.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "retroterm/rt_screen.h"

#include <string.h>

#include "term_internal.h"

bool rt_term_copy(const RtTerm *term, RtScreen *screen)
{
    if ((term == NULL) || (screen == NULL) || (screen->version == term->version))
    {
        return false;
    }
    screen->version = term->version;
    screen->model = term->model;
    screen->rows = term->rows;
    screen->cols = term->cols;
    rt_term_state(term, &screen->state);
    memcpy(screen->lamps, term->lamps, sizeof screen->lamps);
    for (int row = 0; row < term->rows; row++)
    {
        if (screen->row_version[row] != term->row_version[row])
        {
            screen->row_version[row] = term->row_version[row];
            screen->sizes[row] = term->sizes[term->screen][row];
            memcpy(screen->cells[row], term->screens[term->screen][row], sizeof screen->cells[row]);
        }
    }
    return true;
}

typedef struct
{
    char *out;
    size_t cap;
    size_t used; /* bytes the text needs so far */
} TextOut;

static void put_byte(TextOut *text, unsigned byte)
{
    if ((text->used + 1u) < text->cap)
    {
        text->out[text->used] = (char)byte;
    }
    text->used++;
}

static void put_utf8(TextOut *text, uint32_t c)
{
    if (c < 0x80u)
    {
        put_byte(text, c);
    }
    else if (c < 0x800u)
    {
        put_byte(text, 0xC0u | (c >> 6u));
        put_byte(text, 0x80u | (c & 0x3Fu));
    }
    else if (c < 0x10000u)
    {
        put_byte(text, 0xE0u | (c >> 12u));
        put_byte(text, 0x80u | ((c >> 6u) & 0x3Fu));
        put_byte(text, 0x80u | (c & 0x3Fu));
    }
    else
    {
        put_byte(text, 0xF0u | ((c >> 18u) & 0x07u));
        put_byte(text, 0x80u | ((c >> 12u) & 0x3Fu));
        put_byte(text, 0x80u | ((c >> 6u) & 0x3Fu));
        put_byte(text, 0x80u | (c & 0x3Fu));
    }
}

/* The character of a cell as text: a blank for a control code, U+FFFD for one without Unicode. */
static uint32_t text_char(const RtCell *cell)
{
    const uint32_t c = rt_cell_unicode(cell);

    if ((c == 0u) && (cell->codepoint >= 0x20u))
    {
        return 0xFFFDu;
    }
    return ((c < 0x20u) || (c == 0x7Fu)) ? 0x20u : c;
}

static void put_row(TextOut *text, const RtScreen *screen, int row, int from, int to)
{
    while ((to >= from) && (text_char(&screen->cells[row][to]) == 0x20u))
    {
        to--;
    }
    for (int col = from; col <= to; col++)
    {
        put_utf8(text, text_char(&screen->cells[row][col]));
    }
}

static int clamp(int value, int low, int high)
{
    return (value < low) ? low : ((value > high) ? high : value);
}

size_t rt_screen_text(const RtScreen *screen, const RtSelection *selection, char *out, size_t cap)
{
    TextOut text = {out, (out != NULL) ? cap : 0u, 0u};
    const int last_row = (screen != NULL) ? screen->rows - 1 : -1;
    const int last_col = (screen != NULL) ? screen->cols - 1 : -1;
    RtSelection s = {.on = true, .row0 = 0, .col0 = 0, .row1 = last_row, .col1 = last_col};

    if ((last_row < 0) || (last_col < 0))
    {
        s.on = false; /* no screen, or nothing copied into it yet: the text is empty */
    }
    else if ((selection != NULL) && selection->on)
    {
        s = *selection;
        if ((s.row1 < s.row0) || ((s.row1 == s.row0) && (s.col1 < s.col0) && !s.block))
        {
            s.row0 = selection->row1;
            s.col0 = selection->col1;
            s.row1 = selection->row0;
            s.col1 = selection->col0;
        }
        if (s.block && (s.col1 < s.col0))
        {
            const int col = s.col0;

            s.col0 = s.col1;
            s.col1 = col;
        }
        s.row0 = clamp(s.row0, 0, last_row);
        s.row1 = clamp(s.row1, 0, last_row);
        s.col0 = clamp(s.col0, 0, last_col);
        s.col1 = clamp(s.col1, 0, last_col);
    }
    for (int row = s.row0; s.on && (row <= s.row1); row++)
    {
        const int from = (s.block || (row == s.row0)) ? s.col0 : 0;
        const int to = (s.block || (row == s.row1)) ? s.col1 : last_col;

        if (row > s.row0)
        {
            put_byte(&text, '\n');
        }
        put_row(&text, screen, row, from, to);
    }
    if (text.cap > 0u)
    {
        text.out[(text.used < text.cap) ? text.used : (text.cap - 1u)] = '\0';
    }
    return text.used;
}

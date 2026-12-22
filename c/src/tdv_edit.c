/*
 * tdv_edit.c - editing functions of the TDV 2200/9, 2215 sections 7.6, 7.9.3 and 8.7.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "term_internal.h"

static bool attribute_mode(const RtTerm *t)
{
    return t->sw.grm == RT_GRM_ATTR;
}

static bool has_field(const RtTerm *t, int row)
{
    for (int col = 0; col < t->cols; col++)
    {
        if (t->screens[t->screen][row][col].field != 0u)
        {
            return true;
        }
    }
    return false;
}

/* Work out the rendition of every cell from the attribute characters before it. */
void rt_tdv_refresh_fields(RtTerm *t)
{
    uint16_t attrs = 0u;

    for (int row = 0; row < t->rows; row++)
    {
        for (int col = 0; col < t->cols; col++)
        {
            RtCell *cell = rt_cell_at(t, row, col);

            if (cell->field != 0u)
            {
                attrs = (uint16_t)(cell->field & 0xFEu);
            }
            if (cell->attrs != attrs)
            {
                cell->attrs = attrs;
                rt_touch(t, row);
            }
        }
    }
}

/* Erase from one screen position to another, both included, up to the first attribute. */
static void erase_span(RtTerm *t, int from, int to)
{
    for (int at = from; at <= to; at++)
    {
        RtCell *cell = rt_cell_at(t, at / t->cols, at % t->cols);

        if (attribute_mode(t) && (cell->field != 0u))
        {
            return;
        }
        *cell = (RtCell){.codepoint = 0x20u};
        rt_touch(t, at / t->cols);
    }
    t->fields_dirty = true;
}

static void erase_display(RtTerm *t, int mode)
{
    int here = (t->row * t->cols) + t->col;
    int last = (t->rows * t->cols) - 1;
    int from_row = (mode == 0) ? t->row + ((t->col > 0) ? 1 : 0) : 0;
    int to_row = (mode == 1) ? t->row - ((t->col < (t->cols - 1)) ? 1 : 0) : t->rows - 1;

    if (mode > 2)
    {
        rt_report_sequence(t, "CSI", 'J');
        return;
    }
    erase_span(t, (mode == 0) ? here : 0, (mode == 1) ? here : last);
    /* 2215 7.8.4: full lines become single width. */
    for (int row = from_row; row <= to_row; row++)
    {
        t->sizes[t->screen][row] = RT_LINE_SINGLE;
    }
}

static void erase_line(RtTerm *t, int mode)
{
    int start = t->row * t->cols;
    int here = start + t->col;

    if (mode > 2)
    {
        rt_report_sequence(t, "CSI", 'K');
        return;
    }
    erase_span(t, (mode == 0) ? here : start, (mode == 1) ? here : start + t->cols - 1);
}

/* Last column a shift reaches: the end of the line or the place before an attribute. */
static int shift_end(const RtTerm *t)
{
    for (int col = t->col; attribute_mode(t) && (col < t->cols); col++)
    {
        if (t->screens[t->screen][t->row][col].field != 0u)
        {
            return col - 1;
        }
    }
    return rt_last_col(t, t->row);
}

static void edit_chars(RtTerm *t, uint8_t final)
{
    int count = rt_param(t, 0, 1);
    int here = (t->row * t->cols) + t->col;
    int end = shift_end(t);
    int limit = (final == 'X') ? (t->rows * t->cols) - here : t->cols - t->col;

    if (final == 'X')
    {
        /* ECH runs on over the row ends and stops after the last row when the count is larger
           than what is left: no wrap to row 1, not refused, the cursor stays. Measured on the
           TDV 2200/9 S firmware, 22 December 2026 (CSI 25;70 H CSI 20 X and CSI 24;70 H
           CSI 100 X; measured-cr-lf-so-csi-x-2026-12-22.txt in the C# RetroTerm repository).
           2215 7.9.3 says a count past the end is not carried out; for X the firmware does
           not do that. */
        erase_span(t, here, here + ((count < limit) ? count : limit) - 1);
    }
    else if (count > limit) /* 2215 7.9.3; ICH and DCH: at most 81 minus the active position */
    {
        rt_report_sequence(t, "CSI count", final);
    }
    else if (end < t->col)
    {
        return; /* the cursor is on an attribute: nothing can move */
    }
    else if (final == '@')
    {
        rt_insert_cells(t, t->row, t->col, count, end);
    }
    else
    {
        rt_delete_cells(t, t->row, t->col, count, end);
    }
}

/* IL and DL, following or preceding lines by the VEM switch, 2215 4.2.13. */
static void edit_lines(RtTerm *t, uint8_t final)
{
    int count = rt_param(t, 0, 1);
    int first = t->top;
    int last = t->bottom;

    if ((t->row < t->top) || (t->row > t->bottom) || (attribute_mode(t) && has_field(t, t->row)))
    {
        return;
    }
    for (int row = t->row + 1; attribute_mode(t) && (row <= last); row++)
    {
        if (has_field(t, row))
        {
            last = row - 1;
        }
    }
    for (int row = t->row - 1; attribute_mode(t) && (row >= first); row--)
    {
        if (has_field(t, row))
        {
            first = row + 1;
        }
    }
    if (t->tdv.editing_preceding)
    {
        last = t->row;
    }
    else
    {
        first = t->row;
    }
    bool up = ((final == 'M') != t->tdv.editing_preceding);
    void (*line_off)(void *, const RtCell *, int) = t->cb.line_off;

    t->cb.line_off = NULL; /* the lines are lost, not rolled off the page */
    for (int i = 0; (i < count) && (i <= (last - first)); i++)
    {
        if (up)
        {
            rt_roll_up(t, first, last);
        }
        else
        {
            rt_roll_down(t, first, last);
        }
    }
    t->cb.line_off = line_off;
}

bool rt_tdv_edit(RtTerm *t, uint8_t final)
{
    switch (final)
    {
    case 'J':
        erase_display(t, rt_param(t, 0, 0));
        return true;
    case 'K':
        erase_line(t, rt_param(t, 0, 0));
        return true;
    case '@':
    case 'P':
    case 'X':
        edit_chars(t, final);
        return true;
    case 'L':
    case 'M':
        /* The cursor stays in its column (spec/tdv2200/host-sequences.json B-csi-4C, B-csi-4D:
           after CSI 2;4 H and CSI L or M, a * lands at row 1 column 3), not column 0 as the C#
           emulator's FinishLineEdit did. */
        edit_lines(t, final);
        return true;
    default:
        return false;
    }
}

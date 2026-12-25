/*
 * tdv_rect.c - rectangles and the work area of the ND Display Terminal 1200 (ND-12054-1), for
 * the RT_MODEL_ND1200 type only. The TDV 2200/9 S firmware does not have them (U93 CSI table
 * 3EDB), and the TDV 2215 manual does not list them (its CSI table 3.5).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "term_internal.h"

static Area whole_screen(const RtTerm *t)
{
    return (Area){.top = 0, .left = 0, .bottom = t->rows - 1, .right = t->cols - 1};
}

/* The whole screen, or with Origin Mode the work area (ND-1200 5.41). */
static Area default_area(const RtTerm *t)
{
    return (t->origin && t->has_work) ? t->work : whole_screen(t);
}

/*
 * ND-1200 5.41: with the 'Origin Mode' switch on, "the upper left corner of the work area becomes
 * the home position with coordinates 1,1 and all other screen coordinates are relative to the
 * home position. In this mode, the cursor cannot be placed outside the work area and all screen
 * operations are restricted to work within the work area." And 4.8: "The cursor may not be
 * positioned outside the work area." True on the ND-1200 type when that holds, with the area.
 */
bool rt_tdv_bounded(const RtTerm *t, Area *area)
{
    if ((t->model != RT_MODEL_ND1200) || !t->origin || !t->has_work)
    {
        return false;
    }
    *area = t->work;
    return true;
}

/* SL and SR, ND-1200 5.69 and 5.70: the columns move n places to the left or the right, 40 when
 * n is not given, and blank columns come in at the other side. With Origin Mode only the work
 * area moves. The cursor stays. More columns than there are: ignored, a parameter error. */
void rt_tdv_scroll_columns(RtTerm *t, uint8_t final)
{
    const Area area = default_area(t);
    const int count = rt_param(t, 0, 40);

    if ((count < 1) || (count > ((area.right - area.left) + 1)))
    {
        rt_report_sequence(t, "CSI", final);
        return;
    }
    for (int row = area.top; row <= area.bottom; row++)
    {
        if (final == '@')
        {
            rt_delete_cells(t, row, area.left, count, area.right);
        }
        else
        {
            rt_insert_cells(t, row, area.left, count, area.right);
        }
    }
}

/* Parameters l1;c1;l2;c2, counted from 1; with Origin Mode from the work area's corner. */
static bool read_area(RtTerm *t, uint8_t final, Area *area)
{
    Area base = default_area(t);

    *area = base;
    if (t->p.count == 0)
    {
        return true;
    }
    area->top = base.top + rt_param(t, 0, 1) - 1;
    area->left = base.left + rt_param(t, 1, 1) - 1;
    area->bottom = (t->p.count > 2) ? base.top + rt_param(t, 2, 1) - 1 : base.bottom;
    area->right = (t->p.count > 3) ? base.left + rt_param(t, 3, 1) - 1 : base.right;
    if ((area->bottom < area->top) || (area->right < area->left) || (area->bottom > base.bottom) ||
        (area->right > base.right))
    {
        rt_report_sequence(t, "CSI rectangle", final);
        return false;
    }
    return true;
}

/* NDSAR z sets, NDAAR { adds, NDRAR | removes renditions (ND-1200 5.50, 5.36, 5.46). */
static void change_attributes(RtTerm *t, uint8_t final)
{
    Area area;
    uint16_t bits = 0u;

    if (!read_area(t, final, &area))
    {
        return;
    }
    if (!rt_tdv_sgr_bits(t, 4, &bits))
    {
        rt_report_sequence(t, "CSI", final);
        return;
    }
    for (int row = area.top; row <= area.bottom; row++)
    {
        for (int col = area.left; col <= area.right; col++)
        {
            RtCell *cell = rt_cell_at(t, row, col);

            if (final == 'z')
            {
                cell->attrs = bits;
            }
            else if (final == '{')
            {
                cell->attrs |= bits;
            }
            else
            {
                cell->attrs &= (uint16_t)~bits;
            }
        }
        rt_touch(t, row);
    }
}

/* NDFC, ND-1200 5.43: a string of at most ten characters, repeated along the rectangle. */
static void fill(RtTerm *t, uint8_t final)
{
    Area area;
    int length = t->p.count - 4;
    int at = 0;

    if (!read_area(t, final, &area))
    {
        return;
    }
    if (length > 10)
    {
        rt_report_sequence(t, "CSI", final);
        return;
    }
    for (int row = area.top; row <= area.bottom; row++)
    {
        for (int col = area.left; col <= area.right; col++)
        {
            uint32_t code = (length > 0) ? (uint32_t)t->p.params[4 + (at % length)] : 0x20u;

            *rt_cell_at(t, row, col) = (RtCell){.codepoint = code};
            at++;
        }
        rt_touch(t, row);
    }
}

/* NDWA, ND-1200 5.41. */
static void define_work_area(RtTerm *t, uint8_t final)
{
    Area area;
    bool origin = t->origin;

    t->origin = false; /* the coordinates of a new work area are those of the screen */
    bool valid = read_area(t, final, &area);

    t->origin = origin;
    if (!valid)
    {
        return;
    }
    t->work = area;
    t->has_work = (t->p.count > 0);
    rt_vt_home(t); /* "Cursor will be placed in the home position"; with Origin Mode the corner */
}

static void save_rectangle(RtTerm *t, uint8_t final)
{
    Area area;

    if (!read_area(t, final, &area))
    {
        return;
    }
    for (int row = area.top; row <= area.bottom; row++)
    {
        for (int col = area.left; col <= area.right; col++)
        {
            t->rect[row][col] = *rt_cell_at(t, row, col);
        }
    }
    t->rect_area = area;
    t->has_rect = true;
}

/* NDRREC, ND-1200 5.49. */
static void restore_rectangle(RtTerm *t, uint8_t final)
{
    int kind = rt_param(t, 0, 0);

    if (kind > 3)
    {
        rt_report_sequence(t, "CSI", final);
        return;
    }
    for (int row = t->rect_area.top; t->has_rect && (row <= t->rect_area.bottom); row++)
    {
        for (int col = t->rect_area.left; col <= t->rect_area.right; col++)
        {
            *rt_cell_at(t, row, col) = t->rect[row][col];
        }
        rt_touch(t, row);
    }
    if (kind < 2)
    {
        rt_send(t, t->has_rect ? "\x1b[8v" : "\x1b[9v");
    }
    if ((kind == 0) || (kind == 2))
    {
        t->has_rect = false;
    }
}

/* Copy one row of the area's columns; source -1 erases. */
static void move_area_row(RtTerm *t, Area area, int to, int source)
{
    for (int col = area.left; col <= area.right; col++)
    {
        *rt_cell_at(t, to, col) =
            (source >= 0) ? *rt_cell_at(t, source, col) : (RtCell){.codepoint = 0x20u};
    }
    rt_touch(t, to);
}

/*
 * The work area scrolls one line up or down and the rest of the screen stays: 1.2 "to perform
 * scrolling inside a rectangle while the rest of the screen remains static", 5.33 LF and 5.62 RI
 * "the work area or screen will scroll". The line that leaves the area is lost.
 */
void rt_tdv_roll_area(RtTerm *t, const Area *area, bool up)
{
    int size = area->bottom - area->top + 1;

    for (int i = 0; i < size; i++)
    {
        int to = up ? area->top + i : area->bottom - i;
        int source = up ? to + 1 : to - 1;

        move_area_row(t, *area, to, ((source < area->top) || (source > area->bottom)) ? -1 : source);
    }
}

/* NDILWA p and NDDLWA q, ND-1200 5.45 and 5.40: n lines from line m of the work area. */
static void area_lines(RtTerm *t, uint8_t final)
{
    Area area = t->has_work ? t->work : whole_screen(t);
    int count = rt_param(t, 0, 1);
    int line = area.top + rt_param(t, 1, 1) - 1;
    bool insert = (final == 'p');

    if ((line > area.bottom) || (count > (area.bottom - area.top + 1)))
    {
        rt_report_sequence(t, "CSI count", final);
        return;
    }
    if (t->tdv.editing_preceding)
    {
        area.bottom = line;
    }
    else
    {
        area.top = line;
    }
    bool down = (insert != t->tdv.editing_preceding);
    int size = area.bottom - area.top + 1;

    for (int i = 0; i < size; i++)
    {
        int to = down ? area.bottom - i : area.top + i;
        int source = down ? to - count : to + count;

        move_area_row(t, area, to, ((source < area.top) || (source > area.bottom)) ? -1 : source);
    }
}

/* NDICHE s and NDDCHE t, ND-1200 5.44 and 5.39. */
static void extent_chars(RtTerm *t, uint8_t final)
{
    int count = rt_param(t, 0, 1);
    int end = rt_param(t, 1, t->cols) - 1;

    if ((end < t->col) || (end >= t->cols) || (count > (end - t->col + 1)))
    {
        rt_report_sequence(t, "CSI count", final);
    }
    else if (final == 's')
    {
        rt_insert_cells(t, t->row, t->col, count, end);
    }
    else
    {
        rt_delete_cells(t, t->row, t->col, count, end);
    }
}

bool rt_tdv_rect(RtTerm *t, uint8_t final)
{
    switch (final)
    {
    case 'z':
    case '{':
    case '|':
        change_attributes(t, final);
        return true;
    case '}':
        fill(t, final);
        return true;
    case '~':
        define_work_area(t, final);
        return true;
    case 'u':
        save_rectangle(t, final);
        return true;
    case 'v':
        restore_rectangle(t, final);
        return true;
    case 'p':
    case 'q':
        area_lines(t, final);
        return true;
    case 's':
    case 't':
        extent_chars(t, final);
        return true;
    default:
        return false;
    }
}

/*
 * vt100.c - the VT100 (SINTRAN terminal type 6), and the sequences a TDV shares with it.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "term_internal.h"

/* DEC Special Graphics, 0x5F to 0x7E. */
static const uint16_t k_line_drawing[32] = {
    0x0020u, 0x25C6u, 0x2592u, 0x2409u, 0x240Cu, 0x240Du, 0x240Au, 0x00B0u,
    0x00B1u, 0x2424u, 0x240Bu, 0x2518u, 0x2510u, 0x250Cu, 0x2514u, 0x253Cu,
    0x23BAu, 0x23BBu, 0x2500u, 0x23BCu, 0x23BDu, 0x251Cu, 0x2524u, 0x2534u,
    0x252Cu, 0x2502u, 0x2264u, 0x2265u, 0x03C0u, 0x2260u, 0x00A3u, 0x00B7u,
};

uint32_t rt_vt_line_drawing(uint32_t codepoint)
{
    if ((codepoint < 0x5Fu) || (codepoint > 0x7Eu))
    {
        return codepoint;
    }
    return k_line_drawing[codepoint - 0x5Fu];
}

/* IND, and LF without LNM. Below the scrolling region nothing rolls. */
static void index_down(RtTerm *t)
{
    if (t->row == t->bottom)
    {
        rt_roll_up(t, t->top, t->bottom);
        t->wrap_pending = false;
    }
    else
    {
        rt_move_to(t, t->row + 1, t->col);
    }
}

void rt_vt_linefeed(RtTerm *t)
{
    if (t->new_line)
    {
        rt_move_to(t, t->row, 0); /* LNM, VT420 p. 189 */
    }
    index_down(t);
}

static void reverse_index(RtTerm *t)
{
    Area area;

    /* ND-1200 5.62 with Origin Mode in a work area: on its first line the area scrolls down in
       scroll mode; in page mode "the sequence is ignored". */
    if (rt_tdv_bounded(t, &area))
    {
        if (t->row > area.top)
        {
            rt_move_to(t, t->row - 1, t->col);
        }
        else if (!t->sw.page_mode)
        {
            rt_tdv_roll_area(t, &area, false);
        }
        return;
    }
    if (t->row == t->top)
    {
        rt_roll_down(t, t->top, t->bottom);
    }
    else
    {
        rt_move_to(t, t->row - 1, t->col);
    }
}

void rt_vt_home(RtTerm *t)
{
    Area area;

    if (rt_tdv_bounded(t, &area))
    {
        rt_move_to(t, area.top, area.left); /* ND-1200 5.41: the corner of the work area */
        return;
    }
    rt_move_to(t, t->origin ? t->top : 0, 0); /* VT420 p. 135 */
}

void rt_vt_execute(RtTerm *t, uint8_t control)
{
    switch (control)
    {
    case 0x00:
    case 0x7F:
        break; /* fill characters */
    case 0x05:
        rt_report(t, "ENQ answerback"); /* no answerback message is held */
        break;
    case 0x07:
        if (t->cb.bell != NULL)
        {
            t->cb.bell(t->cb.ctx);
        }
        break;
    case 0x08:
        rt_move_to(t, t->row, t->col - 1);
        break;
    case 0x09:
        rt_tab_forward(t);
        break;
    case 0x0A:
    case 0x0B:
    case 0x0C:
        rt_vt_linefeed(t);
        break;
    case 0x0D:
        rt_move_to(t, t->row, 0);
        break;
    case 0x0E:
        t->active_set = 1;
        break;
    case 0x0F:
        t->active_set = 0;
        break;
    case 0x11:
    case 0x13:
    case 0x18:
    case 0x1A:
        break; /* XON and XOFF belong to the line; CAN and SUB outside a sequence */
    default:
        rt_report_sequence(t, "C0", (uint8_t)(control + 0x40u));
        break;
    }
}

/* Put one cell at the cursor with the current rendition; IRM moves the rest right. */
static void put_cell(RtTerm *t, uint32_t codepoint)
{
    RtCell *cell;

    if (t->insert && (t->col < (t->cols - 1)))
    {
        rt_insert_cells(t, t->row, t->col, 1, t->cols - 1);
    }
    cell = rt_cell_at(t, t->row, t->col);
    *cell = (RtCell){.codepoint = codepoint, .attrs = t->attrs, .fg = t->fg, .bg = t->bg};
    rt_touch(t, t->row);
}

void rt_vt_print(RtTerm *t, uint32_t codepoint)
{
    int set = t->sets[t->active_set];

    if (t->wrap_pending && t->sw.end_wrap)
    {
        rt_move_to(t, t->row, 0);
        index_down(t);
    }
    if (set == 2)
    {
        codepoint = rt_vt_line_drawing(codepoint);
    }
    else if ((set == 1) && (codepoint == '#'))
    {
        codepoint = 0xA3u; /* UK set */
    }
    put_cell(t, codepoint);
    if (t->col < rt_last_col(t, t->row))
    {
        rt_move_to(t, t->row, t->col + 1);
    }
    else
    {
        t->wrap_pending = t->sw.end_wrap;
    }
}

void rt_vt_save(RtTerm *t)
{
    t->saved = (SavedCursor){.row = t->row,
                             .col = t->col,
                             .wrap_pending = t->wrap_pending,
                             .origin = t->origin,
                             .attrs = t->attrs,
                             .fg = t->fg,
                             .bg = t->bg,
                             .active_set = t->active_set,
                             .style = t->cursor_style};
    for (int i = 0; i < 4; i++)
    {
        t->saved.sets[i] = t->sets[i];
    }
}

/* VT420 p. 270; ND-1200 5.47 for a TDV. The character sets go with it on a VT100. */
void rt_vt_restore(RtTerm *t)
{
    t->origin = t->saved.origin;
    t->attrs = t->saved.attrs;
    t->fg = t->saved.fg;
    t->bg = t->saved.bg;
    t->cursor_style = t->saved.style;
    if (t->model == RT_MODEL_VT100)
    {
        for (int i = 0; i < 4; i++)
        {
            t->sets[i] = t->saved.sets[i];
        }
        t->active_set = t->saved.active_set;
    }
    rt_move_to(t, t->saved.row, t->saved.col);
    t->wrap_pending = t->saved.wrap_pending;
}

void rt_vt_designate(RtTerm *t, int slot, uint8_t final)
{
    switch (final)
    {
    case 'B':
        t->sets[slot] = 0;
        break;
    case 'A':
        t->sets[slot] = 1;
        break;
    case '0':
        t->sets[slot] = 2;
        break;
    default:
        rt_report_sequence(t, "ESC", final);
        break;
    }
}

static void set_line_size(RtTerm *t, RtLineSize size)
{
    t->sizes[t->screen][t->row] = size;
    rt_touch(t, t->row);
    rt_move_to(t, t->row, t->col);
}

/* DECALN, VT420 p. 291. */
static void alignment_pattern(RtTerm *t)
{
    t->top = 0;
    t->bottom = t->rows - 1;
    rt_blank_rows(t, 0, t->rows - 1);
    for (int row = 0; row < t->rows; row++)
    {
        for (int col = 0; col < t->cols; col++)
        {
            rt_cell_at(t, row, col)->codepoint = 'E';
        }
    }
    t->origin = false;
    rt_move_to(t, 0, 0);
}

static void escape_hash(RtTerm *t, uint8_t final)
{
    switch (final)
    {
    case '3':
        set_line_size(t, RT_LINE_TALL_TOP);
        break;
    case '4':
        set_line_size(t, RT_LINE_TALL_BOTTOM);
        break;
    case '5':
        set_line_size(t, RT_LINE_SINGLE);
        break;
    case '6':
        set_line_size(t, RT_LINE_WIDE);
        break;
    case '8':
        alignment_pattern(t);
        break;
    default:
        rt_report_sequence(t, "ESC", final);
        break;
    }
}

static void escape_intermediate(RtTerm *t, uint8_t final)
{
    uint8_t lead = t->p.inter[0];

    if ((t->p.inter_count == 1) && (lead == '#'))
    {
        escape_hash(t, final);
    }
    else if ((t->p.inter_count == 1) && (lead >= '(') && (lead <= '+'))
    {
        rt_vt_designate(t, lead - '(', final);
    }
    else
    {
        rt_report_sequence(t, "ESC", final);
    }
}

void rt_vt_escape(RtTerm *t, uint8_t final)
{
    if (t->p.inter_count > 0)
    {
        escape_intermediate(t, final);
        return;
    }
    switch (final)
    {
    case 'D':
        index_down(t);
        break;
    case 'E':
        rt_move_to(t, t->row, 0);
        index_down(t);
        break;
    case 'M':
        reverse_index(t);
        break;
    case 'H':
        t->tabs[t->col] = true;
        break;
    case '7':
        rt_vt_save(t);
        break;
    case '8':
        rt_vt_restore(t);
        break;
    case 'c':
        rt_term_reset(t);
        break;
    case '=':
        t->app_keypad = true;
        break;
    case '>':
        t->app_keypad = false;
        break;
    case 'Z':
        if (t->model == RT_MODEL_VT100)
        {
            rt_send(t, "\x1b[?1;2c");
            break;
        }
        rt_report_sequence(t, "ESC", final);
        break;
    default:
        rt_report_sequence(t, "ESC", final);
        break;
    }
}

/* CUU and CUD stop at the margins when they start inside them, VT420 p. 180. */
static void move_up(RtTerm *t, int count)
{
    int limit = (t->row >= t->top) ? t->top : 0;

    rt_move_to(t, ((t->row - count) < limit) ? limit : t->row - count, t->col);
}

static void move_down(RtTerm *t, int count)
{
    int limit = (t->row <= t->bottom) ? t->bottom : t->rows - 1;

    rt_move_to(t, ((t->row + count) > limit) ? limit : t->row + count, t->col);
}

/* The left column of the work area with Origin Mode on (ND-1200 5.41), or 0. */
static int area_left(const RtTerm *t)
{
    Area area;

    return rt_tdv_bounded(t, &area) ? area.left : 0;
}

/* CUP, HVP and VPA. With DECOM the row counts from, and stays inside, the margins. On the ND-1200
   in a work area both count from its corner, and a place outside it is ignored: 5.15 CUP "If the
   new cursor position is outside the current cursor boundary, a parameter error occurs, and the
   sequence is ignored", 5.75 VPA "If n is outside the cursor boundary, the sequence is ignored";
   HVP is "Interpreted as CUP" (table, chapter 2). */
static void address(RtTerm *t, int row, int col)
{
    Area area;

    if (rt_tdv_bounded(t, &area))
    {
        row += area.top;
        col += area.left;
        if ((row >= area.top) && (row <= area.bottom) && (col >= area.left) && (col <= area.right))
        {
            rt_move_to(t, row, col);
        }
        return;
    }
    if (t->origin)
    {
        row += t->top;
        row = (row > t->bottom) ? t->bottom : row;
    }
    rt_move_to(t, row, col);
}

/*
 * CNL, CPL and CHA on the ND-1200 in a work area with Origin Mode. 5.6 CNL: "the cursor will stop
 * when it reaches the last line of the screen or work area"; 5.7 CPL: "If the new line is outside
 * the current vertical cursor boundary, the sequence is ignored"; both go to the first column,
 * which counts from the corner. 5.4 CHA: "If the specified cursor position is beyond the right
 * cursor boundary, a parameter error occurs, and the function is ignored."
 */
static void area_cursor(RtTerm *t, uint8_t final, int count, const Area *area)
{
    if (final == 'E')
    {
        int row = t->row + count;

        rt_move_to(t, (row > area->bottom) ? area->bottom : row, area->left);
    }
    else if (final == 'F')
    {
        if ((t->row - count) >= area->top)
        {
            rt_move_to(t, t->row - count, area->left);
        }
    }
    else if ((area->left + count - 1) <= area->right)
    {
        rt_move_to(t, t->row, area->left + count - 1);
    }
}

static bool csi_cursor(RtTerm *t, uint8_t final)
{
    int count = rt_param(t, 0, 1);
    Area area;

    if (((final == 'E') || (final == 'F') || (final == 'G')) && rt_tdv_bounded(t, &area))
    {
        area_cursor(t, final, count, &area);
        return true;
    }

    switch (final)
    {
    case 'A':
        move_up(t, count);
        return true;
    case 'B':
        move_down(t, count);
        return true;
    case 'C':
        rt_move_to(t, t->row, t->col + count);
        return true;
    case 'D':
        rt_move_to(t, t->row, t->col - count);
        return true;
    case 'E':
        move_down(t, count);
        rt_move_to(t, t->row, 0);
        return true;
    case 'F':
        move_up(t, count);
        rt_move_to(t, t->row, 0);
        return true;
    case 'G':
        rt_move_to(t, t->row, count - 1);
        return true;
    case 'H':
    case 'f':
        address(t, count - 1, rt_param(t, 1, 1) - 1);
        return true;
    case 'd':
        address(t, count - 1, t->col - area_left(t));
        return true;
    case 's':
        rt_vt_save(t);
        return true;
    case 'u':
        rt_vt_restore(t);
        return true;
    default:
        return false;
    }
}

static void erase_display(RtTerm *t, int mode)
{
    switch (mode)
    {
    case 0:
        rt_blank(t, t->row, t->col, t->cols - 1);
        rt_blank_rows(t, t->row + 1, t->rows - 1);
        break;
    case 1:
        rt_blank_rows(t, 0, t->row - 1);
        rt_blank(t, t->row, 0, t->col);
        break;
    case 2:
        rt_blank_rows(t, 0, t->rows - 1);
        break;
    case 3: /* xterm: the lines rolled off the top are dropped; those are the host program's.
               The screen stays, as in the C# emulator. */
        break;
    default:
        rt_report_sequence(t, "CSI", 'J');
        break;
    }
}

static void erase_line(RtTerm *t, int mode)
{
    switch (mode)
    {
    case 0:
        rt_blank(t, t->row, t->col, t->cols - 1);
        break;
    case 1:
        rt_blank(t, t->row, 0, t->col);
        break;
    case 2:
        rt_blank(t, t->row, 0, t->cols - 1);
        break;
    default:
        rt_report_sequence(t, "CSI", 'K');
        break;
    }
}

/* IL and DL act inside the scrolling region only, VT420 p. 150. */
static void shift_lines(RtTerm *t, uint8_t final, int count)
{
    if ((t->row < t->top) || (t->row > t->bottom))
    {
        return;
    }
    for (int i = 0; (i < count) && (i <= (t->bottom - t->row)); i++)
    {
        if (final == 'L')
        {
            rt_roll_down(t, t->row, t->bottom);
        }
        else
        {
            /* A deleted line is lost, not rolled off the top. */
            void (*line_off)(void *, const RtCell *, int) = t->cb.line_off;

            t->cb.line_off = NULL;
            rt_roll_up(t, t->row, t->bottom);
            t->cb.line_off = line_off;
        }
    }
}

static bool csi_edit(RtTerm *t, uint8_t final)
{
    int count = rt_param(t, 0, 1);
    int last = t->cols - 1;

    switch (final)
    {
    case 'J':
        erase_display(t, rt_param(t, 0, 0));
        return true;
    case 'K':
        erase_line(t, rt_param(t, 0, 0));
        return true;
    case 'L':
    case 'M':
        shift_lines(t, final, count);
        rt_move_to(t, t->row, 0); /* FinishLineEdit of the C# emulator; outside the margins too */
        return true;
    case '@':
        rt_insert_cells(t, t->row, t->col, count, last);
        return true;
    case 'P':
        rt_delete_cells(t, t->row, t->col, count, last);
        return true;
    case 'X':
        rt_blank(t, t->row, t->col, (count > (last - t->col)) ? last : t->col + count - 1);
        return true;
    case 'S':
    case 'T':
        if ((final == 'T') && (t->p.count > 1))
        {
            return true; /* highlight mouse tracking; ignored, as the C# emulator */
        }
        for (int i = 0; (i < count) && (i < t->rows); i++)
        {
            if (final == 'S')
            {
                rt_roll_up(t, t->top, t->bottom);
            }
            else
            {
                rt_roll_down(t, t->top, t->bottom);
            }
        }
        return true;
    default:
        return false;
    }
}

/* DECSTBM. The bottom defaults to the last line; a wrong pair is ignored. */
static void set_margins(RtTerm *t)
{
    int top = rt_param(t, 0, 1) - 1;
    int bottom = rt_param(t, 1, t->rows) - 1;

    /* ND-1200 5.56 allows a region of one line; the VT100 needs two. */
    if ((bottom >= t->rows) || (top > bottom) || ((top == bottom) && (t->model == RT_MODEL_VT100)))
    {
        rt_report_sequence(t, "CSI", 'r');
        return;
    }
    t->top = top;
    t->bottom = bottom;
    rt_vt_home(t);
}

/* A number of 0 to 99 as two digits. */
static void two_digits(char *text, size_t cap, int n)
{
    const char digits[3] = {(char)('0' + ((n / 10) % 10)), (char)('0' + (n % 10)), '\0'};

    rt_text_add(text, cap, digits);
}

static void report_status(RtTerm *t)
{
    char text[32] = "";

    if (rt_param(t, 0, 0) == 5)
    {
        rt_send(t, "\x1b[0n");
    }
    else if (rt_param(t, 0, 0) == 6)
    {
        Area area;
        const bool bounded = rt_tdv_bounded(t, &area);
        /* ND-1200 5.8 CPR: with Origin Mode "coordinates are relative to the upper left corner of
           the current work area". */
        const int row = t->row + 1 - (bounded ? area.top : (t->origin ? t->top : 0));
        const int col = t->col + 1 - (bounded ? area.left : 0);

        rt_text_add(text, sizeof text, "\x1b[");
        if (rt_model_is_tdv(t->model))
        {
            /* Two digits each, ESC [ 0 4 ; 0 8 R: the 9 S firmware (U93 3A77, through 842A)
               and src/shared/spec/tdv2200/host-sequences.json B-csi-6n-r3c7. */
            two_digits(text, sizeof text, row);
            rt_text_add(text, sizeof text, ";");
            two_digits(text, sizeof text, col);
        }
        else
        {
            rt_text_number(text, sizeof text, row);
            rt_text_add(text, sizeof text, ";");
            rt_text_number(text, sizeof text, col);
        }
        rt_text_add(text, sizeof text, "R");
        rt_send(t, text);
    }
    else
    {
        rt_report_sequence(t, "CSI", 'n');
    }
}

static void clear_tabs(RtTerm *t)
{
    int mode = rt_param(t, 0, 0);

    if (mode == 0)
    {
        t->tabs[t->col] = false;
    }
    else if (mode == 3)
    {
        for (int col = 0; col < RT_MAX_COLS; col++)
        {
            t->tabs[col] = false;
        }
    }
    else
    {
        rt_report_sequence(t, "CSI", 'g');
    }
}

/* DECSCUSR, values as in TS. */
static void cursor_style(RtTerm *t)
{
    static const RtCursorStyle k_styles[7] = {
        RT_CURSOR_BLINK_BLOCK, RT_CURSOR_BLINK_BLOCK, RT_CURSOR_BLOCK, RT_CURSOR_BLINK_UNDERLINE,
        RT_CURSOR_UNDERLINE,   RT_CURSOR_BLINK_BAR,   RT_CURSOR_BAR};
    int style = rt_param(t, 0, 0);

    if (style > 6)
    {
        rt_report_sequence(t, "CSI", 'q');
        return;
    }
    t->cursor_style = k_styles[style];
}

static void csi_intermediate(RtTerm *t, uint8_t final)
{
    if ((final == 'q') && (t->p.inter_count == 1) && (t->p.inter[0] == ' '))
    {
        cursor_style(t);
    }
    else if ((final == 'q') && (t->p.inter_count == 1) && (t->p.inter[0] == '"'))
    {
        t->attrs = (rt_param(t, 0, 0) == 1) ? (uint16_t)(t->attrs | RT_ATTR_PROTECTED)
                                            : (uint16_t)(t->attrs & ~RT_ATTR_PROTECTED);
    }
    else
    {
        rt_report_sequence(t, "CSI", final);
    }
}

/* DECLL: 0 all off, 1 to 4 one lamp on. */
static void load_lamps(RtTerm *t)
{
    int count = (t->p.count == 0) ? 1 : t->p.count;

    for (int i = 0; i < count; i++)
    {
        int lamp = rt_param(t, i, 0);

        if (lamp > RT_LAMPS)
        {
            rt_report_sequence(t, "CSI", 'q');
            continue;
        }
        for (int n = 0; n < RT_LAMPS; n++)
        {
            if ((lamp == 0) || (lamp == (n + 1)))
            {
                rt_set_lamp(t, n, (lamp == 0) ? RT_LAMP_OFF : RT_LAMP_ON);
            }
        }
    }
}

static void change_modes(RtTerm *t, uint8_t final)
{
    for (int i = 0; i < t->p.count; i++)
    {
        if (t->p.marker == '?')
        {
            rt_vt_dec_mode(t, t->p.params[i], final == 'h');
        }
        else
        {
            rt_vt_ansi_mode(t, t->p.params[i], final == 'h');
        }
    }
}

/* HandleDeviceAttributes of the C# emulator and TerminalProfile.VT100; only 0 is a question. */
static void device_attributes(RtTerm *t)
{
    if (rt_param(t, 0, 0) == 0)
    {
        rt_send(t, (t->p.marker == '>') ? "\x1b[>0;10;0c" : "\x1b[?1;2c");
    }
}

static void csi_other(RtTerm *t, uint8_t final)
{
    switch (final)
    {
    case 'm':
        rt_vt_sgr(t);
        break;
    case 'n':
        report_status(t);
        break;
    case 'r':
        set_margins(t);
        break;
    case 'g':
        clear_tabs(t);
        break;
    case 'h':
    case 'l':
        change_modes(t, final);
        break;
    case 'c':
        if (t->model == RT_MODEL_VT100)
        {
            device_attributes(t);
            break;
        }
        rt_report_sequence(t, "CSI", final);
        break;
    case 'q':
        if (t->model == RT_MODEL_VT100)
        {
            load_lamps(t);
            break;
        }
        rt_report_sequence(t, "CSI", final);
        break;
    default:
        rt_report_sequence(t, "CSI", final);
        break;
    }
}

void rt_vt_csi(RtTerm *t, uint8_t final)
{
    if ((t->p.marker == '?') && ((final == 'h') || (final == 'l')) && (t->p.inter_count == 0))
    {
        change_modes(t, final);
    }
    else if ((t->p.marker == '>') && (final == 'c') && (t->p.inter_count == 0) &&
             (t->model == RT_MODEL_VT100))
    {
        device_attributes(t);
    }
    else if (t->p.marker != 0u)
    {
        rt_report_sequence(t, "CSI", final);
    }
    else if (t->p.inter_count > 0)
    {
        csi_intermediate(t, final);
    }
    else if (!csi_cursor(t, final) && !csi_edit(t, final))
    {
        csi_other(t, final);
    }
}

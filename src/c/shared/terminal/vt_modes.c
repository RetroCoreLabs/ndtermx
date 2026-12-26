/*
 * vt_modes.c - DEC and ANSI modes, and SGR of the VT100 model.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <string.h>

#include "term_internal.h"

/* A 132 column screen starts clear, VT420 DECCOLM. */
static void set_columns(RtTerm *t, bool wide)
{
    if (wide && (RT_MAX_COLS < 132))
    {
        rt_report_mode(t, 3, wide);
        return;
    }
    t->cols = wide ? 132 : 80;
    t->top = 0;
    t->bottom = t->rows - 1;
    rt_blank_rows(t, 0, t->rows - 1);
    rt_move_to(t, 0, 0);
}

/* The alternate screen of xterm, as the C# emulator has it. */
static void show_screen(RtTerm *t, bool alternate)
{
    if ((t->screen == 1) == alternate)
    {
        return;
    }
    t->screen = alternate ? 1 : 0;
    rt_touch_all(t);
}

/* Mode 1047: the alternate screen is erased when it is left, not when it is shown. */
static void mode_1047(RtTerm *t, bool set)
{
    if (!set && (t->screen == 1))
    {
        rt_blank_rows(t, 0, t->rows - 1);
    }
    show_screen(t, set);
}

/* Mode 1049: the cursor is kept, and the alternate screen starts empty with the cursor at home. */
static void mode_1049(RtTerm *t, bool set)
{
    if (set)
    {
        rt_vt_save(t);
        show_screen(t, true);
        rt_blank_rows(t, 0, t->rows - 1);
        rt_move_to(t, 0, 0);
    }
    else
    {
        show_screen(t, false);
        rt_vt_restore(t);
    }
}

void rt_vt_dec_mode(RtTerm *t, int mode, bool set)
{
    switch (mode)
    {
    case 1:
        t->app_cursor = set;
        break;
    case 3:
        if (t->model == RT_MODEL_VT100)
        {
            set_columns(t, set);
            break;
        }
        rt_report_mode(t, mode, set); /* ND-1200 5.64 ignores it */
        break;
    case 4:
        t->smooth_scroll = set;
        break;
    case 5:
        t->reverse_screen = set;
        rt_touch_all(t);
        break;
    case 6:
        t->origin = set;
        rt_vt_home(t);
        break;
    case 7:
        t->sw.end_wrap = set;
        break;
    case 8:
        t->auto_repeat = set;
        break;
    case 25:
        t->cursor_visible = set;
        break;
    case 38:
        /* DECTEK: the VT becomes a Tektronix 4014 (xterm; gnuplot "set terminal xterm" and vttest
           send it); ESC ETX comes back (tek4014.c). The picture is kept, as xterm's window. */
        t->tek4014_on = set && ((t->model == RT_MODEL_VT100) || t->sw.xterm_tek);
        break;
    case 47: /* not erased */
        show_screen(t, set);
        break;
    case 1047:
        mode_1047(t, set);
        break;
    case 1048:
        if (set)
        {
            rt_vt_save(t);
        }
        else
        {
            rt_vt_restore(t);
        }
        break;
    case 1049:
        mode_1049(t, set);
        break;
    default:
        rt_report_mode(t, mode, set);
        break;
    }
}

void rt_vt_ansi_mode(RtTerm *t, int mode, bool set)
{
    switch (mode)
    {
    case 4:
        t->insert = set;
        break;
    case 20:
        t->new_line = set;
        break;
    default:
        rt_report_mode(t, mode, set);
        break;
    }
}

/* 38 and 48: 5;n or 2;r;g;b. Returns how many parameters were used after the first. */
static int extended_color(RtTerm *t, int at, RtColor *color)
{
    const Parser *p = &t->p;

    if (((at + 2) < p->count) && (p->params[at + 1] == 5))
    {
        *color = 1u | (((uint32_t)p->params[at + 2] & 0xFFu) << 8u);
        return 2;
    }
    if (((at + 4) < p->count) && (p->params[at + 1] == 2))
    {
        *color = 2u | (((uint32_t)p->params[at + 2] & 0xFFu) << 8u) |
                 (((uint32_t)p->params[at + 3] & 0xFFu) << 16u) |
                 (((uint32_t)p->params[at + 4] & 0xFFu) << 24u);
        return 4;
    }
    rt_report_sequence(t, "CSI", 'm');
    return 0;
}

static RtColor indexed(int index)
{
    return 1u | ((uint32_t)index << 8u);
}

static bool sgr_color(RtTerm *t, int value)
{
    if ((value >= 30) && (value <= 37))
    {
        t->fg = indexed(value - 30);
    }
    else if ((value >= 40) && (value <= 47))
    {
        t->bg = indexed(value - 40);
    }
    else if ((value >= 90) && (value <= 97))
    {
        t->fg = indexed(value - 90 + 8);
    }
    else if ((value >= 100) && (value <= 107))
    {
        t->bg = indexed(value - 100 + 8);
    }
    else if (value == 39)
    {
        t->fg = 0u;
    }
    else if (value == 49)
    {
        t->bg = 0u;
    }
    else
    {
        return false;
    }
    return true;
}

static bool sgr_attribute(RtTerm *t, int value)
{
    /* Attribute of SGR 1 to 9, and what SGR 21 to 29 clear. 6 and 21 are not known here. */
    static const uint16_t k_set[10] = {
        0u, RT_ATTR_BOLD,    RT_ATTR_DIM,    RT_ATTR_ITALIC, RT_ATTR_UNDERLINE, RT_ATTR_BLINK,
        0u, RT_ATTR_REVERSE, RT_ATTR_HIDDEN, RT_ATTR_STRIKE};

    if (value == 0)
    {
        t->attrs = 0u;
        t->fg = 0u;
        t->bg = 0u;
        return true;
    }
    if (value == 22)
    {
        t->attrs &= (uint16_t)~(RT_ATTR_BOLD | RT_ATTR_DIM);
        return true;
    }
    if ((value >= 1) && (value <= 9) && (k_set[value] != 0u))
    {
        t->attrs |= k_set[value];
        return true;
    }
    if ((value >= 23) && (value <= 29) && (k_set[value - 20] != 0u))
    {
        t->attrs &= (uint16_t)~k_set[value - 20];
        return true;
    }
    return false;
}

void rt_vt_sgr(RtTerm *t)
{
    if (t->p.count == 0)
    {
        (void)sgr_attribute(t, 0); /* 0 is always known */
        return;
    }
    for (int i = 0; i < t->p.count; i++)
    {
        int value = t->p.params[i];

        if ((value == 38) || (value == 48))
        {
            i += extended_color(t, i, (value == 38) ? &t->fg : &t->bg);
        }
        else if (!sgr_attribute(t, value) && !sgr_color(t, value))
        {
            rt_report_sequence(t, "CSI", 'm');
        }
    }
}

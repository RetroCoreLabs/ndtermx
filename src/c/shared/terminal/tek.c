/*
 * tek.c - the decoder of the Tektronix coordinate stream (rt_tek.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * A port of TektronixVectorDecoder.cs of the C# RetroTerm (commit 075d315). A coordinate is up
 * to four bytes, told apart by their top bits: 20h-3Fh high five bits (Y first, then X),
 * 60h-7Fh low Y, 40h-5Fh low X, which ends the point. A host leaves out bytes that did not
 * change; a high byte before this point's low Y is the high Y, after it the high X. The C# says
 * that rule is standard 4010/4014 behaviour, not in the ND spec, and not checked on hardware.
 * 10 bits a side: the 4014 Extra byte is not built (nor in the C#).
 */
#include "retroterm/rt_tek.h"

#include <string.h>

void rt_tek_begin_figure(RtTekDecoder *d)
{
    if (d == NULL)
    {
        return;
    }
    d->next_starts_figure = true;
    d->low_y_seen = false;
}

void rt_tek_reset(RtTekDecoder *d)
{
    if (d == NULL)
    {
        return;
    }
    const bool bell_draws = d->bell_draws; /* a choice of the terminal, not state */

    memset(d, 0, sizeof *d);
    d->mode = RT_TEK_ALPHA;
    d->bell_draws = bell_draws;
    rt_tek_begin_figure(d);
}

static void finish(RtTekDecoder *d, RtTekPoint point, void *context)
{
    if (point != NULL)
    {
        point(context, d, d->last_x, d->last_y);
    }
}

/* Incremental plot, 4014 manual Appendix F Table F-5: SP beam off, P beam on (both sticky), and
   one step in eight directions; north is +Y. */
static bool incremental(RtTekDecoder *d, uint8_t byte, RtTekPoint point, void *context)
{
    int step_x = 0;
    int step_y = 0;

    switch (byte)
    {
    case ' ':
        d->beam_on = false;
        return true;
    case 'P':
        d->beam_on = true;
        return true;
    case 'D':
        step_y = 1;
        break;
    case 'E':
        step_x = 1;
        step_y = 1;
        break;
    case 'A':
        step_x = 1;
        break;
    case 'I':
        step_x = 1;
        step_y = -1;
        break;
    case 'H':
        step_y = -1;
        break;
    case 'J':
        step_x = -1;
        step_y = -1;
        break;
    case 'B':
        step_x = -1;
        break;
    case 'F':
        step_x = -1;
        step_y = 1;
        break;
    default:
        d->incremental_ignored++; /* counted, not guessed at */
        return true;
    }
    d->last_x += step_x;
    d->last_y += step_y;
    d->next_starts_figure = !d->beam_on; /* a pen-up step moves */
    finish(d, point, context);
    return true;
}

/* GS FS RS US: a new mode, and a new figure. */
static bool mode_byte(RtTekDecoder *d, uint8_t byte)
{
    switch (byte)
    {
    case 0x1Du:
        d->mode = RT_TEK_GRAPH;
        break;
    case 0x1Cu:
        d->mode = RT_TEK_POINT;
        break;
    case 0x1Eu:
        d->mode = RT_TEK_INCREMENTAL;
        break;
    case 0x1Fu:
        d->mode = RT_TEK_ALPHA;
        break;
    default:
        return false;
    }
    rt_tek_begin_figure(d);
    return true;
}

bool rt_tek_feed(RtTekDecoder *d, uint8_t byte, RtTekPoint point, void *context)
{
    if (d == NULL)
    {
        return false;
    }
    if (mode_byte(d, byte))
    {
        return true;
    }
    if (d->mode == RT_TEK_ALPHA)
    {
        return false;
    }
    if (byte < 0x20u)
    {
        /* A control code ends the drawing rather than being plotted. GS BEL xy draws when
           bell_draws; the BEL still goes back to the caller, which rings. */
        if ((byte == 0x07u) && d->bell_draws && (d->mode == RT_TEK_GRAPH))
        {
            d->next_starts_figure = false;
            return false;
        }
        if (byte == 0x18u) /* CAN */
        {
            d->mode = RT_TEK_ALPHA;
            rt_tek_begin_figure(d);
            return true;
        }
        return false;
    }
    if (d->mode == RT_TEK_INCREMENTAL)
    {
        return incremental(d, byte, point, context);
    }
    if (byte <= 0x3Fu)
    {
        if (d->low_y_seen)
        {
            d->high_x = (int)(byte & 0x1Fu);
        }
        else
        {
            d->high_y = (int)(byte & 0x1Fu);
        }
        return true;
    }
    if ((byte >= 0x60u) && (byte <= 0x7Fu))
    {
        d->low_y = (int)(byte & 0x1Fu);
        d->low_y_seen = true;
        return true;
    }
    if ((byte >= 0x40u) && (byte <= 0x5Fu))
    {
        d->low_x = (int)(byte & 0x1Fu);
        d->last_x = (d->high_x << 5u) | d->low_x;
        d->last_y = (d->high_y << 5u) | d->low_y;
        d->low_y_seen = false;
        finish(d, point, context); /* sees next_starts_figure as it was */
        d->next_starts_figure = false;
        return true;
    }
    return false; /* 80h and up */
}

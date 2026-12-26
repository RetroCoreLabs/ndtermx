/*
 * tdv_message.c - the privacy message of the TDV, 2215 8.5 and 7.9.2.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <string.h>

#include "term_internal.h"

void rt_tdv_message_start(RtTerm *t)
{
    int last = t->rows - 1;

    memcpy(t->message_under, rt_cell_at(t, last, 0), sizeof t->message_under);
    t->message_size = t->sizes[t->screen][last];
    rt_blank_rows(t, last, last);
    /* The TDV 2200/9 S writes the message at its cursor: ESC ^ saves the cursor (58A0) and
       moves it to row 25 (U93 2746, 0106 with row 19h); CLEAR puts it back (2949..2992).
       Measured: B-esc-5E, ESC ^ a, leaves the cursor on row 25 after the a. */
    t->message_row = t->row;
    t->message_col = t->col;
    if (t->model == RT_MODEL_TDV2200)
    {
        rt_move_to(t, last, 0);
    }
}

/* Characters outside 20 to 7E are ignored; past the end the last position is overwritten. */
void rt_tdv_message_byte(RtTerm *t, uint8_t byte)
{
    int col = (int)t->p.text_length;

    if ((byte < 0x20u) || (byte > 0x7Eu))
    {
        return;
    }
    RtCell *cell = rt_cell_at(t, t->rows - 1, (col < t->cols) ? col : t->cols - 1);

    cell->codepoint = byte;
    /* stored as the byte itself (B-esc-5E: a is 61/00); whether a national character is stored
       through the second page here as in normal text (store_bytes) is not measured */
    cell->tdv_char = byte;
    cell->tdv_page = 0u;
    rt_touch(t, t->rows - 1);
    if (col < t->cols)
    {
        t->p.text_length++;
    }
    if (t->model == RT_MODEL_TDV2200)
    {
        /* the cursor moves on with each character (U93 28F5 loop, 0076) */
        rt_move_to(t, t->rows - 1, (int)t->p.text_length);
    }
}

/* Put the last line back. */
void rt_tdv_message_end(RtTerm *t)
{
    int last = t->rows - 1;

    memcpy(rt_cell_at(t, last, 0), t->message_under, sizeof t->message_under);
    t->sizes[t->screen][last] = t->message_size;
    t->fields_dirty = true;
    rt_touch(t, last);
}

/* The host bytes that waited for the CLEAR key are carried out, in order. */
static void release_waiting(RtTerm *t)
{
    uint8_t bytes[RT_RECEIVE_BUFFER];
    size_t count = t->waiting_count;

    memcpy(bytes, t->waiting, count);
    t->waiting_count = 0u;
    rt_term_feed(t, bytes, count);
}

/* The CLEAR key while the printer took nothing: the terminal gives up on it (U32 83E0 clears
   5818, which ends the wait at 99C6) and reads the host's bytes again. */
void rt_tdv_print_clear(RtTerm *t)
{
    if (!t->print_waiting)
    {
        return;
    }
    t->print_waiting = false;
    release_waiting(t);
}

/* The CLEAR key: the line comes back and the bytes that waited are carried out. */
void rt_tdv_message_clear(RtTerm *t)
{
    if (!t->message_shown)
    {
        return;
    }
    rt_tdv_message_end(t);
    t->message_shown = false;
    if (t->model == RT_MODEL_TDV2200)
    {
        rt_move_to(t, t->message_row, t->message_col);
    }
    release_waiting(t);
}

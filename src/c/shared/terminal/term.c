/*
 * term.c - the screen grid, the public functions and the operations the models share.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "retroterm/rt_term.h"

#include <stdalign.h>
#include <stdlib.h>
#include <string.h>

#include "term_internal.h"

static const RtCell k_blank = {.codepoint = 0x20u};

RtCell *rt_cell_at(RtTerm *t, int row, int col)
{
    return &t->screens[t->screen][row][col];
}

/* 0 is kept for "nothing copied yet". */
void rt_count_change(RtTerm *t)
{
    t->version++;
    if (t->version == 0u)
    {
        t->version = 1u;
    }
}

void rt_touch(RtTerm *t, int row)
{
    rt_count_change(t);
    t->row_version[row] = t->version;
}

void rt_touch_all(RtTerm *t)
{
    rt_count_change(t);
    for (int row = 0; row < RT_MAX_ROWS; row++)
    {
        t->row_version[row] = t->version;
    }
}

static bool is_same_state(const RtState *a, const RtState *b)
{
    return (a->row == b->row) && (a->col == b->col) && (a->cursor_visible == b->cursor_visible) &&
           (a->cursor_style == b->cursor_style) && (a->reverse_screen == b->reverse_screen) &&
           (a->video_on == b->video_on) && (a->app_cursor == b->app_cursor) &&
           (a->app_keypad == b->app_keypad) && (a->new_line == b->new_line) &&
           (a->extended == b->extended) && (a->auto_repeat == b->auto_repeat) &&
           (a->key_click == b->key_click) &&
           (a->smooth_scroll == b->smooth_scroll) && (a->grm == b->grm) &&
           (a->national == b->national);
}

/* Count a change of the cursor or of a mode since the last call. */
static void note_state(RtTerm *t)
{
    RtState now;

    rt_term_state(t, &now);
    if (!is_same_state(&now, &t->noted))
    {
        t->noted = now;
        rt_count_change(t);
    }
}

/* Erase the cells from to to of a row, both included. */
void rt_blank(RtTerm *t, int row, int from, int to)
{
    for (int col = from; col <= to; col++)
    {
        *rt_cell_at(t, row, col) = k_blank;
    }
    t->fields_dirty = true;
    rt_touch(t, row);
}

/* Erase whole rows; they become single width. */
void rt_blank_rows(RtTerm *t, int from, int to)
{
    for (int row = from; row <= to; row++)
    {
        rt_blank(t, row, 0, RT_MAX_COLS - 1);
        t->sizes[t->screen][row] = RT_LINE_SINGLE;
    }
}

void rt_roll_up(RtTerm *t, int top, int bottom)
{
    RtCell(*screen)[RT_MAX_COLS] = t->screens[t->screen];
    RtLineSize *sizes = t->sizes[t->screen];

    if ((top == 0) && (t->screen == 0) && (t->cb.line_off != NULL))
    {
        t->cb.line_off(t->cb.ctx, screen[0], t->cols);
    }
    memmove(screen[top], screen[top + 1], (size_t)(bottom - top) * sizeof screen[0]);
    memmove(&sizes[top], &sizes[top + 1], (size_t)(bottom - top) * sizeof sizes[0]);
    rt_blank_rows(t, bottom, bottom);
    for (int row = top; row <= bottom; row++)
    {
        rt_touch(t, row);
    }
}

void rt_roll_down(RtTerm *t, int top, int bottom)
{
    RtCell(*screen)[RT_MAX_COLS] = t->screens[t->screen];
    RtLineSize *sizes = t->sizes[t->screen];

    memmove(screen[top + 1], screen[top], (size_t)(bottom - top) * sizeof screen[0]);
    memmove(&sizes[top + 1], &sizes[top], (size_t)(bottom - top) * sizeof sizes[0]);
    rt_blank_rows(t, top, top);
    for (int row = top; row <= bottom; row++)
    {
        rt_touch(t, row);
    }
}

/* Insert count erased cells at col; cells up to end, included, move right. */
void rt_insert_cells(RtTerm *t, int row, int col, int count, int end)
{
    RtCell *line = rt_cell_at(t, row, 0);
    int size = end - col + 1;

    if (count > size)
    {
        count = size;
    }
    memmove(&line[col + count], &line[col], (size_t)(size - count) * sizeof line[0]);
    rt_blank(t, row, col, col + count - 1);
}

/* Delete count cells at col; cells up to end, included, move left. */
void rt_delete_cells(RtTerm *t, int row, int col, int count, int end)
{
    RtCell *line = rt_cell_at(t, row, 0);
    int size = end - col + 1;

    if (count > size)
    {
        count = size;
    }
    memmove(&line[col], &line[col + count], (size_t)(size - count) * sizeof line[0]);
    rt_blank(t, row, end - count + 1, end);
}

/* The last column the cursor can be in. A wide TDV line has 39 positions (2215 7.8). */
int rt_last_col(const RtTerm *t, int row)
{
    if (t->sizes[t->screen][row] == RT_LINE_SINGLE)
    {
        return t->cols - 1;
    }
    return rt_model_is_tdv(t->model) ? 38 : (t->cols / 2) - 1;
}

void rt_move_to(RtTerm *t, int row, int col)
{
    if (row < 0)
    {
        row = 0;
    }
    if (row >= t->rows)
    {
        row = t->rows - 1;
    }
    if (col > rt_last_col(t, row))
    {
        col = rt_last_col(t, row);
    }
    if (col < 0)
    {
        col = 0;
    }
    t->row = row;
    t->col = col;
    t->wrap_pending = false;
}

void rt_tab_forward(RtTerm *t)
{
    int col = t->col + 1;

    while ((col < t->cols) && !t->tabs[col])
    {
        col++;
    }
    rt_move_to(t, t->row, (col < t->cols) ? col : t->cols - 1);
}

/* The tab stops after a reset. The VT100: every eighth column. The TDV 2200/9 S: every column,
   measured (src/shared/spec/tdv2200/host-sequences.json, B-tab-plain: HT A HT B puts A in column 1
   and B in column 3; B-tab-at-col-20: HT from column 20 goes to 21). */
void rt_default_tabs(RtTerm *t)
{
    const int every = rt_model_is_tdv(t->model) ? 1 : 8;

    for (int col = 0; col < RT_MAX_COLS; col++)
    {
        t->tabs[col] = (col > 0) && ((col % every) == 0);
    }
}

void rt_set_lamp(RtTerm *t, int lamp, RtLampState state)
{
    if (t->lamps[lamp] != state)
    {
        t->lamps[lamp] = state;
        rt_count_change(t);
        if (t->cb.lamps != NULL)
        {
            t->cb.lamps(t->cb.ctx);
        }
    }
}

void rt_send(RtTerm *t, const char *text)
{
    if (t->cb.send != NULL)
    {
        t->cb.send(t->cb.ctx, (const uint8_t *)text, strlen(text));
    }
}

void rt_report(RtTerm *t, const char *name)
{
    t->unhandled++;
    if (t->cb.unhandled != NULL)
    {
        t->cb.unhandled(t->cb.ctx, name);
    }
}

/* Add to a text; what does not fit in size bytes is left out. */
void rt_text_add(char *text, size_t size, const char *more)
{
    size_t used = strlen(text);

    while ((*more != '\0') && ((used + 1u) < size))
    {
        text[used] = *more;
        used++;
        more++;
    }
    text[used] = '\0';
}

static void text_char(char *text, size_t size, uint8_t value)
{
    const char more[2] = {(char)value, '\0'};

    rt_text_add(text, size, more);
}

/* Add a decimal number that is not negative. */
void rt_text_number(char *text, size_t size, int number)
{
    char digits[12];
    size_t at = sizeof digits - 1u;

    digits[at] = '\0';
    do
    {
        at--;
        digits[at] = (char)('0' + (number % 10));
        number /= 10;
    } while (number > 0);
    rt_text_add(text, size, &digits[at]);
}

/* Report a sequence as lead, marker, parameters, intermediates and final byte. A truncated name is
 * still a name. */
void rt_report_sequence(RtTerm *t, const char *lead, uint8_t final)
{
    char name[96] = "";

    rt_text_add(name, sizeof name, lead);
    rt_text_add(name, sizeof name, " ");
    if (t->p.marker != 0u)
    {
        text_char(name, sizeof name, t->p.marker);
    }
    for (int i = 0; (i < t->p.count) && (strlen(name) < 64u); i++)
    {
        rt_text_add(name, sizeof name, (i > 0) ? ";" : "");
        rt_text_number(name, sizeof name, t->p.params[i]);
    }
    for (int i = 0; i < t->p.inter_count; i++)
    {
        text_char(name, sizeof name, t->p.inter[i]);
    }
    text_char(name, sizeof name, final);
    rt_report(t, name);
}

void rt_report_mode(RtTerm *t, int mode, bool set)
{
    char name[32] = "mode ";

    rt_text_add(name, sizeof name, (t->p.marker == '?') ? "?" : "");
    rt_text_number(name, sizeof name, mode);
    rt_text_add(name, sizeof name, set ? " set" : " reset");
    rt_report(t, name);
}

RtSwitches rt_term_default_switches(RtModel model)
{
    RtSwitches switches = {.extended = true, .grm = RT_GRM_SGR};
    /* the measured 9 S has the board fitted (src/shared/spec/tdv2200: graphics board U61/U53) */
    switches.graphics_board = (model == RT_MODEL_TDV2200);

    switches.end_wrap = (model == RT_MODEL_VT100);
    return switches;
}

size_t rt_term_size(void)
{
    return sizeof(RtTerm);
}

RtTerm *rt_term_init(void *memory, size_t size, RtModel model, const RtSwitches *switches,
                     const RtCallbacks *callbacks)
{
    RtTerm *t = memory;

    if ((memory == NULL) || (size < sizeof *t) || (((uintptr_t)memory % alignof(RtTerm)) != 0u))
    {
        return NULL;
    }
    memset(t, 0, sizeof *t);
    t->model = model;
    t->initial = (switches != NULL) ? *switches : rt_term_default_switches(model);
    if (callbacks != NULL)
    {
        t->cb = *callbacks;
    }
    rt_term_reset(t); /* PUSH keys are empty from the memset, and a reset keeps them */
    return t;
}

RtTerm *rt_term_create(RtModel model, const RtSwitches *switches, const RtCallbacks *callbacks)
{
    void *memory = malloc(sizeof(RtTerm));
    RtTerm *t = rt_term_init(memory, sizeof *t, model, switches, callbacks);

    if (t == NULL)
    {
        free(memory);
    }
    return t;
}

void rt_term_destroy(RtTerm *term)
{
    free(term);
}

/* Everything that is neither a screen, a setting nor a callback goes to its power-on value. */
void rt_term_reset(RtTerm *term)
{
    RtTerm *t = term;

    if (term == NULL)
    {
        return;
    }

    t->rows = rt_model_is_tdv(t->model) ? 25 : 24;
    t->cols = 80;
    t->sw = t->initial;
    t->screen = 1;
    rt_blank_rows(t, 0, RT_MAX_ROWS - 1);
    t->screen = 0;
    rt_blank_rows(t, 0, RT_MAX_ROWS - 1);
    memset(&t->p, 0, sizeof t->p);
    memset(&t->saved, 0, sizeof t->saved);
    t->row = 0;
    t->col = 0;
    t->wrap_pending = false;
    t->cursor_visible = true;
    t->cursor_style = RT_CURSOR_BLOCK;
    t->attrs = 0u;
    t->fg = 0u;
    t->bg = 0u;
    t->top = 0;
    t->bottom = t->rows - 1;
    rt_default_tabs(t);
    t->app_cursor = false;
    t->app_keypad = false;
    t->insert = false;
    t->new_line = false;
    t->origin = false;
    t->reverse_screen = false;
    t->video_on = true;
    t->auto_repeat = true;
    t->margin_bell = true;
    /* Key Click: Off on a TDV 2200 (a fresh 9 S unpacks 5F14 as 01, menu "On, Off", measured
       23 December 2026 in RetroCore), On otherwise (2215 5.3, "Key Click On"). */
    t->key_click = (t->model != RT_MODEL_TDV2200);
    t->smooth_scroll = false;
    memset(t->sets, 0, sizeof t->sets);
    if (rt_model_is_tdv(t->model))
    {
        t->sets[2] = 1; /* GraphicsI and GraphicsII, as TDV2200Emulator.ts */
        t->sets[3] = 2;
    }
    t->active_set = 0;
    t->single_shift = 0;
    memset(t->lamps, 0, sizeof t->lamps);
    memset(&t->tdv, 0, sizeof t->tdv);
    t->board_mode = false;
    t->board_esc = 0;
    t->board_count = 0;
    t->pen_hold_count = 0u;
    rt_tek_reset(&t->tek); /* bell_draws stays off: the board's BEL is the bell only (0252) */
    rt_td720_reset(&t->board);
    t->tek4014_on = false;
    rt_tek4014_reset(&t->tek4014);
    t->so_active = false;
    t->dle_left = 0;
    t->has_work = false;
    t->has_rect = false;
    t->message_shown = false;
    t->waiting_count = 0u;
    t->print_waiting = false;
    t->relay_on = false;
    t->relay_held = 0u;
    t->unhandled = 0u;
    rt_touch_all(t);
    note_state(t);
}

void rt_term_feed(RtTerm *term, const uint8_t *data, size_t length)
{
    if ((term == NULL) || (data == NULL))
    {
        return;
    }
    for (size_t i = 0; i < length; i++)
    {
        rt_parse(term, data[i]);
    }
    if (term->fields_dirty && rt_model_is_tdv(term->model) && (term->sw.grm == RT_GRM_ATTR))
    {
        rt_tdv_refresh_fields(term);
    }
    term->fields_dirty = false;
    note_state(term);
}

RtModel rt_term_model(const RtTerm *term)
{
    return (term != NULL) ? term->model : RT_MODEL_TDV2200;
}

const RtTd720 *rt_term_graphics(const RtTerm *term)
{
    if ((term == NULL) || (term->model != RT_MODEL_TDV2200) || !term->sw.graphics_board)
    {
        return NULL;
    }
    return &term->board;
}

bool rt_term_light_pen_waiting(const RtTerm *term)
{
    return (rt_term_graphics(term) != NULL) && term->board.pen_waiting;
}

bool rt_term_light_pen(RtTerm *term, int dot_x, int dot_y)
{
    uint8_t report[7];

    if (!rt_term_light_pen_waiting(term))
    {
        return false;
    }
    const int length = rt_td720_pen_hit(&term->board, dot_x, dot_y, report);

    if ((length > 0) && (term->cb.send != NULL))
    {
        term->cb.send(term->cb.ctx, report, (size_t)length);
    }
    /* back to the board's alpha mode (EndLightPen: the decoder gets US) */
    (void)rt_tek_feed(&term->tek, 0x1Fu, rt_td720_point, &term->board);
    /* the bytes held while the pen waited are read now, in order */
    uint8_t held[sizeof term->pen_hold];
    const size_t count = term->pen_hold_count;

    memcpy(held, term->pen_hold, count);
    term->pen_hold_count = 0u;
    rt_term_feed(term, held, count);
    note_state(term);
    return true;
}

bool rt_term_crosshair(const RtTerm *term)
{
    return (rt_term_graphics(term) != NULL) && term->board.cross_active;
}

bool rt_term_crosshair_key(RtTerm *term, uint8_t code, bool again)
{
    uint8_t report[RT_TD720_REPORT_MAX];

    if (!rt_term_crosshair(term))
    {
        return false;
    }
    const int length = rt_td720_cross_key(&term->board, code, again, report);

    if ((length > 0) && (term->cb.send != NULL))
    {
        term->cb.send(term->cb.ctx, report, (size_t)length);
    }
    if (!term->board.cross_active)
    {
        (void)rt_tek_feed(&term->tek, 0x1Fu, rt_td720_point, &term->board); /* alpha (0280) */
    }
    return true;
}

bool rt_term_crosshair_to(RtTerm *term, int dot_x, int dot_y)
{
    if (!rt_term_crosshair(term))
    {
        return false;
    }
    rt_td720_cross_to(&term->board, dot_x, dot_y);
    return true;
}

const RtTek4014 *rt_term_tek4014(const RtTerm *term)
{
    return ((term != NULL) && term->tek4014_on) ? &term->tek4014 : NULL;
}

const RtTek4014 *rt_term_tek4014_picture(const RtTerm *term)
{
    return ((term != NULL) && ((term->model == RT_MODEL_VT100) || term->sw.xterm_tek))
               ? &term->tek4014
               : NULL;
}

bool rt_term_gin_waiting(const RtTerm *term)
{
    return (rt_term_tek4014(term) != NULL) && term->tek4014.gin;
}

bool rt_term_gin(RtTerm *term, uint8_t lead, int x, int y)
{
    uint8_t report[5];

    if (!rt_term_gin_waiting(term) || (rt_tek4014_gin(&term->tek4014, lead, x, y, report) != 5))
    {
        return false;
    }
    if (term->cb.send != NULL)
    {
        term->cb.send(term->cb.ctx, report, sizeof report);
    }
    note_state(term);
    return true;
}

bool rt_term_in_graphics(const RtTerm *term)
{
    return (term != NULL) && term->board_mode;
}

int rt_term_rows(const RtTerm *term)
{
    return (term != NULL) ? term->rows : 0;
}

int rt_term_cols(const RtTerm *term)
{
    return (term != NULL) ? term->cols : 0;
}

const RtCell *rt_term_row(const RtTerm *term, int row)
{
    if ((term == NULL) || (row < 0) || (row >= term->rows))
    {
        return NULL;
    }
    return term->screens[term->screen][row];
}

RtLineSize rt_term_line_size(const RtTerm *term, int row)
{
    if ((term == NULL) || (row < 0) || (row >= term->rows))
    {
        return RT_LINE_SINGLE;
    }
    return term->sizes[term->screen][row];
}

uint32_t rt_term_version(const RtTerm *term)
{
    return (term != NULL) ? term->version : 0u;
}

uint32_t rt_term_row_version(const RtTerm *term, int row)
{
    return ((term != NULL) && (row >= 0) && (row < term->rows)) ? term->row_version[row] : 0u;
}

void rt_term_state(const RtTerm *term, RtState *state)
{
    if (state == NULL)
    {
        return;
    }
    if (term == NULL)
    {
        memset(state, 0, sizeof *state);
        return;
    }
    state->row = term->row;
    state->col = term->col;
    /* In graphics mode (after US, board fitted) the text cursor is hidden: measured on the 9 S
       (src/shared/spec/tdv2200/host-sequences.json A-c0-top-1F and the three like it); which
       firmware routine hides it is not read (ghidra-command-lists.md open case 1). */
    state->cursor_visible = term->cursor_visible && !term->board_mode;
    state->cursor_style = term->cursor_style;
    state->reverse_screen = term->reverse_screen;
    state->video_on = term->video_on;
    state->app_cursor = term->app_cursor;
    state->app_keypad = term->app_keypad;
    state->new_line = term->new_line;
    state->extended = term->sw.extended;
    state->auto_repeat = term->auto_repeat;
    state->key_click = term->key_click;
    state->smooth_scroll = term->smooth_scroll;
    state->grm = term->sw.grm;
    state->national = term->sw.national;
}

RtLampState rt_term_lamp(const RtTerm *term, int lamp)
{
    if ((term == NULL) || (lamp < 0) || (lamp >= RT_LAMPS))
    {
        return RT_LAMP_OFF;
    }
    return term->lamps[lamp];
}

void rt_term_clear_key(RtTerm *term)
{
    if ((term == NULL) || !rt_model_is_tdv(term->model))
    {
        return;
    }
    for (int lamp = 0; (term->tdv.cll != 2) && (lamp < 3); lamp++)
    {
        rt_set_lamp(term, lamp, RT_LAMP_OFF); /* with CLL on SYN only the SYN code does this */
    }
    rt_tdv_message_clear(term);
    rt_tdv_print_clear(term);
    note_state(term);
}

void rt_term_clear_screen(RtTerm *term)
{
    if (term == NULL)
    {
        return;
    }
    rt_blank_rows(term, 0, term->rows - 1);
    rt_vt_home(term);
    note_state(term);
}

size_t rt_term_push_capacity(int key)
{
    if ((key < 1) || (key > RT_PUSH_KEYS))
    {
        return 0u;
    }
    return (key <= 8) ? 12u : ((key <= 12) ? 32u : 48u);
}

int rt_term_set_push_key(RtTerm *term, int key, const uint8_t *bytes, size_t length)
{
    if ((term == NULL) || (length > rt_term_push_capacity(key)) || ((bytes == NULL) && (length > 0u)))
    {
        return -1;
    }
    if (length > 0u)
    {
        memcpy(term->push[key - 1], bytes, length);
    }
    term->push_length[key - 1] = length;
    return 0;
}

unsigned rt_term_push_loads(const RtTerm *term)
{
    return (term != NULL) ? term->push_loads : 0u;
}

const uint8_t *rt_term_push_key(const RtTerm *term, int key, size_t *length)
{
    if (length == NULL)
    {
        return NULL;
    }
    *length = 0u;
    if ((term == NULL) || (key < 1) || (key > RT_PUSH_KEYS) || (term->push_length[key - 1] == 0u))
    {
        return NULL;
    }
    *length = term->push_length[key - 1];
    return term->push[key - 1];
}

uint32_t rt_term_unhandled(const RtTerm *term)
{
    return (term != NULL) ? term->unhandled : 0u;
}

uint32_t rt_national_unicode(RtNational set, uint32_t code)
{
    /* The positions [ \ ] and { | } ~ of each set, TdvCharacterGenerator.cs of the C# emulator. */
    static const uint16_t k_national[3][7] = {
        {0xC6u, 0xD8u, 0xC5u, 0xE6u, 0xF8u, 0xE5u, 0x7Eu}, /* Norwegian */
        {0xC4u, 0xD6u, 0xC5u, 0xE4u, 0xF6u, 0xE5u, 0x7Eu}, /* Swedish */
        {0xC4u, 0xD6u, 0xDCu, 0xE4u, 0xF6u, 0xFCu, 0xDFu}, /* German */
    };

    if ((set < RT_NATIONAL_NORWEGIAN) || (set > RT_NATIONAL_GERMAN))
    {
        return code;
    }
    if ((code >= 0x5Bu) && (code <= 0x5Du))
    {
        return k_national[set - RT_NATIONAL_NORWEGIAN][code - 0x5Bu];
    }
    if ((code >= 0x7Bu) && (code <= 0x7Eu))
    {
        return k_national[set - RT_NATIONAL_NORWEGIAN][3u + (code - 0x7Bu)];
    }
    return code;
}

uint32_t rt_cell_unicode(const RtCell *cell)
{
    if (cell == NULL)
    {
        return 0u;
    }
    if ((cell->alt_set != 0u) || (cell->font == 4u) || (cell->font == RT_FONT_PAGE))
    {
        return 0u;
    }
    if ((cell->font == 2u) || (cell->font == 3u))
    {
        return rt_tdv_set_unicode(cell->font, cell->codepoint);
    }
    if ((cell->font >= 5u) && (cell->font <= 7u))
    {
        return rt_national_unicode((RtNational)(cell->font - 4), cell->codepoint);
    }
    return cell->codepoint;
}

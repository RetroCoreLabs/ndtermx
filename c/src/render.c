/*
 * render.c - a copied screen into pixels; the rules are in rt_render.h.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "draw_internal.h"

#include <string.h>

_Static_assert(RT_RENDER_TDV_GLYPH_ROWS == RT_TDV_HEIGHT, "rt_render.h and font_internal.h");

const uint8_t *rt_render_tdv_glyph(uint32_t codepoint)
{
    return rt_font_tdv_unicode(codepoint);
}

#define CURSOR_MS 500u  /* TerminalRenderer.cs: one timer of 500 ms; the cursor changes on each */
#define TEXT_MS   1000u /* tick, blinking text on every second one */

/* One frame: what the functions below share. */
typedef struct
{
    const RtScreen *screen;
    const RtLook *look;
    const RtSelection *selection;
    const RtSurface *surface;
    RtPainter *painter;     /* as it will be after the frame */
    const RtCellFont *font; /* the host's font, or NULL */
    int cell_w;
    int cell_h;
} Frame;

static int glyph_height(RtModel model)
{
    return (model == RT_MODEL_VT100) ? RT_VT_HEIGHT : RT_TDV_HEIGHT;
}

RtLook rt_render_look(RtModel model)
{
    /* TerminalPalette.cs and the theme Default of TerminalRenderer.cs */
    static const RtLook k_look = {.foreground = 0xFF00FF88u,
                                  .background = 0xFF001911u,
                                  .cursor = 0xFF00FF88u,
                                  .selection = 0xFF444488u,
                                  .palette = {0xFF000000u, 0xFFCD0000u, 0xFF00CD00u, 0xFFCDCD00u,
                                              0xFF0000EEu, 0xFFCD00CDu, 0xFF00CDCDu, 0xFFE5E5E5u,
                                              0xFF7F7F7Fu, 0xFFFF0000u, 0xFF00FF00u, 0xFFFFFF00u,
                                              0xFF5C5CFFu, 0xFFFF00FFu, 0xFF00FFFFu, 0xFFFFFFFFu},
                                  .scale_x = 1,
                                  .scale_y = 1};
    RtLook look = k_look;

    look.scale_y = (model == RT_MODEL_VT100) ? 2 : 1;
    return look;
}

void rt_render_size_of(int cols, int rows, RtModel model, const RtLook *look, int *width,
                       int *height)
{
    if (width != NULL)
    {
        *width = (look != NULL) ? cols * RT_FONT_WIDTH * look->scale_x : 0;
    }
    if (height != NULL)
    {
        *height = (look != NULL) ? rows * glyph_height(model) * look->scale_y : 0;
    }
}

void rt_render_size(const RtScreen *screen, const RtLook *look, int *width, int *height)
{
    if (screen == NULL)
    {
        rt_render_size_of(0, 0, RT_MODEL_VT100, NULL, width, height);
        return;
    }
    rt_render_size_of(screen->cols, screen->rows, screen->model, look, width, height);
}

/* TerminalPalette.GetRgb. */
static uint32_t indexed_color(const RtLook *look, uint32_t index)
{
    static const uint8_t k_levels[6] = {0u, 95u, 135u, 175u, 215u, 255u};

    if (index < 16u)
    {
        return look->palette[index];
    }
    if (index < 232u)
    {
        const uint32_t cube = index - 16u;

        return 0xFF000000u | ((uint32_t)k_levels[cube / 36u] << 16u) |
               ((uint32_t)k_levels[(cube / 6u) % 6u] << 8u) | k_levels[cube % 6u];
    }
    return 0xFF000000u | ((8u + ((index - 232u) * 10u)) * 0x010101u);
}

static uint32_t cell_color(const RtLook *look, RtColor color, uint32_t standard)
{
    switch (color & 0xFFu)
    {
    case 1u:
        return indexed_color(look, (color >> 8u) & 0xFFu);
    case 2u:
        return 0xFF000000u | (((color >> 8u) & 0xFFu) << 16u) | (((color >> 16u) & 0xFFu) << 8u) |
               (color >> 24u);
    default:
        return standard;
    }
}

/* Half of each part of the colour for low intensity, 40 percent of the way to white for bold. */
static uint32_t shade(uint32_t color, bool bold)
{
    uint32_t out = color & 0xFF000000u;

    for (unsigned shift = 0u; shift <= 16u; shift += 8u)
    {
        const uint32_t part = (color >> shift) & 0xFFu;

        out |= (bold ? part + (((255u - part) * 2u) / 5u) : part / 2u) << shift;
    }
    return out;
}

static uint32_t foreground_of(const Frame *f, const RtCell *cell)
{
    const uint32_t color = cell_color(f->look, cell->fg, f->look->foreground);

    /* Dim halves the colour. A 1-bit picture has one lit level only, and lights a pixel at
       brightness 128 and up (rt_render.h): green halved falls under it, so dim text vanished,
       and dim + reverse (SINTRAN S3-CONFIG's chosen item, ESC [2;7m, D100 trace 22 December
       2026) was dark on dark on the RP2350pc. On such a picture dim is drawn as normal, so
       the text stays readable; 2 bits and full colour keep the darker shade. */
    if (((cell->attrs & RT_ATTR_DIM) != 0u) && (f->surface->format != RT_PIXEL_MONO1))
    {
        return shade(color, false);
    }
    return ((cell->attrs & RT_ATTR_BOLD) != 0u) ? shade(color, true) : color;
}

static bool is_reversed(const Frame *f, const RtCell *cell)
{
    return ((cell->attrs & RT_ATTR_REVERSE) != 0u) != f->screen->state.reverse_screen;
}

static bool is_before(int row_a, int col_a, int row_b, int col_b)
{
    return (row_a < row_b) || ((row_a == row_b) && (col_a < col_b));
}

static bool is_selected(const RtSelection *s, int row, int col)
{
    if (!s->on)
    {
        return false;
    }
    if (s->block)
    {
        const bool in_rows = (s->row0 <= s->row1) ? (row >= s->row0) && (row <= s->row1)
                                                  : (row >= s->row1) && (row <= s->row0);
        const bool in_cols = (s->col0 <= s->col1) ? (col >= s->col0) && (col <= s->col1)
                                                  : (col >= s->col1) && (col <= s->col0);

        return in_rows && in_cols;
    }
    const bool forward = !is_before(s->row1, s->col1, s->row0, s->col0);

    if (forward)
    {
        return !is_before(row, col, s->row0, s->col0) && !is_before(s->row1, s->col1, row, col);
    }
    return !is_before(row, col, s->row1, s->col1) && !is_before(s->row0, s->col0, row, col);
}

static RtRect row_rect(const Frame *f, int row)
{
    const RtRect r = {0, row * f->cell_h, f->screen->cols * f->cell_w, f->cell_h};

    return r;
}

static RtRect cell_rect(const Frame *f, int row, int col)
{
    const int width = (f->screen->sizes[row] == RT_LINE_SINGLE) ? f->cell_w : 2 * f->cell_w;
    const RtRect r = {col * width, row * f->cell_h, width, f->cell_h};

    return r;
}

/* A character the font has not: the outline of the cell without its outermost pixels. */
static void draw_box(const Frame *f, RtRect r, uint32_t color)
{
    const RtRect clip = r;
    const int x = f->look->scale_x;
    const int y = f->look->scale_y;

    rt_draw_fill(f->surface, (RtRect){r.x + x, r.y + y, r.w - (2 * x), y}, clip, color);
    rt_draw_fill(f->surface, (RtRect){r.x + x, r.y + r.h - (2 * y), r.w - (2 * x), y}, clip, color);
    rt_draw_fill(f->surface, (RtRect){r.x + x, r.y + y, x, r.h - (2 * y)}, clip, color);
    rt_draw_fill(f->surface, (RtRect){r.x + r.w - (2 * x), r.y + y, x, r.h - (2 * y)}, clip, color);
}

/* DrawCellGlyph: a wide line is the picture of the cell made larger and cut to the cell. */
static void draw_character(const Frame *f, int row, int col, const RtCell *cell, uint32_t color)
{
    const RtLineSize size = f->screen->sizes[row];
    const bool tall = ((size == RT_LINE_TALL_TOP) || (size == RT_LINE_TALL_BOTTOM));
    const RtRect cell_area = cell_rect(f, row, col);
    const RtRect clip = (size == RT_LINE_SINGLE) ? row_rect(f, row) : cell_area;
    const int top = cell_area.y - ((size == RT_LINE_TALL_BOTTOM) ? f->cell_h : 0);
    RtGlyphDraw glyph = {.rows = rt_font_glyph(f->screen->model, cell),
                         .height = glyph_height(f->screen->model),
                         .scale_x = cell_area.w / RT_FONT_WIDTH,
                         .scale_y = f->look->scale_y * (tall ? 2 : 1)};
    const RtRect line = {cell_area.x, top + ((glyph.height - 2) * glyph.scale_y), cell_area.w,
                         glyph.scale_y};
    const uint32_t unicode = rt_cell_unicode(cell);
    const RtRect area = {cell_area.x, top, cell_area.w, f->cell_h * (tall ? 2 : 1)};

    /* The host's font first; the ROM font for a character it lacks or one Unicode has not. */
    if ((f->font != NULL) && (unicode != 0u) &&
        (f->font->draw(f->font->context, f->surface, area, clip, unicode,
                       (cell->attrs & RT_ATTR_BOLD) != 0u, color) >= 0))
    {
        if ((cell->attrs & RT_ATTR_UNDERLINE) != 0u)
        {
            rt_draw_fill(f->surface, line, clip, color);
        }
        return;
    }
    if (glyph.rows == NULL)
    {
        f->painter->missing++;
        draw_box(f, cell_area, color);
        return;
    }
    rt_draw_glyph(f->surface, &glyph, cell_area.x, top, clip, color);
    if ((cell->attrs & RT_ATTR_BOLD) != 0u)
    {
        glyph.advance = glyph.scale_x;
        rt_draw_glyph(f->surface, &glyph, cell_area.x, top, clip, color);
    }
    if ((cell->attrs & RT_ATTR_UNDERLINE) != 0u)
    {
        rt_draw_fill(f->surface, line, clip, color);
    }
}

static void draw_cursor(const Frame *f)
{
    RtRect r = cell_rect(f, f->painter->cursor_row, f->painter->cursor_col);
    const RtRect clip = row_rect(f, f->painter->cursor_row);

    switch (f->painter->cursor_style)
    {
    case RT_CURSOR_UNDERLINE:
    case RT_CURSOR_BLINK_UNDERLINE:
        r.y += r.h - (2 * f->look->scale_y);
        r.h = 2 * f->look->scale_y;
        break;
    case RT_CURSOR_BAR:
    case RT_CURSOR_BLINK_BAR:
        r.x -= f->look->scale_x;
        r.w = 2 * f->look->scale_x;
        break;
    case RT_CURSOR_BLOCK:
    case RT_CURSOR_BLINK_BLOCK:
    default:
        break;
    }
    rt_draw_fill(f->surface, r, clip, f->look->cursor);
}

/* A cell of ESC A to ESC L is a ROM picture even when its byte is a space: code 20h in a page is
   a real picture (100h '#', 2C0h a heart), never blank (the TDV firmware session's answer of
   18 December 2026; found by check_pages on 19 December 2026). */
static bool is_visible(const Frame *f, const RtCell *cell)
{
    const bool blank = (cell->codepoint == 0u) ||
                       ((cell->codepoint == 0x20u) && (cell->font != RT_FONT_PAGE));

    return !blank &&
           ((cell->attrs & RT_ATTR_HIDDEN) == 0u) &&
           (((cell->attrs & RT_ATTR_BLINK) == 0u) || f->painter->blink_on);
}

/* Backgrounds first: the second glyph of a bold character may reach into the next cell. */
static void draw_row(const Frame *f, int row)
{
    const RtScreen *s = f->screen;
    const int cols = (s->sizes[row] == RT_LINE_SINGLE) ? s->cols : s->cols / 2;
    const uint32_t ground = s->state.reverse_screen ? f->look->foreground : f->look->background;

    if (!s->state.video_on)
    {
        rt_draw_fill(f->surface, row_rect(f, row), row_rect(f, row), f->look->background);
        return;
    }
    rt_draw_fill(f->surface, row_rect(f, row), row_rect(f, row), ground);
    for (int col = 0; col < cols; col++)
    {
        const RtCell *cell = &s->cells[row][col];
        const RtRect r = cell_rect(f, row, col);
        uint32_t color = is_reversed(f, cell) ? foreground_of(f, cell)
                                              : cell_color(f->look, cell->bg, f->look->background);

        if (is_selected(f->selection, row, col))
        {
            color = f->look->selection;
        }
        rt_draw_fill(f->surface, r, r, color);
    }
    for (int col = 0; col < cols; col++)
    {
        const RtCell *cell = &s->cells[row][col];

        if (is_visible(f, cell))
        {
            draw_character(f, row, col, cell,
                           is_reversed(f, cell) ? cell_color(f->look, cell->bg, f->look->background)
                                                : foreground_of(f, cell));
        }
        if ((f->painter->cursor_row == row) && (f->painter->cursor_col == col))
        {
            draw_cursor(f);
        }
    }
}

static bool row_blinks(const RtScreen *s, int row)
{
    for (int col = 0; col < s->cols; col++)
    {
        if ((s->cells[row][col].attrs & RT_ATTR_BLINK) != 0u)
        {
            return true;
        }
    }
    return false;
}

static bool cursor_blinks(const RtScreen *s)
{
    return s->state.cursor_visible && (s->state.cursor_style >= RT_CURSOR_BLINK_BLOCK);
}

/* What the surface will show, but for the rows and the count of missing characters. */
static RtPainter next_state(const Frame *f, const RtPainter *old, uint32_t now_ms)
{
    const RtState *state = &f->screen->state;
    RtPainter p = *old;
    const bool shown = state->video_on && state->cursor_visible &&
                       (!cursor_blinks(f->screen) || (((now_ms / CURSOR_MS) & 1u) == 0u));

    p.valid = true;
    p.surface = *f->surface;
    p.look = *f->look;
    p.selection = *f->selection;
    p.model = f->screen->model;
    p.rows = f->screen->rows;
    p.cols = f->screen->cols;
    p.cursor_row = shown ? state->row : -1;
    p.cursor_col = shown ? state->col : -1;
    p.cursor_style = state->cursor_style;
    p.blink_on = ((now_ms / TEXT_MS) & 1u) == 0u;
    p.reverse = state->reverse_screen;
    p.video = state->video_on;
    return p;
}

static bool same_surface(const RtSurface *a, const RtSurface *b)
{
    return (a->pixels == b->pixels) && (a->width == b->width) && (a->height == b->height) &&
           (a->stride == b->stride) && (a->format == b->format);
}

static bool same_look(const RtLook *a, const RtLook *b)
{
    return (a->foreground == b->foreground) && (a->background == b->background) &&
           (a->cursor == b->cursor) && (a->selection == b->selection) &&
           (a->scale_x == b->scale_x) && (a->scale_y == b->scale_y) &&
           (memcmp(a->palette, b->palette, sizeof a->palette) == 0);
}

static bool everything_changed(const RtPainter *a, const RtPainter *b)
{
    return !a->valid || (a->model != b->model) || (a->rows != b->rows) || (a->cols != b->cols) ||
           (a->reverse != b->reverse) || (a->video != b->video) ||
           !same_surface(&a->surface, &b->surface) || !same_look(&a->look, &b->look);
}

static bool selection_changed(const Frame *f, const RtPainter *old, int row)
{
    for (int col = 0; col < f->screen->cols; col++)
    {
        if (is_selected(&old->selection, row, col) != is_selected(f->selection, row, col))
        {
            return true;
        }
    }
    return false;
}

static bool row_changed(const Frame *f, const RtPainter *old, int row)
{
    const RtPainter *p = f->painter;
    const bool cursor_same = (old->cursor_row == p->cursor_row) &&
                             (old->cursor_col == p->cursor_col) &&
                             (old->cursor_style == p->cursor_style);

    return (old->row_version[row] != f->screen->row_version[row]) ||
           (!cursor_same && ((row == old->cursor_row) || (row == p->cursor_row))) ||
           ((old->blink_on != p->blink_on) && row_blinks(f->screen, row)) ||
           ((old->selection.on || f->selection->on) && selection_changed(f, old, row));
}

/* Add a row to the parts drawn. Returns their number. */
static int add_rect(RtRect *rects, int max_rects, int count, RtRect r)
{
    if ((rects == NULL) || (max_rects <= 0))
    {
        return (count == 0) ? 1 : count;
    }
    if ((count > 0) && (((rects[count - 1].y + rects[count - 1].h) == r.y) || (count == max_rects)))
    {
        rects[count - 1].h = r.y + r.h - rects[count - 1].y;
        return count;
    }
    rects[count] = r;
    return count + 1;
}

static bool is_look_valid(const RtLook *look)
{
    return (look->scale_x >= 1) && (look->scale_x <= RT_SCALE_MAX) && (look->scale_y >= 1) &&
           (look->scale_y <= RT_SCALE_MAX);
}

int rt_render_paint(RtPainter *painter, const RtScreen *screen, const RtLook *look,
                    const RtSurface *surface, const RtPaint *paint)
{
    static const RtSelection k_none = {.on = false};
    static const RtPaint k_plain = {.selection = NULL};
    const RtPaint *job = (paint != NULL) ? paint : &k_plain;
    int width = 0;
    int height = 0;
    int count = 0;

    if ((painter == NULL) || (screen == NULL) || (look == NULL) || (surface == NULL) ||
        !is_look_valid(look))
    {
        return RT_RENDER_E_ARGUMENT;
    }
    rt_render_size(screen, look, &width, &height);
    if (!rt_draw_fits(surface, width, height))
    {
        return RT_RENDER_E_SURFACE;
    }
    const RtPainter old = *painter;
    const Frame f = {.screen = screen,
                     .look = look,
                     .selection = (job->selection != NULL) ? job->selection : &k_none,
                     .surface = surface,
                     .painter = painter,
                     .font = ((job->font != NULL) && (job->font->draw != NULL)) ? job->font : NULL,
                     .cell_w = RT_FONT_WIDTH * look->scale_x,
                     .cell_h = glyph_height(screen->model) * look->scale_y};

    *painter = next_state(&f, &old, job->now_ms);
    const bool all = everything_changed(&old, painter);

    for (int row = 0; row < screen->rows; row++)
    {
        if (all || row_changed(&f, &old, row))
        {
            draw_row(&f, row);
            painter->row_version[row] = screen->row_version[row];
            count = add_rect(job->rects, job->max_rects, count, row_rect(&f, row));
        }
    }
    return count;
}

uint32_t rt_render_next(const RtScreen *screen, uint32_t now_ms)
{
    uint32_t wait = UINT32_MAX;

    if ((screen == NULL) || !screen->state.video_on)
    {
        return wait;
    }
    if (cursor_blinks(screen))
    {
        wait = CURSOR_MS - (now_ms % CURSOR_MS);
    }
    for (int row = 0; row < screen->rows; row++)
    {
        if (row_blinks(screen, row))
        {
            const uint32_t text = TEXT_MS - (now_ms % TEXT_MS);

            return (text < wait) ? text : wait;
        }
    }
    return wait;
}

bool rt_render_cell_at(const RtScreen *screen, const RtLook *look, int x, int y, int *row, int *col)
{
    int width = 0;
    int height = 0;

    if ((row == NULL) || (col == NULL))
    {
        return false;
    }
    rt_render_size(screen, look, &width, &height); /* 0 by 0 without a screen or a look */
    if ((x < 0) || (y < 0) || (x >= width) || (y >= height))
    {
        return false;
    }
    *row = y / (glyph_height(screen->model) * look->scale_y);
    *col = x / (RT_FONT_WIDTH * look->scale_x * ((screen->sizes[*row] == RT_LINE_SINGLE) ? 1 : 2));
    return true;
}

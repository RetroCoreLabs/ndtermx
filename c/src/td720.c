/*
 * td720.c - the TDV 2200's TD720 graphics board: its 720 x 336 dot picture, dot writers, line
 * patterns and line walk (rt_tek.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * A port of Td720Picture.cs, Td720LinePatterns.cs and the board picture path of
 * TektronixPlotter.cs of the C# RetroTerm (commit 075d315). The ROM addresses are those the C#
 * read in the board ROM 067141 (U61). Dots are x 0-719 from the left and y 0-335 from the
 * bottom, as the board's routines take them; the board's own memory layout (four banks of
 * 96-byte rows, column offset F2BB) does not change which dot is which and is not copied. A dot
 * outside the picture is dropped (C# BUGS.md B64).
 */
#include "retroterm/rt_tek.h"

#include <string.h>

#include "draw_internal.h"
#include "td720_font.h"

/* The board's rounded scaling, 0BB6, and its limits (0B4A/0B65, 0B80/0B9B). */
#define DOT_MAX_X 719
#define DOT_MAX_Y 335
#define TEK_MAX_X 1023
#define TEK_MAX_Y 779

/* The keyboard cross-hair: its start (0080, 0085), arms (1E76, 1E9E) and largest step (1CBD). */
#define CROSS_START_X     0x168
#define CROSS_START_Y     0xA8
#define CROSS_HALF_WIDTH  12
#define CROSS_HALF_HEIGHT 9
#define CROSS_STEP_MAX    20

#define USER_AREA   10 /* bytes of one host pattern */
#define MAX_NUMBERS 11 /* numbers the board's parser keeps (04FF) */

/* The ROM patterns, 0F4C to 0F57, and where patterns 0 to 4 start (table at 0F3C). */
static const uint8_t k_rom_patterns[] = {
    0x7F, 0xFF,             /* 0F4C: ESC ` solid */
    0x09, 0x88,             /* 0F4E: ESC a */
    0x09, 0x08, 0x11, 0x88, /* 0F50: ESC b */
    0x11, 0x90,             /* 0F54: ESC c */
    0x19, 0x98,             /* 0F56: ESC d */
};
static const int k_rom_start[5] = {0, 2, 4, 8, 10};

static int scale_rounded(int value, int numerator, int denominator)
{
    return ((value * numerator) + (denominator / 2)) / denominator;
}

int rt_td720_dot_x(int x)
{
    return scale_rounded(x, DOT_MAX_X, TEK_MAX_X);
}

int rt_td720_dot_y(int y)
{
    return scale_rounded(y, DOT_MAX_Y, TEK_MAX_Y);
}

void rt_td720_clear(RtTd720 *b)
{
    if (b != NULL)
    {
        memset(b->dots, 0, sizeof b->dots);
    }
}

void rt_td720_reset(RtTd720 *b)
{
    if (b == NULL)
    {
        return;
    }
    rt_td720_clear(b);
    b->writing_mode = 0;
    b->pattern = 0;
    memset(b->user_patterns, 0xFF, sizeof b->user_patterns); /* start-up sets them solid */
    b->coordinates_are_dots = false;
    b->last_x = 0;
    b->last_y = 0;
    b->text_x = 0; /* after start-up the point is 0,0 dots and the margin 0 (C# 341) */
    b->text_y = 0;
    b->text_margin = 0;
    b->pen_selected = false;
    b->pen_waiting = false;
    b->pen_saved_x = 0;
    b->pen_saved_y = 0;
    b->report_end[0] = 0x0Du; /* CR and none, as the C# (TDV2200Emulator _reportEnd1, 2) */
    b->report_end[1] = 0xFFu;
    b->skip_text = false;
    b->cross_active = false;
    b->cross_shown = false;
    b->cross_step_grows = true; /* on after start-up, as the C# (CrosshairStepGrows) */
    b->cross_draws = false;
    b->cross_x = CROSS_START_X;
    b->cross_y = CROSS_START_Y;
    b->cross_step = 1;
    b->cross_last_key = 0;
    b->cross_last_byte = 0u;
    b->cross_saved_mode = 0;
    b->cross_saved_x = 0;
    b->cross_saved_y = 0;
}

bool rt_td720_set_writing_mode(RtTd720 *b, int mode)
{
    if ((b == NULL) || (mode < 0) || (mode > 2))
    {
        return false; /* 07E9: CP 3; RET NC */
    }
    b->writing_mode = mode;
    return true;
}

static bool inside(int x, int y)
{
    return (x >= 0) && (x < RT_TD720_WIDTH) && (y >= 0) && (y < RT_TD720_HEIGHT);
}

bool rt_td720_is_lit(const RtTd720 *b, int x, int y)
{
    if ((b == NULL) || !inside(x, y))
    {
        return false;
    }
    return (b->dots[y][x / 8] & (0x80u >> (x % 8))) != 0u;
}

void rt_td720_write_dot(RtTd720 *b, int x, int y)
{
    if ((b == NULL) || !inside(x, y))
    {
        return;
    }
    uint8_t *const cell = &b->dots[y][x / 8];
    const uint8_t bit = (uint8_t)(0x80u >> (x % 8));

    switch (b->writing_mode)
    {
    case 1:
        *cell = (uint8_t)(*cell & ~bit); /* 08E7: CPL; AND (HL) */
        break;
    case 2:
        *cell = (uint8_t)(*cell ^ bit); /* 08E3: XOR (HL) */
        break;
    default:
        *cell = (uint8_t)(*cell | bit); /* 08EC: OR (HL) */
        break;
    }
}

void rt_td720_invert_dot(RtTd720 *b, int x, int y)
{
    if ((b == NULL) || !inside(x, y))
    {
        return;
    }
    b->dots[y][x / 8] = (uint8_t)(b->dots[y][x / 8] ^ (0x80u >> (x % 8)));
}

bool rt_td720_select_pattern(RtTd720 *b, uint8_t final)
{
    if (b == NULL)
    {
        return false;
    }
    if ((final >= 'x') && (final <= 'z'))
    {
        b->pattern = final - 0x73; /* 5 to 7 */
        return true;
    }
    /* 0290-0296 send every ESC 60h-7Ah here; 03C7 keeps finals whose low three bits are below
       5, so ESC h-l and ESC p-t pick 0-4 too */
    if ((final >= '`') && (final < 'x') && ((final & 7u) < 5u))
    {
        b->pattern = (int)(final & 7u);
        return true;
    }
    return false;
}

bool rt_td720_define_pattern(RtTd720 *b, uint8_t final, const int *numbers, int count)
{
    int at;

    if (b == NULL)
    {
        return false;
    }
    if (final == 'a')
    {
        at = 0;
    }
    else if ((final == 'b') || (final == 'c'))
    {
        at = USER_AREA; /* both write F2C9; nothing writes F2D3 */
    }
    else
    {
        return false;
    }
    if (numbers == NULL)
    {
        count = 0;
    }
    const int n_used = (count < 1) ? 1 : ((count > MAX_NUMBERS) ? MAX_NUMBERS : count);
    int on = 1;

    /* each number n is (n AND 3Fh) x 2 plus an on bit that flips; the last gets bit 7. Eleven
       numbers run into the next area, as in the board's RAM. */
    for (int i = 0; i < n_used; i++)
    {
        /* the board's parser gives no negative number; one from a caller counts as 0 */
        const int n = ((i < count) && (numbers[i] > 0)) ? numbers[i] : 0;
        uint8_t value = (uint8_t)((((unsigned)n & 0x3Fu) << 1u) + (unsigned)on);

        if (i == (n_used - 1))
        {
            value = (uint8_t)(value | 0x80u);
        }
        b->user_patterns[at + i] = value;
        on ^= 1;
    }
    return true;
}

/* The selected pattern and how many bytes may be read from it. */
static const uint8_t *selected_pattern(const RtTd720 *b, int *length)
{
    if (b->pattern < 5)
    {
        *length = (int)sizeof k_rom_patterns - k_rom_start[b->pattern];
        return &k_rom_patterns[k_rom_start[b->pattern]];
    }
    *length = (int)sizeof b->user_patterns - ((b->pattern - 5) * USER_AREA);
    return &b->user_patterns[(b->pattern - 5) * USER_AREA];
}

/*
 * The board's walk through the pattern, draw_vector 08A8-08DB: before each dot the byte value
 * goes down by 2; while 0 or more the dot uses its bit 0; below 0 the next byte is taken (back
 * to the first after one with bit 7) and the dot uses its bit 0 at once. Started again for every
 * line, so the first run is n dots and every later one n + 1.
 */
typedef struct
{
    const uint8_t *pattern;
    int length;
    int index;
    int value;
} PatternWalk;

static void walk_start(PatternWalk *w, const RtTd720 *b)
{
    w->pattern = selected_pattern(b, &w->length);
    w->index = 0;
    w->value = (int)(w->pattern[0] & 0x7Fu);
}

static bool walk_next(PatternWalk *w)
{
    w->value -= 2;
    if (w->value < 0)
    {
        /* a pattern never ending in bit 7 (RAM written past its end) stops at what is held */
        const bool last = ((w->pattern[w->index] & 0x80u) != 0u) || ((w->index + 1) >= w->length);

        w->index = last ? 0 : (w->index + 1);
        w->value = (int)(w->pattern[w->index] & 0x7Fu);
    }
    return ((unsigned)w->value & 1u) != 0u; /* value is 0 or more here */
}

/*
 * One line, board ROM 0811-0972: the ends swapped so the walk starts at the left; x is the
 * longer side only when dy is smaller than dx; the error starts at 2 x shorter - longer, grows
 * by 2 x shorter while negative, else by that minus 2 x longer with a step on the shorter side
 * too (so 0 steps both ways); longer + 1 dots, each written when the pattern has it on.
 */
void rt_td720_line(RtTd720 *b, int from_x, int from_y, int to_x, int to_y)
{
    if (b == NULL)
    {
        return;
    }
    if (to_x < from_x)
    {
        const int sx = from_x;
        const int sy = from_y;

        from_x = to_x;
        from_y = to_y;
        to_x = sx;
        to_y = sy;
    }
    const int dx = to_x - from_x;
    const int step_y = (to_y < from_y) ? -1 : 1;
    const int dy = (to_y < from_y) ? (from_y - to_y) : (to_y - from_y);
    const bool along_x = dy < dx;
    const int longer = along_x ? dx : dy;
    const int shorter = along_x ? dy : dx;
    int error = (2 * shorter) - longer;
    int x = from_x;
    int y = from_y;
    PatternWalk walk;

    walk_start(&walk, b);
    for (int i = 0; i <= longer; i++)
    {
        if (walk_next(&walk))
        {
            rt_td720_write_dot(b, x, y);
        }
        if (error < 0)
        {
            error += 2 * shorter;
            if (along_x)
            {
                x++;
            }
            else
            {
                y += step_y;
            }
        }
        else
        {
            error += (2 * shorter) - (2 * longer);
            x++;
            y += step_y;
        }
    }
}

void rt_td720_point(void *context, const RtTekDecoder *decoder, int x, int y)
{
    RtTd720 *const b = context;

    if ((b == NULL) || (decoder == NULL))
    {
        return;
    }
    if (b->coordinates_are_dots)
    {
        /* back to Tektronix units: the inverse of 0BB6, x 1023/719 and y 779/335, rounded */
        x = scale_rounded(x, TEK_MAX_X, DOT_MAX_X);
        y = scale_rounded(y, TEK_MAX_Y, DOT_MAX_Y);
    }
    if (decoder->mode == RT_TEK_POINT)
    {
        rt_td720_write_dot(b, rt_td720_dot_x(x), rt_td720_dot_y(y));
    }
    else if (!decoder->next_starts_figure)
    {
        rt_td720_line(b, rt_td720_dot_x(b->last_x), rt_td720_dot_y(b->last_y), rt_td720_dot_x(x),
                      rt_td720_dot_y(y));
    }
    b->last_x = x;
    b->last_y = y;
    /* every point is also the text position, and puts the margin back to 0 (05AF) */
    b->text_x = rt_td720_dot_x(x);
    b->text_y = rt_td720_dot_y(y);
    b->text_margin = 0;
}

/* The board's limits for text: right edge 2D0h, top line 146h, second margin 168h (06B1, 06DD,
   0717). */
#define TEXT_RIGHT_EDGE 0x2D0
#define TEXT_TOP_LINE   0x146
#define TEXT_MARGIN_2   0x168

/* 0647 and 06EC: a line down; below the bottom, back to the top line with the margin swapped
   between 0 and 360, the column kept relative to the margin (0717). */
static void text_line_feed(RtTd720 *b)
{
    b->text_y -= TD720_LINE;
    if (b->text_y >= 0)
    {
        return;
    }
    const int from_margin = (b->text_x > b->text_margin) ? (b->text_x - b->text_margin) : 0;

    b->text_y = TEXT_TOP_LINE;
    b->text_margin = (b->text_margin == 0) ? TEXT_MARGIN_2 : 0;
    b->text_x = from_margin + b->text_margin;
}

/* 06CA: past the left edge, to the last place a character fits on the right. */
static void text_fit_left(RtTd720 *b)
{
    if (b->text_x < 0)
    {
        b->text_x = (TEXT_RIGHT_EDGE - 1) - TD720_ADVANCE;
    }
}

/* 06B1: no room for another character on the right: CR, then LF. */
static void text_fit_right(RtTd720 *b)
{
    if ((TEXT_RIGHT_EDGE - TD720_ADVANCE - b->text_x) < 0)
    {
        b->text_x = b->text_margin;
        text_line_feed(b);
    }
}

/* 06DD: never above the top line. */
static void text_fit_top(RtTd720 *b)
{
    if (b->text_y > TEXT_TOP_LINE)
    {
        b->text_y = TEXT_TOP_LINE;
    }
}

/* 125D: one character of font 0 at the text position, set dots only, through the writing
   mode; a flagged character two rows lower (0F8B). Font choice (ESC " 1 ; p h), size
   multipliers, slant and downloaded fonts are not built: font 0 at size 1. */
static void text_draw(RtTd720 *b, uint8_t code)
{
    const int index = code - 0x20;
    const int bottom = b->text_y + ((g_td720_font_drop[0][index] == '1') ? TD720_DROP : 0);

    for (int row = 0; row < TD720_FONT_ROWS; row++)
    {
        const uint8_t dots = g_td720_font[0][index][row];

        for (int column = 0; column < TD720_FONT_COLS; column++)
        {
            if ((dots & (0x40u >> (unsigned)column)) != 0u)
            {
                rt_td720_write_dot(b, b->text_x + column, bottom + row);
            }
        }
    }
}

bool rt_td720_text(RtTd720 *b, uint8_t byte)
{
    if (b == NULL)
    {
        return false;
    }
    /* each control runs only the edge check its routine jumps to; a character runs all of
       06A2 (left, right, top) */
    switch (byte)
    {
    case 0x0D:
        b->text_x = b->text_margin;
        return true;
    case 0x0A:
        text_line_feed(b);
        return true;
    case 0x0B:
        b->text_y += TD720_LINE;
        text_fit_top(b);
        return true;
    case 0x08:
        b->text_x -= TD720_ADVANCE;
        text_fit_left(b);
        return true;
    case 0x09:
        b->text_x += TD720_ADVANCE;
        text_fit_right(b);
        return true;
    default:
        break;
    }
    if ((byte < 0x20u) || (byte > 0x7Eu))
    {
        return false; /* BEL and ESC go on (0EF9, 0284); the rest the board ignores */
    }
    text_draw(b, byte);
    b->text_x += TD720_ADVANCE;
    text_fit_left(b);
    text_fit_right(b);
    text_fit_top(b);
    return true;
}

void rt_td720_paint(const RtTd720 *b, const RtSurface *surface, RtRect area, uint32_t ink,
                    uint32_t ground)
{
    if ((b == NULL) || (surface == NULL) || (area.w <= 0) || (area.h <= 0))
    {
        return;
    }
    const RtRect clip = {0, 0, surface->width, surface->height};

    /* A pixel shows the dots under it: when the picture is made smaller, a pixel is lit when
       any dot it covers is lit, so no line or text dot is lost (Ronny, 10 December 2026: the
       grid lost most of its lines); when it is made larger, the dot under the pixel's middle. */
    for (int py = 0; py < area.h; py++)
    {
        const int top = (RT_TD720_HEIGHT - 1) - ((py * RT_TD720_HEIGHT) / area.h);
        const int bottom_end =
            (RT_TD720_HEIGHT - 1) - ((((py + 1) * RT_TD720_HEIGHT) / area.h) - 1);
        const int y_last = (bottom_end < top) ? bottom_end : top;
        int start = 0;
        bool on = false;

        for (int px = 0; px <= area.w; px++)
        {
            bool now = false;

            if (px < area.w)
            {
                const int x0 = (px * RT_TD720_WIDTH) / area.w;
                int x1 = ((px + 1) * RT_TD720_WIDTH) / area.w;

                x1 = (x1 > x0) ? x1 : (x0 + 1);
                for (int y = y_last; (y <= top) && !now; y++)
                {
                    for (int x = x0; (x < x1) && !now; x++)
                    {
                        now = rt_td720_is_lit(b, x, y);
                    }
                }
            }
            if ((px > 0) && ((px == area.w) || (now != on)))
            {
                rt_draw_fill(surface, (RtRect){area.x + start, area.y + py, px - start, 1}, clip,
                             on ? ink : ground);
                start = px;
            }
            on = now;
        }
    }
}

bool rt_td720_sequence(RtTd720 *b, const int *numbers, int count, uint8_t final)
{
    if ((b == NULL) || (numbers == NULL))
    {
        return false;
    }
    const int first = (count > 0) ? numbers[0] : 0;
    const int second = (count > 1) ? numbers[1] : 0;

    switch (final)
    {
    case 'q':
        if ((first == 0) || (first == 1))
        {
            b->pen_selected = (first == 1); /* 1BC6 stores only 0 or 1 */
        }
        return true;
    case 'h':
        if (first == 9)
        {
            rt_td720_clear(b); /* the picture only, the text screen stays; as the C# */
            return true;
        }
        if ((second != 0) && (second != 1))
        {
            return false; /* 1BC6 stores only 0 or 1 */
        }
        switch (first)
        {
        case 5:
            b->coordinates_are_dots = (second == 1); /* F09F, as the C# (ESC " 5 ; 1 h) */
            return true;
        case 15:
            b->cross_step_grows = (second == 1); /* F05E, 04DD */
            return true;
        case 16:
            b->cross_draws = (second == 1); /* F060, 04E8 */
            return true;
        default:
            return false;
        }
    case 'l':
        if (count > 0)
        {
            b->report_end[0] = (uint8_t)first; /* low byte of each (03EB) */
            b->report_end[1] = (uint8_t)second;
        }
        return true;
    default:
        return false;
    }
}

bool rt_td720_start_pen(RtTd720 *b)
{
    if ((b == NULL) || !b->pen_selected)
    {
        return false;
    }
    b->pen_waiting = true;
    b->pen_saved_x = b->text_x;
    b->pen_saved_y = b->text_y;
    return true;
}

static int clamp_to(int value, int highest)
{
    return (value < 0) ? 0 : ((value > highest) ? highest : value);
}

/* The end bytes of a report, FFh for none (0764). */
static int put_end(const RtTd720 *b, uint8_t *out)
{
    int n = 0;

    for (int i = 0; i < 2; i++)
    {
        if (b->report_end[i] != 0xFFu)
        {
            out[n++] = b->report_end[i];
        }
    }
    return n;
}

/* A place as X high, X low, Y high, Y low and the end bytes (0741): Tektronix units, or dots
   after ESC " 5 ; 1 h. */
static int put_place(const RtTd720 *b, int x, int y, uint8_t *out)
{
    if (!b->coordinates_are_dots)
    {
        x = scale_rounded(x, TEK_MAX_X, DOT_MAX_X);
        y = scale_rounded(y, TEK_MAX_Y, DOT_MAX_Y);
    }
    out[0] = (uint8_t)((((unsigned)x >> 5u) & 0x1Fu) + 0x20u);
    out[1] = (uint8_t)(((unsigned)x & 0x1Fu) + 0x20u);
    out[2] = (uint8_t)((((unsigned)y >> 5u) & 0x1Fu) + 0x20u);
    out[3] = (uint8_t)(((unsigned)y & 0x1Fu) + 0x20u);
    return 4 + put_end(b, &out[4]);
}

int rt_td720_pen_hit(RtTd720 *b, int dot_x, int dot_y, uint8_t out[7])
{
    if ((b == NULL) || (out == NULL) || !b->pen_waiting)
    {
        return 0;
    }
    out[0] = 0x40u; /* '@' (F324) */
    const int n = 1 + put_place(b, clamp_to(dot_x, DOT_MAX_X), clamp_to(dot_y, DOT_MAX_Y), &out[1]);

    b->pen_waiting = false;
    b->skip_text = true; /* 080B */
    b->text_x = b->pen_saved_x;
    b->text_y = b->pen_saved_y;
    return n;
}

/* 1E55 and 1E60: put the cross-hair into the picture or take it out. 1E73 inverts the two bars;
   the middle dot is inverted by both, so it is the one dot that does not change. */
static void cross_show(RtTd720 *b, bool show)
{
    if (b->cross_shown == show)
    {
        return;
    }
    for (int x = b->cross_x - CROSS_HALF_WIDTH; x <= (b->cross_x + CROSS_HALF_WIDTH); x++)
    {
        rt_td720_invert_dot(b, x, b->cross_y);
    }
    for (int y = b->cross_y - CROSS_HALF_HEIGHT; y <= (b->cross_y + CROSS_HALF_HEIGHT); y++)
    {
        rt_td720_invert_dot(b, b->cross_x, y);
    }
    b->cross_shown = show;
}

void rt_td720_start_cross(RtTd720 *b)
{
    if (b == NULL)
    {
        return;
    }
    b->cross_active = true;
    b->cross_saved_x = b->text_x;
    b->cross_saved_y = b->text_y;
    b->cross_saved_mode = b->writing_mode;
    b->writing_mode = 2;
    b->cross_last_byte = 0u;
    b->skip_text = true; /* 080B */
    cross_show(b, true);
}

/* 1C67-1C7B: the writing mode and the text point back. */
static void cross_end(RtTd720 *b)
{
    cross_show(b, false);
    b->cross_active = false;
    b->writing_mode = b->cross_saved_mode;
    b->text_x = b->cross_saved_x;
    b->text_y = b->cross_saved_y;
}

void rt_td720_cross_to(RtTd720 *b, int dot_x, int dot_y)
{
    if ((b == NULL) || !b->cross_active)
    {
        return;
    }
    const int from_x = b->cross_x;
    const int from_y = b->cross_y;

    cross_show(b, false);
    b->cross_x = clamp_to(dot_x, DOT_MAX_X);
    b->cross_y = clamp_to(dot_y, DOT_MAX_Y);
    if (b->cross_draws)
    {
        /* 1DAB-1DBE: the line in the writing mode from before ESC SUB, then invert again */
        b->writing_mode = b->cross_saved_mode;
        rt_td720_line(b, from_x, from_y, b->cross_x, b->cross_y);
        b->writing_mode = 2;
    }
    cross_show(b, true);
}

int rt_td720_cross_key(RtTd720 *b, uint8_t code, bool again, uint8_t out[RT_TD720_REPORT_MAX])
{
    if ((b == NULL) || (out == NULL) || !b->cross_active)
    {
        return 0;
    }
    if (code < 0x7Fu)
    {
        cross_end(b);
        out[0] = code;
        return 1 + put_place(b, b->cross_x, b->cross_y, &out[1]); /* 1C88 */
    }
    cross_show(b, false);
    if (!again || !b->cross_step_grows || ((int)code != b->cross_last_key))
    {
        b->cross_step = 1; /* 1C9A-1CB0 */
        b->cross_last_key = (int)code;
    }
    const int step = b->cross_step;

    switch (code)
    {
    case RT_TD720_KEY_UP:
        rt_td720_cross_to(b, b->cross_x, b->cross_y + step);
        break;
    case RT_TD720_KEY_DOWN:
        rt_td720_cross_to(b, b->cross_x, b->cross_y - step);
        break;
    case RT_TD720_KEY_RIGHT:
        rt_td720_cross_to(b, b->cross_x + step, b->cross_y);
        break;
    case RT_TD720_KEY_LEFT:
        rt_td720_cross_to(b, b->cross_x - step, b->cross_y);
        break;
    default:
        break; /* 1C95: only hidden */
    }
    b->cross_step = ((step + 2) > CROSS_STEP_MAX) ? CROSS_STEP_MAX : (step + 2); /* 1CB5-1CDA */
    return 0;
}

int rt_td720_cross_host(RtTd720 *b, uint8_t byte, uint8_t out[RT_TD720_REPORT_MAX])
{
    if ((b == NULL) || (out == NULL) || !b->cross_active)
    {
        return 0;
    }
    const bool escaped = (b->cross_last_byte == 0x1Bu);

    b->cross_last_byte = byte;
    if (byte == 0x0Du)
    {
        cross_end(b); /* nothing is sent */
        return 0;
    }
    if (escaped && (byte == 0x05u))
    {
        cross_end(b);
        return put_place(b, b->cross_x, b->cross_y, out); /* 1D13 */
    }
    if (escaped && (byte == 0x0Cu))
    {
        cross_end(b);
        rt_td720_clear(b);
        return put_end(b, out); /* 1D02 */
    }
    return 0;
}

bool rt_td720_dot_at(RtRect area, int px, int py, int *dot_x, int *dot_y)
{
    if ((dot_x == NULL) || (dot_y == NULL) || (area.w <= 0) || (area.h <= 0) || (px < area.x) ||
        (py < area.y) || (px >= (area.x + area.w)) || (py >= (area.y + area.h)))
    {
        return false;
    }
    /* the dot under the pixel's middle, as rt_td720_paint picks it */
    const int x = px - area.x;
    const int y = py - area.y;

    *dot_x = (((2 * x) + 1) * RT_TD720_WIDTH) / (2 * area.w);
    *dot_y = (RT_TD720_HEIGHT - 1) - ((((2 * y) + 1) * RT_TD720_HEIGHT) / (2 * area.h));
    return true;
}

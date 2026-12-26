/*
 * tek4014.c - a plain Tektronix 4014 as xterm has it in its Tektronix mode (rt_tek.h): one
 * storage-tube picture that keeps vectors and alpha text until PAGE (ESC FF).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Sources: RetroTerm's decisions of 10 December 2026 (one 4014 screen, text in the picture in
 * four sizes, erase only on PAGE, GS BEL draws, ESC ENQ answers the status byte and the position, GIN reports
 * X first; docs/c/tektronix.md), the 4110/4120 reference 070-5141-01 (4010 status report p.7-338,
 * GIN p.7-335, BEL p.7-13), the C# Tek4014Emulator (character sizes 74x35, 81x38, 121x58,
 * 133x64; margin 2 at the middle after a line feed on the last row) and vttest 2.7 tek4014.c,
 * which is the test (Ronny, 10 December 2026). What is not from a source is marked.
 */
#include "retroterm/rt_tek.h"

#include <string.h>

#include "draw_internal.h"
#include "font_internal.h"

/* Columns and lines of the four sizes (C# Tek4014Emulator.SelectCharacterSize). */
static const int k_cols[4] = {74, 81, 121, 133};
static const int k_lines[4] = {35, 38, 58, 64};

static int cell_w(const RtTek4014 *p)
{
    return RT_TEK4014_WIDTH / k_cols[p->size];
}

static int cell_h(const RtTek4014 *p)
{
    return RT_TEK4014_HEIGHT / k_lines[p->size];
}

/* Home: the left of the top line. */
static void home(RtTek4014 *p)
{
    p->margin = 0;
    p->alpha_x = 0;
    p->alpha_y = RT_TEK4014_HEIGHT - cell_h(p);
}

void rt_tek4014_reset(RtTek4014 *p)
{
    if (p == NULL)
    {
        return;
    }
    memset(p, 0, sizeof *p);
    p->decoder.bell_draws = true; /* GS BEL xy draws on a 4014 (070-5141-01 p.7-13) */
    rt_tek_reset(&p->decoder);
    home(p);
}

static void put_dot(RtTek4014 *p, int x, int y)
{
    if ((x >= 0) && (x < RT_TEK4014_WIDTH) && (y >= 0) && (y < RT_TEK4014_HEIGHT))
    {
        p->dots[y][x / 8] = (uint8_t)(p->dots[y][x / 8] | (0x80u >> (unsigned)(x % 8)));
    }
}

/* The line styles ESC ` a b c d (4014 user manual, Table F-4), 16 dots each, highest bit first.
   The manual names them and prints no lengths: these are the C# RetroTerm's own choice
   (LinePattern.cs, LinePatternMask), so that both programs draw the same dashes. */
#define PATTERN_BITS 16u
static const uint16_t k_patterns[5] = {0xFFFFu, 0xAAAAu, 0xF080u, 0xCCCCu, 0xF0F0u};

/* A line in the selected style, Bresenham. Every vector starts at the beginning of the longest
   dash of its pattern (manual Appendix F, "Written Vectors"), so the pattern does not run on
   from one vector to the next, as it does in the C#. */
static void line(RtTek4014 *p, int x0, int y0, int x1, int y1)
{
    const unsigned pattern = k_patterns[p->pattern];
    unsigned step = 0u;

    const int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    const int dy = (y1 > y0) ? (y0 - y1) : (y1 - y0); /* negative */
    const int sx = (x0 < x1) ? 1 : -1;
    const int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;

    for (;;)
    {
        if ((pattern & (0x8000u >> (step % PATTERN_BITS))) != 0u)
        {
            put_dot(p, x0, y0);
        }
        step++;
        if ((x0 == x1) && (y0 == y1))
        {
            break;
        }
        const int e2 = 2 * err;

        if (e2 >= dy)
        {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx)
        {
            err += dx;
            y0 += sy;
        }
    }
}

/* A finished point from the decoder: a move, a plotted point or a vector; the alpha cursor
   follows the beam (text after US starts at the last point; C# corpus test). */
static void point(void *context, const RtTekDecoder *d, int x, int y)
{
    RtTek4014 *const p = context;

    if (d->mode == RT_TEK_POINT)
    {
        put_dot(p, x, y);
    }
    else if (!d->next_starts_figure)
    {
        line(p, p->last_x, p->last_y, x, y);
        p->drew = true;
    }
    p->last_x = x;
    p->last_y = y;
    p->alpha_x = x;
    p->alpha_y = y;
}

/* One character of the VT100 ROM font (8 x 10) stretched over the cell, bottom at alpha_y. The
   4014's own character shapes are not built. */
static void draw_char(RtTek4014 *p, uint8_t code)
{
    const int w = cell_w(p);
    const int h = cell_h(p);

    for (int py = 0; py < h; py++)
    {
        const uint8_t row = g_rt_font_vt100[code][((h - 1 - py) * RT_VT_HEIGHT) / h];

        for (int px = 0; px < w; px++)
        {
            if ((row & (0x80u >> (unsigned)((px * RT_FONT_WIDTH) / w))) != 0u)
            {
                put_dot(p, p->alpha_x + px, p->alpha_y + py);
            }
        }
    }
}

/* A line feed: one line down; past the bottom, back to the top at the other margin (C#
   Tek4014Emulator.HandleLineFeed: the manual's margin 2 at the middle of the row). */
static void line_feed(RtTek4014 *p)
{
    p->alpha_y -= cell_h(p);
    if (p->alpha_y < 0)
    {
        p->margin = (p->margin == 0) ? (RT_TEK4014_WIDTH / 2) : 0;
        p->alpha_y = RT_TEK4014_HEIGHT - cell_h(p);
        p->alpha_x = p->margin;
    }
}

/* Alpha mode: text and its control codes. */
static RtTek4014Action alpha(RtTek4014 *p, uint8_t byte)
{
    switch (byte)
    {
    case 0x07:
        return RT_TEK4014_BELL;
    case 0x08:
        /* BS at the left margin goes to the last place on the right (as vttest expects of xterm:
           its screen size comes from home, BS, ESC ENQ; unverified on a 4014) */
        p->alpha_x -= cell_w(p);
        if (p->alpha_x < p->margin)
        {
            p->alpha_x = RT_TEK4014_WIDTH - cell_w(p);
        }
        return RT_TEK4014_NONE;
    case 0x09:
        p->alpha_x += cell_w(p);
        return RT_TEK4014_NONE;
    case 0x0A:
        line_feed(p);
        return RT_TEK4014_NONE;
    default:
        break;
    }
    if ((byte >= 0x20u) && (byte <= 0x7Eu))
    {
        if ((p->alpha_x + cell_w(p)) > RT_TEK4014_WIDTH)
        {
            p->alpha_x = p->margin; /* the end of the row: on at the next line */
            line_feed(p);
        }
        draw_char(p, byte);
        p->alpha_x += cell_w(p);
    }
    return RT_TEK4014_NONE;
}

/* The 4010 status report: status byte, then the beam X first (070-5141-01 p.7-338). No end mark,
   as xterm.
   The status byte, 4014 user manual "Status Byte Definition" (REV. C, January 1977), bits
   numbered 1 (lowest) to 8: bit 8 strap (0 here), bit 7 always 0, bit 6 always 1, bit 5 hard
   copy unit (0 = ready; none here), bit 4 vector (1 in graph mode), bit 3 graph mode (0 = graph
   mode), bit 2 margin 2, bit 1 auxiliary unit (0 = connected; none here). So 35h in alpha, 37h at
   margin 2, 39h in graph mode. The TD720 board ROM (routine 07BA) sends 35h in text mode too.
   Before 22 December 2026 this was 68h, an example from an analysis of the ND test program
   graphic-term-b00 with its bits counted from 0; that program only stores the byte (Ronny's
   decision, 22 December 2026). */
static uint8_t status_byte(const RtTek4014 *p)
{
    const bool graph = (p->decoder.mode != RT_TEK_ALPHA);
    uint8_t b = 0x20u | 0x10u | 0x01u; /* bit 6, no hard copy unit, no auxiliary unit */

    b |= graph ? 0x08u : 0x04u;         /* vector bit, or "not graph mode" */
    b |= (p->margin != 0) ? 0x02u : 0u; /* margin 2 */
    return b;
}

static void status(const RtTek4014 *p, uint8_t reply[5])
{
    const int x = (p->decoder.mode == RT_TEK_ALPHA) ? p->alpha_x : p->last_x;
    const int y = (p->decoder.mode == RT_TEK_ALPHA) ? p->alpha_y : p->last_y;

    reply[0] = status_byte(p);
    reply[1] = (uint8_t)(0x20u | (((unsigned)x >> 5u) & 0x1Fu));
    reply[2] = (uint8_t)(0x20u | ((unsigned)x & 0x1Fu));
    reply[3] = (uint8_t)(0x20u | (((unsigned)y >> 5u) & 0x1Fu));
    reply[4] = (uint8_t)(0x20u | ((unsigned)y & 0x1Fu));
}

static RtTek4014Action escape(RtTek4014 *p, uint8_t byte, uint8_t reply[5])
{
    p->esc = 0;
    switch (byte)
    {
    case 0x03:
        return RT_TEK4014_LEAVE; /* xterm: back to the VT window */
    case 0x05:
        p->bypass = true; /* the report's echo is not drawn (Table 2-1, ENQ) */
        status(p, reply);
        return RT_TEK4014_REPLY;
    case 0x0C:
        memset(p->dots, 0, sizeof p->dots); /* PAGE: text and graphics together */
        p->decoder.mode = RT_TEK_ALPHA;
        rt_tek_begin_figure(&p->decoder);
        home(p);
        p->bypass = false; /* Table 2-1, FF */
        return RT_TEK4014_NONE;
    case 0x17:
        p->bypass = false; /* make copy: no hard copy unit here; "also clears Bypass" (ETB) */
        return RT_TEK4014_NONE;
    case 0x18:
        p->bypass = true; /* Table 2-1, CAN */
        return RT_TEK4014_NONE;
    case 0x1A:
        /* "sets GIN Mode and starts the crosshair cursor. Clears Graph Mode and activates
           Bypass Condition" (Table 2-1, SUB) */
        p->gin = true;
        p->bypass = true;
        p->decoder.mode = RT_TEK_ALPHA;
        rt_tek_begin_figure(&p->decoder);
        return RT_TEK4014_NONE;
    default:
        break;
    }
    if ((byte >= '8') && (byte <= ';'))
    {
        p->size = byte - '8';
    }
    else if ((byte >= '`') && (byte <= 'd'))
    {
        p->pattern = byte - '`'; /* a line style, not a reset (EK-VT3XX-GP-002 p.215) */
    }
    else if ((byte >= 'e') && (byte <= 'g'))
    {
        p->pattern = 0; /* solid again (the same page; the 4014 manual has no e, f, g) */
    }
    return RT_TEK4014_NONE;
}

/* CR in any mode: back to alpha and to the margin, and the cross-hair goes (4014 user manual,
   control characters: "resets Terminal from Graph to Alpha Mode; cancels crosshair cursor").
   After a vector the margin is margin 1 ("Program Commands" of the same manual). xterm leaves
   its plot mode on CR too (Tekproc.c, CASE_CR). */
static void carriage_return(RtTek4014 *p)
{
    if ((p->decoder.mode != RT_TEK_ALPHA) && p->drew)
    {
        p->margin = 0;
    }
    p->decoder.mode = RT_TEK_ALPHA;
    rt_tek_begin_figure(&p->decoder);
    p->drew = false;
    p->gin = false;
    p->alpha_x = p->margin;
}

RtTek4014Action rt_tek4014_feed(RtTek4014 *p, uint8_t byte, uint8_t reply[5])
{
    if ((p == NULL) || (reply == NULL))
    {
        return RT_TEK4014_NONE;
    }
    byte &= 0x7Fu;
    if (p->esc != 0)
    {
        return escape(p, byte, reply);
    }
    if (byte == 0x1Bu)
    {
        p->esc = 1;
        return RT_TEK4014_NONE;
    }
    if ((byte == 0x07u) || (byte == 0x0Au) || (byte == 0x0Du) || (byte == 0x1Fu))
    {
        p->bypass = false; /* BEL, LF, CR and US clear it (Table 2-1) */
    }
    if (byte == 0x0Du)
    {
        carriage_return(p);
        return RT_TEK4014_NONE;
    }
    if (p->bypass && (byte >= 0x20u) && (byte <= 0x7Eu))
    {
        /* What the 4014 drops in bypass is not spelled out beyond "inhibit Terminal response to
           echoed data" (Table 2-1); the echo is characters, so they go, in any mode, and the
           control codes still work, or nothing could clear it. */
        return RT_TEK4014_NONE;
    }
    if (p->decoder.mode == RT_TEK_ALPHA)
    {
        p->drew = false; /* counted from the byte that leaves alpha mode */
    }
    if (rt_tek_feed(&p->decoder, byte, point, p))
    {
        return RT_TEK4014_NONE;
    }
    if (p->decoder.mode == RT_TEK_ALPHA)
    {
        return alpha(p, byte);
    }
    return (byte == 0x07u) ? RT_TEK4014_BELL : RT_TEK4014_NONE;
}

int rt_tek4014_gin(RtTek4014 *p, uint8_t lead, int x, int y, uint8_t report[5])
{
    if ((p == NULL) || (report == NULL) || !p->gin)
    {
        return 0;
    }
    x = (x < 0) ? 0 : ((x > 1023) ? 1023 : x);
    y = (y < 0) ? 0 : ((y > 1023) ? 1023 : y);
    report[0] = lead;
    report[1] = (uint8_t)(0x20u | (((unsigned)x >> 5u) & 0x1Fu));
    report[2] = (uint8_t)(0x20u | ((unsigned)x & 0x1Fu));
    report[3] = (uint8_t)(0x20u | (((unsigned)y >> 5u) & 0x1Fu));
    report[4] = (uint8_t)(0x20u | ((unsigned)y & 0x1Fu));
    p->gin = false; /* vttest arms it again for every pick */
    return 5;
}

#define ROW_WORDS (RT_TEK4014_ROW_BYTES / 4)

/* The source rows first to last ORed into one row, bit 31 of word 0 the leftmost dot. Returns
   false when nothing in them is lit. */
static bool merge_rows(const RtTek4014 *p, int first, int last, uint32_t row[ROW_WORDS])
{
    uint32_t sum[ROW_WORDS] = {0u};
    uint32_t any = 0u;

    for (int y = first; y <= last; y++)
    {
        for (int i = 0; i < ROW_WORDS; i++)
        {
            uint32_t word = 0u;

            memcpy(&word, &p->dots[y][i * 4], sizeof word);
            sum[i] |= word;
            any |= word;
        }
    }
    if (any == 0u)
    {
        return false;
    }
    for (int i = 0; i < ROW_WORDS; i++)
    {
        uint8_t b[4];

        memcpy(b, &sum[i], sizeof b);
        row[i] = ((uint32_t)b[0] << 24u) | ((uint32_t)b[1] << 16u) | ((uint32_t)b[2] << 8u) | b[3];
    }
    return true;
}

/* The first dot from x on that is lit (flip 0) or dark (flip all ones); RT_TEK4014_WIDTH when
   there is none. */
static int next_dot(const uint32_t row[ROW_WORDS], int x, uint32_t flip)
{
    if (x >= RT_TEK4014_WIDTH)
    {
        return RT_TEK4014_WIDTH;
    }
    int i = x / 32;
    uint32_t word = (row[i] ^ flip) & (0xFFFFFFFFu >> (unsigned)(x % 32));

    while (word == 0u)
    {
        i++;
        if (i == ROW_WORDS)
        {
            return RT_TEK4014_WIDTH;
        }
        word = row[i] ^ flip;
    }
    return (i * 32) + __builtin_clz(word);
}

/* n * width / RT_TEK4014_WIDTH, rounded up. */
static int scaled_up(int n, int width)
{
    return ((n * width) + RT_TEK4014_WIDTH - 1) / RT_TEK4014_WIDTH;
}

/* The next run of lit pixels in a row of width pixels, from dot *dot on; *dot moves past it.
   Pixel px shows the dots from px * W / width up to, not with, (px + 1) * W / width, and at
   least one. So the dots from a to b light the pixels from the first whose dots end after a to
   the last whose dots start at or before b. Runs that touch or share a pixel come as one. */
static bool next_run(const uint32_t row[ROW_WORDS], int width, int *dot, int *first, int *last)
{
    int from = next_dot(row, *dot, 0u);

    if (from == RT_TEK4014_WIDTH)
    {
        return false;
    }
    const int by_end = scaled_up(from + 1, width) - 1;
    const int by_start = scaled_up(from, width);

    *first = (by_end < by_start) ? by_end : by_start;
    for (;;)
    {
        const int to = next_dot(row, from, 0xFFFFFFFFu); /* the first dark dot after the run */

        *last = scaled_up(to, width) - 1;
        from = next_dot(row, to, 0u);
        *dot = from;
        if ((from == RT_TEK4014_WIDTH) || ((scaled_up(from + 1, width) - 1) > (*last + 1)))
        {
            return true;
        }
    }
}

#define BITS_MAX 512 /* bytes of a row of pixels put together in bits: 4096 pixels */

/* A byte of 8 dots as pixels, for widths where every 8 dots give the same whole number of
   pixels, 1 to 8 (640 is 5, the RP2350pc's width). */
typedef struct
{
    int pixels;         /* for 8 dots; 0: this width has no table */
    uint8_t bits[256];  /* the pixels of each byte, in its low bits */
} DotTable;

static void make_table(DotTable *table, const RtSurface *surface, int width)
{
    table->pixels = 0;
    if ((surface->format != RT_PIXEL_MONO1) || ((width % RT_TEK4014_ROW_BYTES) != 0) ||
        (width > RT_TEK4014_WIDTH))
    {
        return;
    }
    table->pixels = width / RT_TEK4014_ROW_BYTES;
    for (unsigned dots = 0u; dots < 256u; dots++)
    {
        unsigned out = 0u;

        for (int px = 0; px < table->pixels; px++)
        {
            /* dots a up to, not with, b: the rule of next_run; b never passes the byte */
            const unsigned a = (unsigned)((px * 8) / table->pixels);
            const unsigned b = (unsigned)(((px + 1) * 8) / table->pixels);
            const unsigned under = (0xFFu >> a) & ~(0xFFu >> b);

            out = (out << 1u) | (((dots & under) != 0u) ? 1u : 0u);
        }
        table->bits[dots] = (uint8_t)out;
    }
}

/* A row through the table: 32 dots at a time, dark ones at once. */
static void bits_by_table(const uint32_t row[ROW_WORDS], const DotTable *table,
                          uint8_t bits[BITS_MAX])
{
    const unsigned n = (unsigned)table->pixels;
    uint32_t held = 0u; /* pixels not written yet, the newest in the low bits */
    unsigned count = 0u;
    size_t at = 0u;

    for (int i = 0; i < ROW_WORDS; i++)
    {
        const uint32_t word = row[i];
        const uint32_t pixels =
            (word == 0u) ? 0u
                         : (((uint32_t)table->bits[word >> 24u] << (3u * n)) |
                            ((uint32_t)table->bits[(word >> 16u) & 0xFFu] << (2u * n)) |
                            ((uint32_t)table->bits[(word >> 8u) & 0xFFu] << n) |
                            table->bits[word & 0xFFu]);

        /* 4 n pixels, two halves: held never has more than 7 + 16 bits */
        held = (held << (2u * n)) | (pixels >> (2u * n));
        count += 2u * n;
        while (count >= 8u)
        {
            count -= 8u;
            bits[at++] = (uint8_t)(held >> count);
        }
        held = (held << (2u * n)) | (pixels & ((1u << (2u * n)) - 1u));
        count += 2u * n;
        while (count >= 8u)
        {
            count -= 8u;
            bits[at++] = (uint8_t)(held >> count);
        }
    }
}

/* A row run by run, for any width. */
static void bits_by_runs(const uint32_t row[ROW_WORDS], int width, uint8_t bits[BITS_MAX])
{
    int dot = 0;
    int first = 0;
    int last = -1;

    memset(bits, 0, ((size_t)width + 7u) / 8u);
    while (next_run(row, width, &dot, &first, &last))
    {
        const int a = first / 8;
        const int b = last / 8;
        const uint8_t head = (uint8_t)(0xFFu >> (unsigned)(first % 8));
        const uint8_t tail = (uint8_t)(0xFF00u >> (unsigned)((last % 8) + 1));

        if (a == b)
        {
            bits[a] |= (uint8_t)(head & tail);
            continue;
        }
        bits[a] |= head;
        memset(&bits[a + 1], 0xFF, (size_t)(b - a - 1));
        bits[b] |= tail;
    }
}

/* One row of pixels. On a 1-bit surface the row is put together as bits and written whole;
   otherwise its runs are filled. */
static void paint_row(const uint32_t row[ROW_WORDS], const DotTable *table,
                      const RtSurface *surface, RtRect line, RtRect clip, uint32_t ink,
                      uint32_t ground)
{
    int dot = 0;
    int first = 0;
    int last = -1;

    if ((surface->format == RT_PIXEL_MONO1) && (line.w <= (BITS_MAX * 8)))
    {
        uint8_t bits[BITS_MAX];

        if (table->pixels > 0)
        {
            bits_by_table(row, table, bits);
        }
        else
        {
            bits_by_runs(row, line.w, bits);
        }
        if (rt_draw_mono_row(surface, line, bits, clip, ink, ground))
        {
            return;
        }
    }
    int px = 0; /* drawn up to here */

    while (next_run(row, line.w, &dot, &first, &last))
    {
        if (first > px)
        {
            rt_draw_fill(surface, (RtRect){line.x + px, line.y, first - px, 1}, clip, ground);
        }
        rt_draw_fill(surface, (RtRect){line.x + first, line.y, last - first + 1, 1}, clip, ink);
        px = last + 1;
    }
    if (px < line.w)
    {
        rt_draw_fill(surface, (RtRect){line.x + px, line.y, line.w - px, 1}, clip, ground);
    }
}

void rt_tek4014_paint(const RtTek4014 *p, const RtSurface *surface, RtRect area, uint32_t ink,
                      uint32_t ground)
{
    if ((p == NULL) || (surface == NULL) || (area.w <= 0) || (area.h <= 0))
    {
        return;
    }
    const RtRect clip = {0, 0, surface->width, surface->height};
    uint32_t row[ROW_WORDS];
    DotTable table;
    int merged_first = -1;
    int merged_last = -1;
    bool any = false;

    make_table(&table, surface, area.w);
    /* A pixel shows the dots under it: when the picture is made smaller, a pixel is lit when
       any dot it covers is lit, so no line or text dot is lost (Ronny, 10 December 2026: the
       grid lost most of its lines); when it is made larger, the dot under the pixel's middle.
       The rows a pixel row covers are first put together in RAM: testing each dot by itself took
       189 ms for 640 x 350 on the RP2350pc, whose picture is in PSRAM (14 December 2026). */
    for (int py = 0; py < area.h; py++)
    {
        const int top = (RT_TEK4014_HEIGHT - 1) - ((py * RT_TEK4014_HEIGHT) / area.h);
        const int bottom_end =
            (RT_TEK4014_HEIGHT - 1) - ((((py + 1) * RT_TEK4014_HEIGHT) / area.h) - 1);
        const int first = (bottom_end < top) ? bottom_end : top;
        const RtRect line = {area.x, area.y + py, area.w, 1};

        if ((first != merged_first) || (top != merged_last)) /* made larger: the same dots again */
        {
            any = merge_rows(p, first, top, row);
            merged_first = first;
            merged_last = top;
        }
        if (any)
        {
            paint_row(row, &table, surface, line, clip, ink, ground);
        }
        else
        {
            rt_draw_fill(surface, line, clip, ground);
        }
    }
}

bool rt_tek4014_unit_at(RtRect area, int px, int py, int *x, int *y)
{
    if ((x == NULL) || (y == NULL) || (area.w <= 0) || (area.h <= 0) || (px < area.x) ||
        (py < area.y) || (px >= (area.x + area.w)) || (py >= (area.y + area.h)))
    {
        return false;
    }
    *x = (((2 * (px - area.x)) + 1) * RT_TEK4014_WIDTH) / (2 * area.w);
    *y = (RT_TEK4014_HEIGHT - 1) - ((((2 * (py - area.y)) + 1) * RT_TEK4014_HEIGHT) / (2 * area.h));
    return true;
}

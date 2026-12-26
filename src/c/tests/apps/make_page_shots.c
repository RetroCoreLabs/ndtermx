/*
 * make_page_shots.c - write two screenshots of the character pages test for check_pages: one as
 * the library draws it (must be right) and one with one dot changed (must be wrong). The
 * picture is 720 x 400 with the terminal where the RP2350pc board puts it, in the BMP form of
 * its screenshots (src/c/ndtermx-rp2350pc/screenshot.c).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 *   make_page_shots GOOD.BMP BAD.BMP
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "page_test.h"
#include "retroterm/rt_render.h"
#include "retroterm/rt_screen.h"

#define WIDTH  720
#define HEIGHT 400
#define STRIDE (WIDTH / 8)

static uint8_t s_picture[HEIGHT][STRIDE];
static RtScreen s_screen;

static void put16(uint8_t *b, unsigned v)
{
    b[0] = (uint8_t)(v & 0xFFu);
    b[1] = (uint8_t)((v >> 8u) & 0xFFu);
}

static void put32(uint8_t *b, unsigned long v)
{
    put16(b, (unsigned)(v & 0xFFFFu));
    put16(&b[2], (unsigned)(v >> 16u));
}

/* A 1-bit BMP, bottom row first, colour 0 black and colour 1 green. */
static int write_bmp(const char *path)
{
    uint8_t head[62] = {'B', 'M'};
    FILE *f = fopen(path, "wb");
    bool ok = (f != NULL);

    put32(&head[2], 62ul + ((unsigned long)STRIDE * HEIGHT));
    put32(&head[10], 62ul);
    put32(&head[14], 40ul);
    put32(&head[18], WIDTH);
    put32(&head[22], HEIGHT);
    put16(&head[26], 1u);
    put16(&head[28], 1u);
    put32(&head[34], (unsigned long)STRIDE * HEIGHT);
    put32(&head[46], 2ul);
    head[59] = 0xFFu; /* colour 1: blue 66h, green FFh, red 33h */
    head[58] = 0x66u;
    head[60] = 0x33u;
    ok = ok && (fwrite(head, 1u, sizeof head, f) == sizeof head);
    for (int y = HEIGHT - 1; ok && (y >= 0); y--)
    {
        ok = fwrite(s_picture[y], 1u, STRIDE, f) == STRIDE; /* 90 bytes: a multiple of 4 is 92 */
        ok = ok && (fwrite("\0\0", 1u, 2u, f) == 2u);
    }
    if (f != NULL)
    {
        ok = (fclose(f) == 0) && ok;
    }
    return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    const RtCallbacks none = {0};
    RtTerm *const term = rt_term_create(RT_MODEL_TDV2200, NULL, &none);
    const RtLook look = rt_render_look(RT_MODEL_TDV2200);
    RtPainter painter;

    if ((argc != 3) || (term == NULL))
    {
        fprintf(stderr, "usage: make_page_shots GOOD.BMP BAD.BMP\n");
        return 2;
    }
    page_test_draw(term);
    memset(&s_screen, 0, sizeof s_screen);
    memset(&painter, 0, sizeof painter);
    (void)rt_term_copy(term, &s_screen);
    /* where the board puts the 640 x 350 terminal in 720 x 400 (make_surface) */
    const RtSurface surface = {&s_picture[25][40 / 8], 640, 350, STRIDE, RT_PIXEL_MONO1};

    (void)rt_render_paint(&painter, &s_screen, &look, &surface, NULL);
    rt_term_destroy(term);
    if (write_bmp(argv[1]) != 0)
    {
        return 1;
    }
    s_picture[25 + (3 * 14) + 5][(40 / 8) + 10] ^= 0x10u; /* one dot of ESC D 28h */
    return write_bmp(argv[2]);
}

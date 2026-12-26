/*
 * check_pages.c - check a screenshot of the character pages test (shared/ui/page_test.h)
 * against the TDV 2200's character ROM, dot by dot.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 *   check_pages SHOT.BMP [LEFT TOP]
 *
 * SHOT.BMP is a 1-bit BMP as the RP2350pc board writes it (src/c/ndtermx-rp2350pc/screenshot.c: the
 * bottom row first, rows padded to 4 bytes, colour 1 lit). LEFT and TOP are where the 640 x 350
 * terminal starts in it, in pixels; left out, they are worked out as the board places it
 * (make_surface in src/c/ndtermx-rp2350pc/main.c: in the middle, the left edge on a whole byte).
 * Each of the 768 test cells (8 x 14 dots) is compared with its ROM picture in g_rt_font_tdv2200,
 * which src/c/tools/gen-tdv-font.py --verify has checked against the ROM. The terminal library is
 * not used, so the whole way from bytes to the screen is what is checked.
 *
 * Ends with 0 when every cell is right, 1 when one is wrong, 2 on a file it can not read.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../shared/terminal/font_internal.h"
#include "page_test.h"

#define TERM_WIDTH  640 /* 80 cells of 8 dots */
#define TERM_HEIGHT 350 /* 25 rows of 14 dots */
#define CELL_W      8
#define CELL_H      RT_TDV_HEIGHT
#define SHOWN_MAX   12 /* wrong cells told by name */

typedef struct
{
    int width;
    int height;
    size_t stride;
    uint8_t *rows; /* top row first, bit 7 the leftmost dot, 1 lit */
} Picture;

static uint32_t le32(const uint8_t *b)
{
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8u) | ((uint32_t)b[2] << 16u) |
           ((uint32_t)b[3] << 24u);
}

/* Brightness of colour n of the table, to know which bit value is lit. */
static unsigned brightness(const uint8_t *colours, unsigned n)
{
    const uint8_t *c = &colours[n * 4u]; /* blue, green, red, 0 */

    return (unsigned)c[0] + (unsigned)c[1] + (unsigned)c[2];
}

/* A 1-bit BMP, turned top row first and so that 1 is the brighter colour. */
static int read_bmp(const char *path, Picture *out)
{
    FILE *f = fopen(path, "rb");
    uint8_t *file = NULL;
    long size = 0;

    if ((f == NULL) || (fseek(f, 0, SEEK_END) != 0) || ((size = ftell(f)) < 62) ||
        (fseek(f, 0, SEEK_SET) != 0) || ((file = malloc((size_t)size)) == NULL) ||
        (fread(file, 1u, (size_t)size, f) != (size_t)size))
    {
        if (f != NULL)
        {
            (void)fclose(f); /* read only */
        }
        free(file);
        return -1;
    }
    (void)fclose(f); /* read only */
    const uint32_t offset = le32(&file[10]);
    const int width = (int)le32(&file[18]);
    const int height = (int)le32(&file[22]);
    const unsigned bits = (unsigned)file[28] | ((unsigned)file[29] << 8u);
    const size_t stride = ((((size_t)width + 7u) / 8u) + 3u) & ~(size_t)3u;

    if ((file[0] != 'B') || (file[1] != 'M') || (bits != 1u) || (width <= 0) || (height <= 0) ||
        ((offset + (stride * (size_t)height)) > (size_t)size))
    {
        free(file);
        return -1;
    }
    const bool flip = brightness(&file[54], 1u) < brightness(&file[54], 0u);

    out->width = width;
    out->height = height;
    out->stride = stride;
    out->rows = malloc(stride * (size_t)height);
    if (out->rows == NULL)
    {
        free(file);
        return -1;
    }
    for (int y = 0; y < height; y++)
    {
        const uint8_t *from = &file[offset + ((size_t)(height - 1 - y) * stride)];

        for (size_t i = 0u; i < stride; i++)
        {
            out->rows[((size_t)y * stride) + i] = flip ? (uint8_t)~from[i] : from[i];
        }
    }
    free(file);
    return 0;
}

/* The 8 dots of a cell row at pixel x (any place, not only a whole byte). */
static uint8_t dots_at(const Picture *p, int x, int y)
{
    unsigned value = 0u;

    for (int i = 0; i < CELL_W; i++)
    {
        const int px = x + i;
        const bool lit = (px >= 0) && (px < p->width) && (y >= 0) && (y < p->height) &&
                         ((p->rows[((size_t)y * p->stride) + ((size_t)px / 8u)] &
                           (0x80u >> (unsigned)(px % 8))) != 0u);

        value = (value << 1u) | (lit ? 1u : 0u);
    }
    return (uint8_t)value;
}

int main(int argc, char **argv)
{
    Picture p;
    int wrong = 0;

    if ((argc != 2) && (argc != 4))
    {
        fprintf(stderr, "usage: check_pages SHOT.BMP [LEFT TOP]\n");
        return 2;
    }
    if (read_bmp(argv[1], &p) != 0)
    {
        fprintf(stderr, "check_pages: %s is not a 1-bit BMP that can be read\n", argv[1]);
        return 2;
    }
    const int left = (argc == 4) ? atoi(argv[2]) : (((p.width - TERM_WIDTH) / 2) / 8) * 8;
    const int top = (argc == 4) ? atoi(argv[3]) : ((p.height - TERM_HEIGHT) / 2);

    for (int row = 0; row < PAGE_TEST_ROWS; row++)
    {
        for (int col = PAGE_TEST_LEFT; col < (PAGE_TEST_LEFT + PAGE_TEST_CODES); col++)
        {
            const int picture = page_test_picture(row, col);
            bool same = true;

            for (int r = 0; r < CELL_H; r++)
            {
                same = same && (dots_at(&p, left + (col * CELL_W), top + (row * CELL_H) + r) ==
                                g_rt_font_tdv2200[picture][r]);
            }
            if (!same)
            {
                if (wrong < SHOWN_MAX)
                {
                    printf("wrong: ESC %c %02Xh (ROM picture %03Xh) at row %d, column %d\n",
                           'A' + row, 0x20 + (col - PAGE_TEST_LEFT), picture, row, col);
                }
                wrong++;
            }
        }
    }
    free(p.rows);
    printf("%s: %d of %d pictures right (terminal at %d,%d)\n", argv[1],
           (PAGE_TEST_ROWS * PAGE_TEST_CODES) - wrong, PAGE_TEST_ROWS * PAGE_TEST_CODES, left, top);
    return (wrong == 0) ? 0 : 1;
}

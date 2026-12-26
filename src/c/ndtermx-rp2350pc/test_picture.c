/*
 * test_picture.c - the test pictures of test_picture.h.
 *
 * Characters are the TDV 2200 ROM glyphs (rt_render_tdv_glyph): 8 dots across, so one glyph row
 * is one byte of the picture, and RT_RENDER_TDV_GLYPH_ROWS lines down.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "test_picture.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "retroterm/rt_render.h"

#define GRID_STEP  40 /* divides 640, 720, 480 and 400, so the lines land on every edge */
#define TEXT_ROWS  25
#define TEXT_COLS  80
#define FIRST_CHAR 0x20u /* the printable ASCII range of the character set rows */
#define CHAR_COUNT 95u

/* A box one dot wide on the outermost rows and columns. */
static void draw_frame(uint8_t *picture, size_t stride, int height)
{
    memset(picture, 0xFF, stride);
    memset(&picture[(size_t)(height - 1) * stride], 0xFF, stride);
    for (int y = 0; y < height; y++)
    {
        uint8_t *const row = &picture[(size_t)y * stride];

        row[0] |= 0x80u;           /* leftmost dot */
        row[stride - 1u] |= 0x01u; /* rightmost dot */
    }
}

/* Lines every GRID_STEP dots across and down, and on the last row and column. */
static void draw_grid(uint8_t *picture, size_t stride, int width, int height)
{
    for (int y = 0; y < height; y++)
    {
        uint8_t *const row = &picture[(size_t)y * stride];

        if (((y % GRID_STEP) == 0) || (y == (height - 1)))
        {
            memset(row, 0xFF, stride);
            continue;
        }
        for (int x = 0; x < width; x += GRID_STEP)
        {
            row[(size_t)x / 8u] |= (uint8_t)(0x80u >> ((unsigned)x % 8u));
        }
        row[stride - 1u] |= 0x01u;
    }
}

/* One character at a byte column and a pixel row; a character the ROM has not stays blank. */
static void put_char(uint8_t *picture, size_t stride, size_t col, int top, uint8_t c)
{
    const uint8_t *const glyph = rt_render_tdv_glyph(c);

    for (int r = 0; r < RT_RENDER_TDV_GLYPH_ROWS; r++)
    {
        picture[((size_t)(top + r) * stride) + col] = (glyph != NULL) ? glyph[r] : 0u;
    }
}

/* The frame, and inside it a first row naming the size, then the character set over and over. */
static void draw_frame_text(uint8_t *picture, size_t stride, int width, int height)
{
    const size_t across = stride; /* character cells across the whole screen */
    const size_t cols = (across >= (TEXT_COLS + 2u)) ? TEXT_COLS : (across - 2u);
    const int text_height = TEXT_ROWS * RT_RENDER_TDV_GLYPH_ROWS;
    const int top = (height - text_height) / 2;
    const size_t left = (across - cols) / 2u;
    char head[TEXT_COLS + 1u];

    draw_frame(picture, stride, height);
    if (top < 1)
    {
        return; /* no line to spare above the text: the frame only */
    }
    (void)snprintf(head, sizeof head, "%u x %d characters in %d x %d dots, frame on the edge",
                   (unsigned)cols, TEXT_ROWS, width, height); /* a cut line is still useful */
    for (size_t c = 0u; c < cols; c++)
    {
        const size_t n = strlen(head);

        put_char(picture, stride, left + c, top, (c < n) ? (uint8_t)head[c] : (uint8_t)' ');
    }
    for (int r = 1; r < TEXT_ROWS; r++)
    {
        for (size_t c = 0u; c < cols; c++)
        {
            const size_t n = (((size_t)(r - 1) * cols) + c) % CHAR_COUNT;

            put_char(picture, stride, left + c, top + (r * RT_RENDER_TDV_GLYPH_ROWS),
                     (uint8_t)(FIRST_CHAR + n));
        }
    }
}

void test_picture_draw(TestPicture which, uint8_t *picture, int width, int height)
{
    const size_t stride = (size_t)width / 8u;

    if ((picture == NULL) || (width < 16) || (height < 2))
    {
        return;
    }
    memset(picture, 0, stride * (size_t)height);
    switch (which)
    {
    case TEST_PICTURE_GRID:
        draw_grid(picture, stride, width, height);
        break;
    case TEST_PICTURE_FRAME_TEXT:
    default:
        draw_frame_text(picture, stride, width, height);
        break;
    }
}

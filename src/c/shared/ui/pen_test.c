/*
 * pen_test.c - the built-in light pen test of ndtermx and the RP2350pc board (pen_test.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The bytes are those of src/c/tools/td720-lightpen-test.py, which drew right in ndtermx on
 * 10 December 2026: US starts graphics, GS draws, ESC FF in graphics erases picture and text
 * (U61 02DB, U32 9754), ESC " 1 q selects the pen, ESC SUB waits for one hit (board 1EB1), CAN
 * ends graphics. A point is four bytes, high Y, low Y, high X, low X, in Tektronix units.
 */
#include "pen_test.h"

#include <stdio.h>
#include <string.h>

#define US  0x1Fu
#define GS  0x1Du
#define ESC 0x1Bu
#define CAN 0x18u
#define SUB 0x1Au
#define CR  0x0Du

/* Bytes for one drawing, collected before they go to the terminal. */
typedef struct
{
    uint8_t bytes[96];
    size_t length;
} Bytes;

static void put(Bytes *b, uint8_t byte)
{
    if (b->length < sizeof b->bytes)
    {
        b->bytes[b->length] = byte;
        b->length++;
    }
}

static void put_text(Bytes *b, const char *text)
{
    for (; *text != '\0'; text++)
    {
        put(b, (uint8_t)*text);
    }
}

static int clamp(int v, int high)
{
    return (v < 0) ? 0 : ((v > high) ? high : v);
}

/* A Tektronix point (10 bits a side). */
static void put_point(Bytes *b, int x, int y)
{
    x = clamp(x, 1023);
    y = clamp(y, 779);
    put(b, (uint8_t)(0x20 | (y >> 5)));
    put(b, (uint8_t)(0x60 | (y & 0x1F)));
    put(b, (uint8_t)(0x20 | (x >> 5)));
    put(b, (uint8_t)(0x40 | (x & 0x1F)));
}

/* GS, a move to the first point, a line to the second. */
static void put_line(Bytes *b, int x0, int y0, int x1, int y1)
{
    put(b, GS);
    put_point(b, x0, y0);
    put_point(b, x1, y1);
}

static void feed(RtTerm *term, const Bytes *b)
{
    rt_term_feed(term, b->bytes, b->length);
}

/* US, the pen selected, wait for a hit. */
static void arm(RtTerm *term)
{
    static const uint8_t k_arm[] = {US, ESC, '"', '1', 'q', ESC, SUB};

    rt_term_feed(term, k_arm, sizeof k_arm);
}

void pen_test_start(PenTest *test, RtTerm *term)
{
    Bytes b = {.length = 0u};

    if ((test == NULL) || (term == NULL))
    {
        return;
    }
    memset(test, 0, sizeof *test);
    test->on = true;
    put(&b, US);
    put(&b, ESC);
    put(&b, 0x0Cu); /* erase picture and text */
    put(&b, GS);    /* the frame */
    put_point(&b, 0, 0);
    put_point(&b, 1023, 0);
    put_point(&b, 1023, 779);
    put_point(&b, 0, 779);
    put_point(&b, 0, 0);
    put_line(&b, 462, 390, 562, 390); /* a cross in the middle */
    put_line(&b, 512, 340, 512, 440);
    put(&b, US);
    put_text(&b, "LIGHT PEN TEST: CLICK, ESC ENDS");
    feed(term, &b);
    arm(term);
}

void pen_test_stop(PenTest *test, RtTerm *term)
{
    static const uint8_t k_text[] = {CAN};

    if ((test == NULL) || !test->on)
    {
        return;
    }
    if ((term != NULL) && rt_term_light_pen_waiting(term))
    {
        (void)rt_term_light_pen(term, 0, 0); /* its report comes to pen_test_take: dropped */
    }
    test->on = false;
    if (term != NULL)
    {
        rt_term_feed(term, k_text, sizeof k_text);
    }
}

void pen_test_take(PenTest *test, const uint8_t *data, size_t length)
{
    if ((test == NULL) || (data == NULL))
    {
        return;
    }
    for (size_t i = 0u; i < length; i++)
    {
        if ((test->report_len == 0u) && (data[i] != 0x40u))
        {
            continue; /* not a report: a key typed during the test, say */
        }
        if (test->report_len < sizeof test->report)
        {
            test->report[test->report_len] = data[i];
            test->report_len++;
        }
        if (data[i] == CR)
        {
            test->report_ready = true;
        }
    }
}

void pen_test_poll(PenTest *test, RtTerm *term)
{
    char text[96];
    Bytes b = {.length = 0u};

    if ((test == NULL) || (term == NULL) || !test->on || !test->report_ready)
    {
        return;
    }
    const uint8_t *const r = test->report;
    const bool whole = test->report_len >= 5u;
    /* (v >> 5) + 20h, then (v & 1Fh) + 20h, X first (TDV2200Emulator.cs 879-925) */
    const int x = whole ? (((r[1] - 0x20) << 5) | (r[2] - 0x20)) : 0;
    const int y = whole ? (((r[3] - 0x20) << 5) | (r[4] - 0x20)) : 0;

    test->report_ready = false;
    test->report_len = 0u;
    if (whole)
    {
        put(&b, US); /* a cross at the reported place, and a line from the last hit */
        put_line(&b, x - 8, y, x + 8, y);
        put_line(&b, x, y - 8, x, y + 8);
        if (test->has_last)
        {
            put_line(&b, test->last_x, test->last_y, x, y);
        }
        put(&b, CAN); /* text again for the report line */
        feed(term, &b);
        test->has_last = true;
        test->last_x = x;
        test->last_y = y;
        test->hits++;
        (void)snprintf(text, sizeof text, "report: %02X %02X %02X %02X %02X  x %d y %d\r\n", r[0],
                       r[1], r[2], r[3], r[4], x, y);
        rt_term_feed(term, (const uint8_t *)text, strlen(text));
    }
    arm(term);
}

void pen_test_pointer(PenTest *test, int dot_x, int dot_y)
{
    if (test != NULL)
    {
        test->has_pointer = true;
        test->pointer_x = dot_x;
        test->pointer_y = dot_y;
    }
}

void pen_test_click(PenTest *test, int dot_x, int dot_y, int button)
{
    if (test != NULL)
    {
        test->has_click = true;
        test->click_x = dot_x;
        test->click_y = dot_y;
        test->click_button = button;
    }
}

void pen_test_status(const PenTest *test, char *text, size_t cap)
{
    char pointer[16] = "-";
    char click[24] = "-";
    char report[16] = "-";

    if ((test == NULL) || (text == NULL) || (cap == 0u))
    {
        return;
    }
    if (test->has_pointer)
    {
        (void)snprintf(pointer, sizeof pointer, "%d,%d", test->pointer_x, test->pointer_y);
    }
    if (test->has_click)
    {
        static const char *const k_buttons[] = {"?", "left", "middle", "right"};
        const int b = ((test->click_button >= PEN_TEST_LEFT) && (test->click_button <= PEN_TEST_RIGHT))
                          ? test->click_button
                          : 0;

        (void)snprintf(click, sizeof click, "%d,%d %s", test->click_x, test->click_y, k_buttons[b]);
    }
    if (test->has_last)
    {
        (void)snprintf(report, sizeof report, "%d,%d", test->last_x, test->last_y);
    }
    (void)snprintf(text, cap, " Pen | mouse %s | click %s | report %s | hits %u",
                   pointer, click, report, test->hits);
}

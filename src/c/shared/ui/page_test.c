/*
 * page_test.c - the built-in test of the TDV 2200's character pages (page_test.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "page_test.h"

#include <stdio.h>
#include <string.h>

void page_test_draw(RtTerm *term)
{
    /* CSI 66 h: Extended Control on (src/c/shared/terminal/tdv_modes.c), as ESC A to ESC L need it;
       FF would roll, so the screen is cleared with CSI 2 J and the cursor homed with CSI H. */
    static const char k_start[] = "\x1b[66h\x1b[2J\x1b[H";
    uint8_t row[2u + (3u * PAGE_TEST_CODES) + 2u];

    if ((term == NULL) || (rt_term_model(term) != RT_MODEL_TDV2200))
    {
        return;
    }
    rt_term_feed(term, (const uint8_t *)k_start, sizeof k_start - 1u);
    for (int page = 0; page < PAGE_TEST_ROWS; page++)
    {
        size_t used = 0u;

        row[used++] = (uint8_t)('A' + page); /* the label: the letter of the row */
        row[used++] = (uint8_t)' ';
        for (int code = 0; code < PAGE_TEST_CODES; code++)
        {
            row[used++] = 0x1Bu;
            row[used++] = (uint8_t)('A' + page);
            row[used++] = (uint8_t)(0x20 + code);
        }
        row[used++] = 0x0Du;
        row[used++] = 0x0Au;
        rt_term_feed(term, row, used);
    }
}

int page_test_picture(int row, int col)
{
    const int code = col - PAGE_TEST_LEFT;

    if ((row < 0) || (row >= PAGE_TEST_ROWS) || (code < 0) || (code >= PAGE_TEST_CODES))
    {
        return -1;
    }
    return (((row / 4) + 1) * 0x100) + code + (0x40 * (row % 4));
}

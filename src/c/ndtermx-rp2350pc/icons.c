/*
 * icons.c - the pictures of icons.h, as drawn in the design Ronny chose (9 December 2026),
 * 10 lines high, placed from line 2 of the 14-line cell.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "icons.h"

#define ICON_LINES 10
#define ICON_TOP   2

// clang-format off
static const uint8_t k_icons[5][ICON_LINES] = {
    /* keyboard */
    {0x00u, 0x00u, 0xFFu, 0xABu, 0xFFu, 0xD5u, 0xFFu, 0x81u, 0xFFu, 0x00u},
    /* stick */
    {0x3Cu, 0x24u, 0x3Cu, 0x7Eu, 0x42u, 0x42u, 0x42u, 0x42u, 0x7Eu, 0x00u},
    /* mouse */
    {0x18u, 0x24u, 0x5Au, 0x5Au, 0x7Eu, 0x42u, 0x42u, 0x42u, 0x3Cu, 0x00u},
    /* serial plug */
    {0x00u, 0xFFu, 0xABu, 0xD5u, 0x7Eu, 0x3Cu, 0x18u, 0x18u, 0x18u, 0x00u},
    /* microSD card: the cut corner at the top left, contacts, the body */
    {0x1Fu, 0x35u, 0x55u, 0x41u, 0x41u, 0x41u, 0x41u, 0x41u, 0x7Fu, 0x00u},
};
// clang-format on

uint8_t icon_row(uint32_t codepoint, int row)
{
    const int line = row - ICON_TOP;

    if ((codepoint < ICON_FIRST) || (codepoint > ICON_LAST) || (line < 0) || (line >= ICON_LINES))
    {
        return 0u;
    }
    return k_icons[codepoint - ICON_FIRST][line];
}

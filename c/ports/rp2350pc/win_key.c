/*
 * win_key.c - the left Windows key of a USB keyboard as a key of its own (win_key.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "win_key.h"

#define LEFT_WINDOWS  0x08u
#define BOTH_WINDOWS  0x88u

bool win_key_report(WinKey *key, uint8_t modifiers, const uint8_t *keys, size_t count)
{
    if ((key == NULL) || (keys == NULL))
    {
        return false;
    }
    const bool down = (modifiers & LEFT_WINDOWS) != 0u;
    const bool released = key->held && !down;

    if (down && !key->held)
    {
        key->alone = true;
        key->modifiers = 0u;
    }
    key->held = down;
    if (down)
    {
        key->modifiers |= (uint8_t)(modifiers & ~BOTH_WINDOWS);
    }
    for (size_t i = 0u; i < count; i++)
    {
        if (keys[i] != 0u)
        {
            key->alone = false;
        }
    }
    return released && key->alone;
}

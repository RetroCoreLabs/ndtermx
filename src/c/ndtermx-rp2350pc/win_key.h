/*
 * win_key.h - the left Windows key of a USB keyboard as a key of its own (FUNK).
 *
 * A boot report has the Windows key only as a bit of its modifier byte, never among the keys
 * held (HID 1.11, appendix B.1 and 8.3), so it makes no key press by itself. With another key it
 * is a shortcut of the board (Win+S, Win+Left and others). Pressed and released alone it is a
 * key (Ronny, 13 December 2026).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef WIN_KEY_H
#define WIN_KEY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** One keyboard's left Windows key; all zero at start. */
typedef struct
{
    bool held;         /**< it was down in the last report */
    bool alone;        /**< no other key was down since it went down */
    uint8_t modifiers; /**< the modifier bits seen while it was down, without the Windows keys */
} WinKey;

/**
 * @brief Take one boot report. Pure: no USB.
 * @param key       The state, changed.
 * @param modifiers The report's modifier byte: bit 3 the left Windows key, bit 7 the right.
 * @param keys      The usages held, 0 for none.
 * @param count     How many places keys has.
 * @return true when the left Windows key was released now with no other key pressed meanwhile;
 *         key->modifiers then has CTRL, SHIFT and ALT as held with it.
 */
bool win_key_report(WinKey *key, uint8_t modifiers, const uint8_t *keys, size_t count);

#endif

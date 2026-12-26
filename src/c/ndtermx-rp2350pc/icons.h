/*
 * icons.h - the device icons of the status line and the F12 "USB Devices" page, one character
 * cell each (8 dots across, RT_RENDER_TDV_GLYPH_ROWS lines), design A chosen by Ronny on
 * 9 December 2026. In text they are the private Unicode characters U+E001 to U+E004, which the
 * board draws over with the picture (main.c).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef ICONS_H
#define ICONS_H

#include <stdint.h>

#define ICON_FIRST    0xE001u
#define ICON_KEYBOARD 0xE001u
#define ICON_STICK    0xE002u
#define ICON_MOUSE    0xE003u
#define ICON_SERIAL   0xE004u
#define ICON_SD       0xE005u /* the microSD card, its own icon (Ronny, 10 December 2026) */
#define ICON_LAST     0xE005u

/* The same as UTF-8, for text of the menu (EE 80 81 is U+E001). */
#define ICON_KEYBOARD_UTF8 "\xee\x80\x81"
#define ICON_STICK_UTF8    "\xee\x80\x82"
#define ICON_MOUSE_UTF8    "\xee\x80\x83"
#define ICON_SERIAL_UTF8   "\xee\x80\x84"
#define ICON_SD_UTF8       "\xee\x80\x85"

/**
 * @brief One line of an icon: bit 7 is the leftmost dot.
 * @param codepoint ICON_FIRST to ICON_LAST.
 * @param row       0 to RT_RENDER_TDV_GLYPH_ROWS - 1.
 * @return The 8 dots; 0 for another codepoint or row.
 */
uint8_t icon_row(uint32_t codepoint, int row);

#endif

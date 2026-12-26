/*
 * hid_mouse.h - where the buttons, X and Y of a USB mouse are in its reports, read from the
 * mouse's HID report descriptor (HID 1.11, section 6.2.2).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * A mouse need not keep to the boot layout (buttons, X, Y as bytes; HID 1.11 appendix B.2)
 * even when it says it is in boot protocol: the Glorious Model O Wireless (vid 258a pid 2011)
 * sent 8 bytes with X as 16 bits in bytes 2 and 3 (measured on the RP2350pc, 10 December 2026),
 * so reading it as the boot layout moved the pointer up and down for a move left or right.
 * No board code in here, so it builds and is tested on the PC as well.
 */
#ifndef HID_MOUSE_H
#define HID_MOUSE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** One field of a report: where it starts and how wide it is, in bits. */
typedef struct
{
    uint16_t bit;  /**< first bit, counted from bit 0 of the first byte after the report id */
    uint8_t size;  /**< bits; 0: the report has no such field */
    bool is_signed; /**< logical minimum below zero: a two's complement number */
} HidField;

/** The layout of a mouse's movement report. */
typedef struct
{
    uint8_t report_id; /**< 0: the reports carry no id byte */
    HidField buttons;  /**< button 1 in the first bit; size is the number of buttons */
    HidField x;        /**< Generic Desktop X (usage 30h), right is positive */
    HidField y;        /**< Generic Desktop Y (usage 31h), down is positive */
    HidField wheel;    /**< Generic Desktop Wheel (usage 38h), may be absent */
} HidMouseLayout;

/** The boot layout (HID 1.11 appendix B.2): no id, buttons in byte 0, X byte 1, Y byte 2. */
extern const HidMouseLayout g_hid_mouse_boot;

/**
 * @brief Read the layout of the mouse's movement report from its report descriptor: the first
 *        report that holds both X and Y of the Generic Desktop page.
 * @param desc   The report descriptor.
 * @param length Its bytes.
 * @param layout Gets the layout.
 * @return 0, or -1 when no report with X and Y was found (use g_hid_mouse_boot then).
 */
int hid_mouse_parse(const uint8_t *desc, size_t length, HidMouseLayout *layout);

/**
 * @brief Read one report with a layout.
 * @param layout  The layout.
 * @param report  The report as the mouse sent it (with its id byte when the layout has one).
 * @param length  Its bytes.
 * @param buttons Gets the buttons: bit 0 button 1 (left), bit 1 button 2 (right), bit 2 button 3
 *                (middle).
 * @param dx      Gets the move right.
 * @param dy      Gets the move down.
 * @return true, or false when the report is another report (other id) or too short.
 */
bool hid_mouse_read(const HidMouseLayout *layout, const uint8_t *report, size_t length,
                    uint8_t *buttons, int *dx, int *dy);

#endif

/*
 * edid.h - the monitor's EDID, read over the HDMI DDC wires: which video modes it takes, to
 * choose the mode at start, and a text report for the F12 menu (Ronny, 9 December 2026).
 *
 * The DDC wires (HDMI pins 15 SCL and 16 SDA) reach GPIO33 and GPIO32 through BSS138 level
 * shifters (docs/c/rp2350pc/hardware.md); GPIO32/33 are I2C0 SDA/SCL of the RP2350. The EDID
 * is at I2C address 0x50, 128 bytes a block (VESA E-DDC, EDID 1.3/1.4).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef EDID_H
#define EDID_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define EDID_BLOCK      128u
#define EDID_MAX_BLOCKS 2u  /**< the base block and the first extension (CTA-861 on HDMI) */
#define EDID_LINES      16  /**< lines of the report, at most */
#define EDID_LINE_LEN   72u /**< longest line, without the NUL */

/** What was read. */
typedef struct
{
    uint8_t bytes[EDID_BLOCK * EDID_MAX_BLOCKS];
    int blocks; /**< blocks read and checked; 0: no EDID (no monitor, no answer, bad sum) */
} Edid;

/**
 * @brief Read the EDID over I2C0 on GPIO32/33 at 100 kHz. Call before the clock is changed or
 *        after: the I2C speed is set from clk_peri at the call.
 * @param edid Gets the bytes; blocks 0 when nothing usable came.
 * @return 0 when the base block was read and its sum checks, -1 otherwise.
 */
int edid_read(Edid *edid);

/**
 * @brief Whether the monitor lists 720 x 400 at 70 Hz: established timing byte 35 (0x23),
 *        bit 7 (VESA E-EDID 1.4, section 3.8).
 * @param edid What edid_read gave.
 * @return true when it does; false also when no EDID was read.
 */
bool edid_has_720x400_70(const Edid *edid);

/**
 * @brief Whether the monitor lists one of the board's modes, from the established timings
 *        (byte 35 bit 7: 720x400@70, bit 5: 640x480@60; E-EDID 1.4 table 3.18) and the CTA-861
 *        video codes of the extension (VIC 1: 640x480@60, 2 and 3: 720x480@60). Detailed and
 *        standard timings are not looked at.
 * @param edid   What edid_read gave.
 * @param width  Dots across.
 * @param height Lines.
 * @param hz     Frames a second.
 * @return 1 listed, 0 not listed, -1 no EDID read (not known).
 */
int edid_lists(const Edid *edid, int width, int height, int hz);

/**
 * @brief The report: maker, product, name, the established modes, the preferred mode and the
 *        CTA-861 video codes, one line each.
 * @param edid  What edid_read gave.
 * @param lines Gets the lines.
 * @return The number of lines.
 */
int edid_report(const Edid *edid, char lines[EDID_LINES][EDID_LINE_LEN + 1u]);

#endif

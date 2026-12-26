/*
 * screenshot.h - the HDMI picture saved as a BMP file on the USB stick (usb_storage.h),
 * SHOT0001.BMP and up. Debug build only (CMake option RP2350PC_DEBUG). Taken with Ctrl+Alt+S
 * (main.c): Ronny, 7 December 2026, "ctrl-alt-s as windows does for screenshots".
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef SCREENSHOT_H
#define SCREENSHOT_H

#include <stddef.h>
#include <stdint.h>

/** Bytes of the BMP headers and the two-colour table before the pixels. */
#define SCREENSHOT_HEADER_BYTES 62u

/**
 * @brief The headers of a 1-bit BMP: BITMAPFILEHEADER (14 bytes), BITMAPINFOHEADER (40 bytes)
 *        and two colours (8 bytes), little endian, rows stored from the bottom up. Pure: no
 *        USB, so it can be tested on the PC.
 * @param out    Set; SCREENSHOT_HEADER_BYTES.
 * @param width  Pixels across, more than 0.
 * @param height Rows, more than 0.
 * @param lit    Colour of a 1 bit as 0xRRGGBB; a 0 bit is black.
 * @return 0, or -1 for a size of 0 or less.
 */
int screenshot_bmp_header(uint8_t out[SCREENSHOT_HEADER_BYTES], int width, int height,
                          uint32_t lit);

/**
 * @brief Save a 1-bit picture (RT_PIXEL_MONO1: the highest bit of a byte leftmost, 1 lit) to the
 *        next SHOTnnnn.BMP. Runs USB until the file is written; call from the main loop.
 * @param pixels The picture, top row first.
 * @param width  Pixels across, a multiple of 8.
 * @param height Rows.
 * @param stride Bytes from one row to the next.
 * @param lit    Colour of a lit pixel, 0xRRGGBB.
 * @param name   Set to the file's name.
 * @param cap    Bytes of name; 13 or more.
 * @return 0, or -1 (no stick, a bad size, or the stick failed).
 */
int screenshot_save(const uint8_t *pixels, int width, int height, size_t stride, uint32_t lit,
                    char *name, size_t cap);

#endif

/*
 * screenshot.c - the HDMI picture as a 1-bit BMP on the USB stick (screenshot.h). Debug build
 * only.
 *
 * The layout is Microsoft's: BITMAPFILEHEADER ("BM", file size, two reserved words, offset of
 * the pixels), BITMAPINFOHEADER (40 bytes: size, width, height, planes 1, bits per pixel 1,
 * compression 0 = BI_RGB, image size, pixels per metre across and down, colours used,
 * colours important), then the colour table as blue, green, red, 0. A positive height means
 * the rows are stored bottom row first; each row is padded to a multiple of 4 bytes. In a
 * 1-bit row the highest bit of a byte is the leftmost pixel, as in RT_PIXEL_MONO1, so a row of
 * the picture is copied as it is. Not yet checked by opening a file in a viewer.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "screenshot.h"

#include <string.h>

#include "debug_log.h"
#include "usb_storage.h"

#define FILE_HEADER_BYTES 14u
#define INFO_HEADER_BYTES 40u
#define PIXELS_PER_METRE  2835u /* 72 dots an inch; viewers ignore it */
#define MAX_ROW_BYTES     256u  /* 2048 pixels across; the widest HDMI mode is 720 */

static void put16(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)(value & 0xFFu);
    out[1] = (uint8_t)((value >> 8u) & 0xFFu);
}

static void put32(uint8_t *out, uint32_t value)
{
    put16(out, value & 0xFFFFu);
    put16(&out[2], value >> 16u);
}

/* Bytes of a stored row: whole bytes of pixels, padded to a multiple of 4. */
static uint32_t row_bytes_of(int width)
{
    return ((((uint32_t)width + 7u) / 8u) + 3u) & ~3u;
}

int screenshot_bmp_header(uint8_t out[SCREENSHOT_HEADER_BYTES], int width, int height,
                          uint32_t lit)
{
    if ((out == NULL) || (width <= 0) || (height <= 0))
    {
        return -1;
    }
    const uint32_t image_bytes = row_bytes_of(width) * (uint32_t)height;
    uint8_t *const info = &out[FILE_HEADER_BYTES];
    uint8_t *const colours = &info[INFO_HEADER_BYTES];

    memset(out, 0, SCREENSHOT_HEADER_BYTES);
    out[0] = (uint8_t)'B';
    out[1] = (uint8_t)'M';
    put32(&out[2], SCREENSHOT_HEADER_BYTES + image_bytes);
    put32(&out[10], SCREENSHOT_HEADER_BYTES);
    put32(&info[0], INFO_HEADER_BYTES);
    put32(&info[4], (uint32_t)width);
    put32(&info[8], (uint32_t)height);
    put16(&info[12], 1u);
    put16(&info[14], 1u);
    put32(&info[20], image_bytes);
    put32(&info[24], PIXELS_PER_METRE);
    put32(&info[28], PIXELS_PER_METRE);
    put32(&info[32], 2u);
    put32(&info[36], 2u);
    /* colour 0 black (all zero already), colour 1 lit: blue, green, red, 0 */
    colours[4] = (uint8_t)(lit & 0xFFu);
    colours[5] = (uint8_t)((lit >> 8u) & 0xFFu);
    colours[6] = (uint8_t)((lit >> 16u) & 0xFFu);
    return 0;
}

int screenshot_save(const uint8_t *pixels, int width, int height, size_t stride, uint32_t lit,
                    char *name, size_t cap)
{
    uint8_t header[SCREENSHOT_HEADER_BYTES];
    uint8_t row[MAX_ROW_BYTES];
    const uint32_t row_bytes = row_bytes_of(width);
    const size_t pixel_bytes = (size_t)width / 8u;

    if ((pixels == NULL) || ((width % 8) != 0) || (row_bytes > MAX_ROW_BYTES) ||
        (stride < pixel_bytes) || (screenshot_bmp_header(header, width, height, lit) != 0))
    {
        return -1;
    }
    if (usb_storage_create_numbered(USB_STORAGE_SHOTS, "SHOT", "BMP", name, cap) != 0)
    {
        return -1;
    }
    int result = usb_storage_write(header, sizeof header);

    memset(row, 0, sizeof row); /* the padding bytes stay 0 */
    for (int y = height - 1; (y >= 0) && (result == 0); y--)
    {
        memcpy(row, &pixels[(size_t)y * stride], pixel_bytes);
        result = usb_storage_write(row, row_bytes);
    }
    const int closed = usb_storage_close();

    result = (result == 0) ? closed : result;
    if (result == 0)
    {
        LOG(LOG_CAT_STORE, LOG_INFO, "screenshot: %s, %d x %d", name, width, height);
    }
    return result;
}

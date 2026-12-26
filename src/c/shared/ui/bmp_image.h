/*
 * bmp_image.h - a BMP picture file shown on a 1-bit screen: shrunk to fit, dithered.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Ronny, 11 December 2026: "support bmp for now", dithered, shrunk to fit. The file is read
 * through a callback by offset (as file_view.c), one row at a time, so a big picture never has
 * to be in memory. Uncompressed BMPs of 1, 4, 8, 24 and 32 bits a pixel are read (BI_RGB, and
 * BI_BITFIELDS for 32 bits with the usual masks); compressed ones (RLE, PNG, JPEG inside) are
 * refused. Before the dots are made the shrunk picture is sharpened and every other row is
 * dithered right to left: without both, small text (an 8 pixel high "DITHER TEST" on grey) was
 * lost in the dots on the RP2350pc (Ronny, 11 December 2026; the five ways tried on the PC
 * are in the commit). A 1-bit picture (the RP2350pc's own screenshots) is shown as it is,
 * its brighter colour lit, not dithered: dithering a lit colour such as amber would break its
 * lines into dots.
 */
#ifndef BMP_IMAGE_H
#define BMP_IMAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Reads bytes of the file at an offset; returns how many (0 at the end), or -1. */
typedef long (*BmpImageRead)(void *context, uint32_t offset, uint8_t *out, size_t cap);

#define BMP_IMAGE_MAX_WIDTH  4096 /* wider pictures are refused (the row buffer's size) */
#define BMP_IMAGE_MAX_OUT    1024 /* the widest screen drawn on */

/** What was read from the headers (bmp_image_open). */
typedef struct
{
    BmpImageRead read;
    void *context;
    int width;            /**< pixels */
    int height;           /**< pixels, always positive */
    bool top_down;        /**< rows stored from the top (a negative height in the file) */
    int bits;             /**< 1, 4, 8, 24 or 32 */
    uint32_t data_offset; /**< where the pixels start */
    uint32_t row_bytes;   /**< bytes a stored row, padded to 4 */
    uint8_t grey[256];    /**< the palette as grey, 0..255 (bits 1, 4 and 8) */
    int lit_index;        /**< 1-bit pictures: the palette entry that is lit (the brighter) */
} BmpImage;

/** Memory bmp_image_draw needs; the caller owns it (static or allocated, never the stack of a
    small machine: about 25 KB). */
typedef struct
{
    uint8_t row[BMP_IMAGE_MAX_WIDTH * 4]; /**< one stored row */
    uint32_t sum[BMP_IMAGE_MAX_OUT];      /**< grey summed over the source pixels of a column */
    uint16_t count[BMP_IMAGE_MAX_OUT];
    int16_t error[2][BMP_IMAGE_MAX_OUT + 2]; /**< Floyd-Steinberg errors, this row and next */
    uint8_t grey[3][BMP_IMAGE_MAX_OUT];      /**< shrunk rows above, at and below the one drawn */
} BmpImageWork;

/**
 * @brief Read the headers of a BMP file.
 * @param image   Filled.
 * @param read    Reads the file.
 * @param context Given to read.
 * @return 0, or -1 when it is not a BMP this code can show (the reason is not told).
 */
int bmp_image_open(BmpImage *image, BmpImageRead read, void *context);

/**
 * @brief Draw the picture on a 1-bit picture: shrunk to fit and centred when bigger, at its own
 *        size and centred when smaller; the rest is left as it is (the caller clears first).
 *        Pixels are 1 = lit, the leftmost of a byte in bit 7.
 * @param image  From bmp_image_open.
 * @param work   The caller's memory.
 * @param out    The picture drawn on.
 * @param width  Its pixels across, at most BMP_IMAGE_MAX_OUT.
 * @param height Its rows.
 * @param stride Bytes from one of its rows to the next.
 * @return 0, or -1 (bad arguments, or the file could not be read).
 */
int bmp_image_draw(const BmpImage *image, BmpImageWork *work, uint8_t *out, int width,
                   int height, size_t stride);

#endif

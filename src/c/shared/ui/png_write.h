/*
 * png_write.h - write a picture as a PNG file, with no library: uncompressed deflate blocks
 * (RFC 1950/1951 stored blocks) inside the PNG chunks (PNG specification, W3C 2003). The files
 * are large but every viewer reads them.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef PNG_WRITE_H
#define PNG_WRITE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @brief Write 0xAARRGGBB pixels (alpha ignored) as an 8-bit RGB PNG.
 * @param path   The file.
 * @param pixels The first row.
 * @param width  Pixels a row.
 * @param height Rows.
 * @param stride Bytes from one row to the next.
 * @return true when the whole file was written.
 */
bool png_write_argb(const char *path, const uint32_t *pixels, int width, int height, size_t stride);

#endif

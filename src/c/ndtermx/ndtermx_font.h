/*
 * ndtermx_font.h - the fonts built into ndtermx as bytes by src/c/ndtermx/CMakeLists.txt from
 * src/c/ndtermx/fonts (licence beside them): DejaVu Sans for the key labels, DejaVu Sans Mono
 * for the TrueType screen.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef NDTERMX_FONT_H
#define NDTERMX_FONT_H

#include <stddef.h>
#include <stdint.h>

extern const uint8_t g_ndtermx_font[];   /**< the font file */
extern const size_t g_ndtermx_font_size; /**< its size in bytes */
extern const uint8_t g_ndtermx_mono[];   /**< DejaVu Sans Mono */
extern const size_t g_ndtermx_mono_size; /**< its size in bytes */

#endif

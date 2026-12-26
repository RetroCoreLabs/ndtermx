/*
 * logo_nd.h - the ND logo of screen saver 2, 1 bit a pixel (logo_nd.c, made by
 * src/c/tools/png_to_mono.py from src/c/shared/ui/assets/Logo_ND.png: black lit, white nothing).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef LOGO_ND_H
#define LOGO_ND_H

#include <stdint.h>

#define LOGO_ND_WIDTH     135
#define LOGO_ND_HEIGHT    60
#define LOGO_ND_ROW_BYTES ((LOGO_ND_WIDTH + 7) / 8)

/** Rows of LOGO_ND_ROW_BYTES bytes, bit 7 the left pixel (RT_PIXEL_MONO1). */
extern const uint8_t g_logo_nd_bits[LOGO_ND_HEIGHT * LOGO_ND_ROW_BYTES];

#endif

/*
 * ndboot_image.h - the NDBoot speed loader (the NDBoot repository, src/bootstrap.s) as a BPUN
 * file, put into the ND through OPCOM by a fast load and started at 170000.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef NDBOOT_IMAGE_H
#define NDBOOT_IMAGE_H

#include <stdint.h>

#define NDBOOT_IMAGE_BYTES 888      /**< bytes of the BPUN file (NdBootImage.cs) */
#define NDBOOT_IMAGE_LOAD  0170000u /**< load address and entry (NdBootImage.cs LoadAddress) */
#define NDBOOT_IMAGE_WORDS 435      /**< words (NdBootImage.cs WordCount) */

/** The BPUN file's bytes. */
extern const uint8_t g_ndboot_image[NDBOOT_IMAGE_BYTES];

#endif

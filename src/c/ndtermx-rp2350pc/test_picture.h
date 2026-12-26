/*
 * test_picture.h - test pictures for the HDMI screen of the RP2350pc, chosen in the F12 menu
 * (Ronny, 9 December 2026): what the monitor shows of the edges, and whether a frame round the
 * screen and the text fit together in the video mode in use.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef TEST_PICTURE_H
#define TEST_PICTURE_H

#include <stdint.h>

/** The test pictures. */
typedef enum
{
    TEST_PICTURE_GRID,      /**< lines every 40 dots and on the outermost dots */
    TEST_PICTURE_FRAME_TEXT /**< a frame on the outermost dots, characters inside it */
} TestPicture;

/**
 * @brief Draw a test picture over the whole screen picture (1 bit a dot, RT_PIXEL_MONO1, rows of
 *        width / 8 bytes, the leftmost dot in the highest bit).
 *
 * The frame-and-text picture shows 80 x 25 characters when the screen has at least one byte
 * (8 dots) to spare on each side of them, otherwise as many columns as leave that room (78 in
 * 640 x 480); its first row says which.
 *
 * @param which   The picture.
 * @param picture width / 8 * height bytes; all of it is drawn.
 * @param width   Dots across, a multiple of 8.
 * @param height  Lines.
 */
void test_picture_draw(TestPicture which, uint8_t *picture, int width, int height);

#endif

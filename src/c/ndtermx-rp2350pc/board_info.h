/*
 * board_info.h - the hardware of the RP2350pc as lines for the F12 menu's Hardware page and the
 * log: chip and its version, clock, memory, PSRAM, the stack guards, board id and build, the
 * microSD card and the USB devices.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef BOARD_INFO_H
#define BOARD_INFO_H

#define BOARD_INFO_LINES 36
#define BOARD_INFO_LEN   72

/**
 * @brief Make the lines. The fixed ones are made and logged on the first call; the microSD card
 *        is asked again at most every 10 seconds (board_sd.c) and logged when it changes; the
 *        USB devices are those of now. Call on core 0 after board_psram_start, and again to
 *        bring the page up to date.
 * @param lines Gets the lines.
 * @return The number of lines.
 */
int board_info(char lines[BOARD_INFO_LINES][BOARD_INFO_LEN + 1]);

#endif

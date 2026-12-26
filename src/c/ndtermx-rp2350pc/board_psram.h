/*
 * board_psram.h - the PSRAM of the RP2350pc (APS6404L, U10, chip select GPIO8): set up again
 * for the running clock, checked by writing and reading every byte, and measured.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef BOARD_PSRAM_H
#define BOARD_PSRAM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** What board_psram_start found. */
typedef struct
{
    size_t bytes;           /**< size read from the chip's ID by pico-sdk; 0: none found */
    uint32_t bad_bytes;     /**< bytes that did not read back as written (all of it tested) */
    uint32_t write_kb_s;    /**< speed of writing 256 KB, cache off, kilobytes a second */
    uint32_t read_kb_s;     /**< speed of reading 256 KB, cache off */
    uint32_t clock_div;     /**< clk_sys / PSRAM clock (QMI M1 CLKDIV) */
} BoardPsram;

/**
 * @brief Set the PSRAM up for the clock in use now, test it all and measure it. Call on core 0
 *        after set_sys_clock_khz and before core 1 starts (psram_reinitialize is not safe while
 *        the other core runs from flash, pico-sdk hardware/psram.h). Logs the result.
 * @param out Gets what was found.
 */
void board_psram_start(BoardPsram *out);

/**
 * @brief What board_psram_start found.
 * @return The result; bytes is 0 before the start or when there is no PSRAM.
 */
const BoardPsram *board_psram(void);

/**
 * @brief The start of the PSRAM, as the processor sees it through the cache.
 * @return The address (XIP_BASE + 16 MB, pico-sdk psram_check_address).
 */
uint8_t *board_psram_base(void);

/**
 * @brief Set the PSRAM's timing again after clk_sys has changed; what it holds stays. Core 1 must
 *        not run (hdmi_stop): the flash cannot be read for a moment.
 * @return true, also when there is no PSRAM; false when the timing could not be set.
 */
bool board_psram_retime(void);

#endif

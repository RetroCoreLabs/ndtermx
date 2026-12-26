/*
 * fault.h - a CPU fault on the RP2350pc, kept across the restart that follows it, so it can be
 * shown after the board comes back (the screen goes black at a fault: the HDMI DMA stops).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef FAULT_H
#define FAULT_H

#include <stdbool.h>
#include <stddef.h>

/**
 * @brief Note a line of what the program was doing; the last one is kept with a fault.
 * @param line Text; cut to fit.
 */
void fault_note(const char *line);

/**
 * @brief Read why the board restarted, before anything starts the watchdog: the pico-sdk test
 *        (watchdog_enable_caused_reboot) looks for the magic word watchdog_enable writes, so
 *        after this program's own watchdog_enable every restart read as a hang (10 December
 *        2026, the boot loader's restart after a USB load). Call first in main.
 */
void fault_read_cause(void);

/**
 * @brief Why the board restarted (a CPU fault, or the watchdog after a hang) and the last noted
 *        lines, as text, once: later calls give false.
 * @param out  Set to one or more lines ending in \r\n.
 * @param cap  Bytes of out.
 * @return true when there was one.
 */
bool fault_take_report(char *out, size_t cap);

/**
 * @brief Restarts in a row caused by a fault, a panic or the watchdog (counted by
 *        fault_take_report); fault_running_ok sets it back to 0.
 * @return The count.
 */
unsigned fault_restarts(void);

/** @brief The program has run long enough without trouble: the count of restarts is cleared. */
void fault_running_ok(void);

/**
 * @brief Set core 0's hardware stack limit (MSPLIM, ARMv8-M) at the bottom of SCRATCH_X, so a
 *        stack that grows past the 8 KB of SCRATCH_X and SCRATCH_Y stops with a fault (cfsr
 *        bit 20, STKOF) instead of writing into other memory. Call on core 0 at start.
 */
void fault_guard_stack(void);

#endif

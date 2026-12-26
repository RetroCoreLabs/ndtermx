/*
 * usb_host_task.h - TinyUSB's host task (tuh_task) in its own low-priority interrupt every 1 ms,
 * and the lock that main-loop code takes around every other TinyUSB call
 * (docs/c/rp2350pc/line-io-plan.md, 3.2). Before, tuh_task ran only from the main loop, and a
 * slow pass (drawing, 70-95 ms) left the USB adapter unread until it dropped bytes.
 *
 * Rules that follow from it:
 * - TinyUSB callbacks (tuh_*_cb) run inside the interrupt, with the lock held. They may only
 *   fill a ring or a queue or set a flag, and must never call usb_host_lock.
 * - Main-loop code calls TinyUSB only between usb_host_lock and usb_host_unlock, and never
 *   waits while it holds the lock (the interrupt can not run tuh_task meanwhile).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef USB_HOST_TASK_H
#define USB_HOST_TASK_H

#include <stdint.h>

/**
 * @brief Start the 1 ms timer and the interrupt that runs tuh_task. Call once on core 0, after
 *        tusb_init; the interrupt runs on core 0.
 * @return 0, or -1 when no user interrupt or no timer could be had.
 */
int usb_host_task_start(void);

/**
 * @brief Take the lock around a TinyUSB call from the main loop. Never call it inside a
 *        TinyUSB callback or any other interrupt: that is a bug and panics (fault.c).
 */
void usb_host_lock(void);

/** @brief Give the lock back (after usb_host_lock). */
void usb_host_unlock(void);

/**
 * @brief The longest time between two runs of tuh_task since the last call, and start again
 *        (for the 2-second status log, docs/c/rp2350pc/line-io-plan.md 4.2). Main loop only.
 * @return Microseconds; 0 when tuh_task has run at most once since the last call.
 */
uint32_t usb_host_task_longest_gap_us(void);

#endif

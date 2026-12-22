/*
 * usb_host_task.c - tuh_task in a low-priority interrupt every 1 ms, with a lock for the main
 * loop's TinyUSB calls (usb_host_task.h).
 *
 * The method is pico-sdk's own USB console (src/rp2_common/pico_stdio_usb/stdio_usb.c of the
 * pico-sdk in pico-sdk-version.txt, timer_task and low_priority_worker_irq): a repeating timer
 * makes a user interrupt pending, and that interrupt runs the task only when mutex_try_enter
 * gets the lock; when the main loop holds it, the next tick tries again.
 *
 * Why this lock works on one core: pico-sdk's mutex is owned by the core (mutex_try_enter,
 * common/pico_sync/mutex.c, lock_get_caller_owner_id). The interrupt and the main loop are both
 * on core 0, so the interrupt never waits for the main loop (it would wait for ever, the main
 * loop can not run under it): it only tries. The main loop's mutex_enter_blocking never really
 * waits either: the interrupt runs to its end before the main loop goes on.
 *
 * Priority: the lowest (PICO_LOWEST_IRQ_PRIORITY, hardware/irq.h), so the UART line's interrupt
 * (uart_line.c), the USB controller's own interrupt (hcd_rp2040.c, which only queues events)
 * and the timer interrupt all come through while tuh_task runs. stdio_usb.c leaves its worker at
 * the default priority; the lowest here is a choice.
 *
 * TinyUSB's own mutexes (OSAL_MUTEX_REQUIRED is 1 for OPT_OS_PICO on a two-core chip,
 * osal/osal.h) are then never contended: no TinyUSB code runs in both places at once.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "usb_host_task.h"

#include <stdbool.h>
#include <stdint.h>

#include "hardware/irq.h"
#include "hardware/sync.h"
#include "hardware/timer.h"
#include "pico.h"
#include "pico/mutex.h"
#include "pico/time.h"
#include "tusb.h"
#include "usb_serial.h"

/* Negative: 1 ms from the start of one callback to the next (add_repeating_timer_us,
   pico/time.h). 1 ms is stdio_usb.c's PICO_STDIO_USB_TASK_INTERVAL_US default. */
#define TICK_US (-1000)

/* Made at the runtime start (auto_init_mutex, pico/mutex.h), not in usb_host_task_start: the
   main loop takes it before the host is started too (the line opens before the debug build's
   log device gives the controller to the host, main.c). */
auto_init_mutex(s_lock);
static repeating_timer_t s_timer;
static int s_irq = -1; /* the user interrupt, -1 before usb_host_task_start */
/* For usb_host_task_longest_gap_us: written in the interrupt, read and zeroed by the main loop
   with interrupts off. */
static uint32_t s_last_run_us;
static bool s_has_run;
static volatile uint32_t s_longest_gap_us;

/* Note the time since the last tuh_task run (time_us_32 wraps after 71 minutes; the unsigned
   difference is right across the wrap). */
static void note_run(void)
{
    const uint32_t now_us = time_us_32();

    if (s_has_run && ((now_us - s_last_run_us) > s_longest_gap_us))
    {
        s_longest_gap_us = now_us - s_last_run_us;
    }
    s_last_run_us = now_us;
    s_has_run = true;
}

static void on_worker_irq(void)
{
    if (!mutex_try_enter(&s_lock, NULL))
    {
        return; /* the main loop is inside a TinyUSB call: the next tick runs the task */
    }
    note_run();
    tuh_task();
    usb_serial_pump(); /* the line's bytes to send, after TinyUSB has run (usb_serial.h) */
    mutex_exit(&s_lock);
}

/* In the timer's interrupt: only make the worker pending, as stdio_usb.c's timer_task. */
static bool on_tick(repeating_timer_t *timer)
{
    (void)timer;
    irq_set_pending((uint)s_irq);
    return true; /* go on repeating */
}

int usb_host_task_start(void)
{
    if (s_irq >= 0)
    {
        return 0; /* started already */
    }
    const int irq = user_irq_claim_unused(false);

    if (irq < 0)
    {
        return -1;
    }
    irq_set_exclusive_handler((uint)irq, on_worker_irq);
    irq_set_priority((uint)irq, PICO_LOWEST_IRQ_PRIORITY);
    irq_set_enabled((uint)irq, true);
    s_irq = irq;
    if (!add_repeating_timer_us(TICK_US, on_tick, NULL, &s_timer))
    {
        irq_set_enabled((uint)irq, false);
        irq_remove_handler((uint)irq, on_worker_irq);
        user_irq_unclaim((uint)irq);
        s_irq = -1;
        return -1;
    }
    return 0;
}

void usb_host_lock(void)
{
    if (__get_current_exception() != 0u)
    {
        /* inside an interrupt: if it is the worker the lock is ours already and this would
           wait for ever; any other interrupt must not run TinyUSB at all */
        panic("usb_host_lock inside an interrupt");
    }
    mutex_enter_blocking(&s_lock);
}

void usb_host_unlock(void)
{
    mutex_exit(&s_lock);
}

uint32_t usb_host_task_longest_gap_us(void)
{
    const uint32_t saved = save_and_disable_interrupts();
    const uint32_t gap = s_longest_gap_us;

    s_longest_gap_us = 0u;
    restore_interrupts(saved);
    return gap;
}

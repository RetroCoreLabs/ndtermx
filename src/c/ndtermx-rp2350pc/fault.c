/*
 * fault.c - the hard fault handler: it keeps the faulting instruction's address, the link
 * register and the fault status registers in RAM that a restart does not clear
 * (__uninitialized_ram, pico-sdk sections.h), then restarts the board by the watchdog.
 *
 * The stacked frame on exception entry is R0 R1 R2 R3 R12 LR PC xPSR (Armv8-M architecture
 * reference manual, exception entry); bit 2 of EXC_RETURN in LR says which stack (MSP or PSP).
 * CFSR, HFSR, MMFAR and BFAR are at 0xE000ED28, 0xE000ED2C, 0xE000ED34 and 0xE000ED38 (Armv8-M
 * System Control Block). MemManage, BusFault and UsageFault are not enabled by the pico-sdk,
 * so they all come here as a hard fault.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "fault.h"

#include "build_id.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "hardware/regs/addressmap.h"
#include "hardware/structs/sio.h"
#include "hardware/watchdog.h"
#include "pico/platform.h"

#define FAULT_MAGIC 0x46415554u /* "FAUT" */
#define NOTE_BYTES  80u
#define NOTES       4u /* the last lines kept */

typedef struct
{
    uint32_t magic;
    uint32_t pc;
    uint32_t lr;
    uint32_t cfsr;
    uint32_t hfsr;
    uint32_t mmfar;
    uint32_t bfar;
    uint32_t xpsr;       /* stacked xPSR: bits 8-0 are the interrupt that ran (0 = none) */
    uint32_t exc_return; /* LR on entry to the fault handler (EXC_RETURN) */
    uint32_t sp;         /* where the stacked frame is */
    uint32_t core;       /* SIO CPUID: 0 or 1 */
    /* The build that crashed (build_id.h): the board restarts into the same program, but a
       record can also be read by the next program loaded, whose addresses are different. */
    char build[BUILD_ID_BYTES];
} FaultRecord;

/* The last lines, oldest first after s_next; magic says they are from this program. */
typedef struct
{
    uint32_t magic;
    uint32_t next;
    char line[NOTES][NOTE_BYTES];
} Notes;

static FaultRecord __uninitialized_ram(s_fault);
/* Restarts in a row; checked with its own magic, as RAM holds anything after power on. */
static uint32_t __uninitialized_ram(s_restart_magic);
static uint32_t __uninitialized_ram(s_restarts);

unsigned fault_restarts(void)
{
    return (s_restart_magic == FAULT_MAGIC) ? (unsigned)s_restarts : 0u;
}

void fault_guard_stack(void)
{
    /* SCRATCH_X start (hardware/regs/addressmap.h), __StackLimit of memmap_default.ld */
    __asm volatile("msr msplim, %0" : : "r"((uint32_t)SRAM_SCRATCH_X_BASE));
}

void fault_running_ok(void)
{
    s_restart_magic = FAULT_MAGIC;
    s_restarts = 0u;
}
static Notes __uninitialized_ram(s_notes);

void fault_note(const char *line)
{
    if (line == NULL)
    {
        return;
    }
    if ((s_notes.magic != FAULT_MAGIC) || (s_notes.next >= NOTES))
    {
        memset(&s_notes, 0, sizeof s_notes);
        s_notes.magic = FAULT_MAGIC;
    }
    const size_t length = strlen(line);
    const size_t n = (length < (NOTE_BYTES - 1u)) ? length : (NOTE_BYTES - 1u);
    char *const to = s_notes.line[s_notes.next];

    memcpy(to, line, n);
    to[n] = '\0';
    s_notes.next = (s_notes.next + 1u) % NOTES;
}

/* The id of this build into the fault record, cut to fit and always ended with a zero. A loop,
   not snprintf: it runs in the hard fault handler. */
static void keep_build_id(void)
{
    size_t i = 0u;

    for (; (i < (sizeof s_fault.build - 1u)) && (g_rp2350pc_build_id[i] != '\0'); i++)
    {
        s_fault.build[i] = g_rp2350pc_build_id[i];
    }
    s_fault.build[i] = '\0';
}

/* Called by isr_hardfault with the stacked frame and the EXC_RETURN value. When the fault is a
   bad return from an interrupt (cfsr bit 18, INVPC) the stacked pc says nothing (fffffffe was
   seen on 9 December 2026), so the interrupt number, the stack and the core are kept too. */
void fault_record(const uint32_t *frame, uint32_t exc_return);
void __attribute__((used)) fault_record(const uint32_t *frame, uint32_t exc_return)
{
    s_fault.pc = frame[6];
    s_fault.lr = frame[5];
    s_fault.xpsr = frame[7];
    s_fault.exc_return = exc_return;
    s_fault.sp = (uint32_t)frame;
    s_fault.core = sio_hw->cpuid;
    s_fault.cfsr = *(volatile uint32_t *)0xE000ED28u;
    s_fault.hfsr = *(volatile uint32_t *)0xE000ED2Cu;
    s_fault.mmfar = *(volatile uint32_t *)0xE000ED34u;
    s_fault.bfar = *(volatile uint32_t *)0xE000ED38u;
    keep_build_id();
    s_fault.magic = FAULT_MAGIC;
    watchdog_reboot(0u, 0u, 10u);
    for (;;)
    {
        __asm volatile("nop");
    }
}

/* Every call to the pico-sdk's panic(), TinyUSB's included, comes here: the linker option
 * --wrap=panic (CMakeLists.txt). panic() prints only on UART0 and then stops the chip with a
 * breakpoint, a hard fault without a debugger (seen on the board: hfsr 80000000, pc in _exit,
 * 6 December 2026); here the message is kept like the other lines and the board restarts. */
void __wrap_panic(const char *format, ...);
void __attribute__((noreturn)) __wrap_panic(const char *format, ...)
{
    char line[NOTE_BYTES];
    va_list args;

    (void)snprintf(line, sizeof line, "PANIC: ");
    va_start(args, format);
    (void)vsnprintf(&line[7], sizeof line - 7u, format, args);
    va_end(args);
    fault_note(line);
    s_fault = (FaultRecord){0};
    keep_build_id();
    s_fault.magic = FAULT_MAGIC;
    watchdog_reboot(0u, 0u, 10u);
    for (;;)
    {
        __asm volatile("nop");
    }
}

/* Replaces the pico-sdk's weak isr_hardfault (crt0.S). */
void __attribute__((naked)) isr_hardfault(void)
{
    __asm volatile("tst lr, #4\n"
                   "ite eq\n"
                   "mrseq r0, msp\n"
                   "mrsne r0, psp\n"
                   "mov r1, lr\n"
                   "b fault_record\n");
}

/* What fault_read_cause found: the watchdog of this program restarted the board. */
static bool s_by_watchdog;

void fault_read_cause(void)
{
    s_by_watchdog = watchdog_enable_caused_reboot();
}

bool fault_take_report(char *out, size_t cap)
{
    const bool faulted = s_fault.magic == FAULT_MAGIC;
    const bool by_watchdog = s_by_watchdog;
    size_t used = 0u;

    if ((out == NULL) || (cap == 0u) || (!faulted && !by_watchdog))
    {
        return false;
    }
    if (s_restart_magic != FAULT_MAGIC)
    {
        s_restart_magic = FAULT_MAGIC;
        s_restarts = 0u;
    }
    s_restarts++;
    out[0] = '\0';
    if (faulted)
    {
        const int n = snprintf(out, cap,
                               "FAULT before restart: pc %08lx lr %08lx build %s\r\n"
                               "  cfsr %08lx hfsr %08lx mmfar %08lx bfar %08lx\r\n"
                               "  core %lu interrupt %lu xpsr %08lx exc_return %08lx sp %08lx\r\n",
                               (unsigned long)s_fault.pc, (unsigned long)s_fault.lr,
                               s_fault.build,
                               (unsigned long)s_fault.cfsr, (unsigned long)s_fault.hfsr,
                               (unsigned long)s_fault.mmfar, (unsigned long)s_fault.bfar,
                               (unsigned long)s_fault.core, (unsigned long)(s_fault.xpsr & 0x1FFu),
                               (unsigned long)s_fault.xpsr, (unsigned long)s_fault.exc_return,
                               (unsigned long)s_fault.sp);
        used = ((n > 0) && ((size_t)n < cap)) ? (size_t)n : (cap - 1u);
    }
    else
    {
        const int n = snprintf(out, cap, "RESTART by the watchdog: the program hung\r\n");
        used = ((n > 0) && ((size_t)n < cap)) ? (size_t)n : (cap - 1u);
    }
    s_fault.magic = 0u;
    if ((s_notes.magic == FAULT_MAGIC) && (s_notes.next < NOTES))
    {
        for (uint32_t i = 0u; i < NOTES; i++)
        {
            const char *const line = s_notes.line[(s_notes.next + i) % NOTES];

            if ((line[0] != '\0') && (used < (cap - 1u)))
            {
                const int n = snprintf(&out[used], cap - used, "  before: %.*s\r\n",
                                       (int)(NOTE_BYTES - 1u), line);

                used += ((n > 0) && ((size_t)n < (cap - used))) ? (size_t)n : (cap - used - 1u);
            }
        }
    }
    memset(&s_notes, 0, sizeof s_notes);
    return true;
}

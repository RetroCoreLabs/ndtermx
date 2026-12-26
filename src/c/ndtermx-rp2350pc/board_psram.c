/*
 * board_psram.c - the PSRAM of the RP2350pc set up, tested and measured.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * pico-sdk 2.3.1 hardware_psram sets the PSRAM up during start (runtime_init_setup_psram): the
 * chip select from PICO_PSRAM_CS_PIN (8, boards/olimex_rp2350pc.h) and the size from the chip's
 * ID (PICO_AUTO_DETECT_PSRAM_SIZE; APS6404 known-good-die 5Dh). It works out the PSRAM clock
 * from clk_sys at that moment, before main changes the clock for the video mode, so here the
 * timing is worked out again for the clock in use (psram_configure_params,
 * psram_reinitialize).
 */
#include "board_psram.h"

#include <string.h>

#include "debug_log.h"
#include "hardware/psram.h"
#include "hardware/regs/addressmap.h"
#include "hardware/sync.h"
#include "hardware/xip_cache.h"
#include "hardware/structs/qmi.h"
#include "pico/time.h"

/* The PSRAM is the second 16 MB window of the XIP space (psram_check_address in psram.c). */
#define PSRAM_OFFSET (16u * 1024u * 1024u)
#define SPEED_BYTES  (256u * 1024u)

static BoardPsram s_psram;

const BoardPsram *board_psram(void)
{
    return &s_psram;
}

uint8_t *board_psram_base(void)
{
    return (uint8_t *)(XIP_BASE + PSRAM_OFFSET);
}

/* The same bytes through the uncached window, so the test reaches the chip, not the cache. */
static volatile uint32_t *uncached(void)
{
    return (volatile uint32_t *)(XIP_NOCACHE_NOALLOC_BASE + PSRAM_OFFSET);
}

/* Every word gets a value made from its address, then all are read back: a wrong size, a
   stuck address line or a bad cell shows as bad bytes. */
static uint32_t test_all(size_t bytes)
{
    volatile uint32_t *const words = uncached();
    const size_t count = bytes / 4u;
    uint32_t bad = 0u;

    for (size_t i = 0u; i < count; i++)
    {
        words[i] = (uint32_t)i * 2654435761u;
    }
    for (size_t i = 0u; i < count; i++)
    {
        bad += (words[i] != ((uint32_t)i * 2654435761u)) ? 4u : 0u;
    }
    return bad;
}

/* Kilobytes a second, from bytes and microseconds. */
static uint32_t kb_s(uint32_t bytes, uint64_t us)
{
    return (us == 0u) ? 0u : (uint32_t)(((uint64_t)bytes * 1000000u) / (us * 1024u));
}

static void measure(void)
{
    volatile uint32_t *const words = uncached();
    const size_t count = SPEED_BYTES / 4u;
    uint32_t sum = 0u;

    uint64_t start = time_us_64();
    for (size_t i = 0u; i < count; i++)
    {
        words[i] = (uint32_t)i;
    }
    s_psram.write_kb_s = kb_s(SPEED_BYTES, time_us_64() - start);
    start = time_us_64();
    for (size_t i = 0u; i < count; i++)
    {
        sum += words[i];
    }
    s_psram.read_kb_s = kb_s(SPEED_BYTES, time_us_64() - start);
    (void)sum; /* read only to time it */
}

void board_psram_start(BoardPsram *out)
{
    memset(&s_psram, 0, sizeof s_psram);
    if (psram_is_available() && (psram_get_size() > 0u) &&
        (psram_configure_params(PICO_DEFAULT_PSRAM_MAX_FREQ, PICO_DEFAULT_PSRAM_MAX_SELECT,
                                PICO_DEFAULT_PSRAM_MIN_DESELECT) == PICO_OK) &&
        (psram_reinitialize() == PICO_OK))
    {
        s_psram.bytes = psram_get_size();
        s_psram.clock_div = (qmi_hw->m[1].timing & QMI_M1_TIMING_CLKDIV_BITS) >>
                            QMI_M1_TIMING_CLKDIV_LSB;
        s_psram.bad_bytes = test_all(s_psram.bytes);
        measure();
        LOG(LOG_CAT_MAIN, LOG_INFO,
            "psram: %u KB, %lu bad bytes, write %lu KB/s, read %lu KB/s, clock / %lu",
            (unsigned)(s_psram.bytes / 1024u), (unsigned long)s_psram.bad_bytes,
            (unsigned long)s_psram.write_kb_s, (unsigned long)s_psram.read_kb_s,
            (unsigned long)s_psram.clock_div);
    }
    else
    {
        LOG(LOG_CAT_MAIN, LOG_ERROR, "psram: none found (chip select GPIO8)");
    }
    if (out != NULL)
    {
        *out = s_psram;
    }
}

bool board_psram_retime(void)
{
    if (s_psram.bytes == 0u)
    {
        return true;
    }
    if (psram_configure_params(PICO_DEFAULT_PSRAM_MAX_FREQ, PICO_DEFAULT_PSRAM_MAX_SELECT,
                               PICO_DEFAULT_PSRAM_MIN_DESELECT) != PICO_OK)
    {
        return false;
    }
    /* No interrupt may read the flash while it is set up again, and what the cache has not yet
       written to the PSRAM goes there first: flash_start_xip throws the cache away. */
    const uint32_t kept = save_and_disable_interrupts();

    xip_cache_clean_all();
    const bool ok = psram_reinitialize() == PICO_OK;

    restore_interrupts(kept);
    return ok;
}

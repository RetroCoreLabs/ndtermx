/*
 * debug_log.c - the log of the RP2350pc debug build (debug_log.h). Built only with the CMake
 * option RP2350PC_DEBUG.
 *
 * The lines not yet written to the stick are in a ring in RAM that a restart does not clear
 * (__uninitialized_ram, pico-sdk pico/platform/sections.h, as fault.c uses it). A check word
 * over the ring's numbers tells whether the ring is from this program and was not cut in the
 * middle of a write: RAM holds anything after power on, and a crash can come in the middle of
 * debug_log_write. So the last lines before a crash or a watchdog restart reach LOG.TXT when the
 * board is back and a stick is in.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "debug_log.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "hardware/uart.h"
#include "pico.h"
#include "pico/stdio.h"
#include "pico/stdio_uart.h"
#include "pico/time.h"

#if RP2350PC_USB_KEYBOARD
#include "file_queue.h"
#include "usb_storage.h"
#endif

#define RING_MAGIC 0x4C4F4752u /* "LOGR" */
#define RING_BYTES (8u * 1024u)
#define LINE_BYTES 160u
/* LOG.TXT is kept under this size (usb_storage_roll). A choice: 4 MB holds many hours of
   lines and is read on a PC at once. */
#define LOG_MAX_BYTES (4u * 1024u * 1024u)

/* The stick is written at most this often: each write opens, extends and closes LOG.TXT, and
   USB runs only for the stick while it does (usb_storage.c). */
#define FLUSH_MS 500u

/* Oldest byte not yet on the stick at start, used bytes after it (wrapping at RING_BYTES). */
typedef struct
{
    uint32_t magic;
    uint32_t start;
    uint32_t used;
    uint32_t dropped;
    uint32_t check;
    char data[RING_BYTES];
} Ring;

static Ring __uninitialized_ram(s_ring);
static uint8_t s_level[LOG_CAT_COUNT];
static bool s_flushing; /* the ring's bytes are being written: new lines must not overwrite */
#if RP2350PC_USB_KEYBOARD
static unsigned s_next_flush_ms;
#endif
static DebugLogSink s_sink;

/* Text for the serial log port (UEXT1), sent by debug_log_poll as the port has room. printf waited
   for every character: 8 ms a line, 40 ms for the status lines of every 2 s, and no byte was
   taken from the terminal's line meanwhile (measured 14 December 2026). A power of two. */
#define UART_BYTES 4096u
static char s_uart[UART_BYTES];
static uint32_t s_uart_head;
static uint32_t s_uart_tail;
static bool s_uart_on; /* the port is the log's and is fed from s_uart */

static const char *const k_category_names[LOG_CAT_COUNT] = {
    [LOG_CAT_MAIN] = "main", [LOG_CAT_FAULT] = "fault", [LOG_CAT_USB] = "usb",
    [LOG_CAT_LINE] = "line", [LOG_CAT_KEY] = "key",     [LOG_CAT_STORE] = "store",
    [LOG_CAT_HDMI] = "hdmi",
};
static const char k_level_letters[] = "EWIDT"; /* LOG_ERROR .. LOG_TRACE */

static uint32_t check_of(const Ring *ring)
{
    return ring->magic ^ ring->start ^ (ring->used << 1u) ^ (ring->dropped << 2u) ^ 0xA5A5A5A5u;
}

static bool ring_is_valid(const Ring *ring)
{
    return (ring->magic == RING_MAGIC) && (ring->start < RING_BYTES) &&
           (ring->used <= RING_BYTES) && (ring->check == check_of(ring));
}

/* Into the ring. Full: while the ring is being written to the stick the new bytes are dropped
   (the bytes being written must stay), otherwise the oldest are. */
static void ring_put(const char *text, size_t length)
{
    if (length > RING_BYTES)
    {
        return;
    }
    const uint32_t free_bytes = RING_BYTES - s_ring.used;

    if (length > free_bytes)
    {
        if (s_flushing)
        {
            s_ring.dropped += (uint32_t)length;
            s_ring.check = check_of(&s_ring);
            return;
        }
        const uint32_t lose = (uint32_t)length - free_bytes;

        s_ring.start = (s_ring.start + lose) % RING_BYTES;
        s_ring.used -= lose;
        s_ring.dropped += lose;
    }
    for (size_t i = 0u; i < length; i++)
    {
        s_ring.data[(s_ring.start + s_ring.used + (uint32_t)i) % RING_BYTES] = text[i];
    }
    s_ring.used += (uint32_t)length;
    s_ring.check = check_of(&s_ring);
}

#if RP2350PC_USB_KEYBOARD
/* The oldest bytes are on the stick now. While writing, new lines only drop themselves
   (ring_put), so start and used still describe the bytes that were written. */
static void ring_drop_written(uint32_t length)
{
    s_ring.start = (s_ring.start + length) % RING_BYTES;
    s_ring.used -= length;
    s_ring.check = check_of(&s_ring);
}
#endif

void debug_log_init(void)
{
    const bool kept = ring_is_valid(&s_ring);

    if (!kept)
    {
        memset(&s_ring, 0, sizeof s_ring);
        s_ring.magic = RING_MAGIC;
        s_ring.check = check_of(&s_ring);
    }
    debug_log_set_level(LOG_CAT_COUNT, LOG_DEBUG);
    if (kept && (s_ring.used > 0u))
    {
        LOG(LOG_CAT_MAIN, LOG_INFO, "log: %u bytes above are from before the restart",
            (unsigned)s_ring.used);
    }
    LOG(LOG_CAT_MAIN, LOG_INFO, "log: start");
}

bool debug_log_is_enabled(LogCategory category, LogLevel level)
{
    return ((unsigned)category < (unsigned)LOG_CAT_COUNT) &&
           ((unsigned)level <= (unsigned)s_level[category]);
}

void debug_log_set_level(LogCategory category, LogLevel level)
{
    for (unsigned c = 0u; c < (unsigned)LOG_CAT_COUNT; c++)
    {
        if ((category == LOG_CAT_COUNT) || (c == (unsigned)category))
        {
            s_level[c] = (uint8_t)level;
        }
    }
}

LogLevel debug_log_level(LogCategory category)
{
    return ((unsigned)category < (unsigned)LOG_CAT_COUNT) ? (LogLevel)s_level[category]
                                                          : LOG_ERROR;
}

/* The last lines, for the F12 Debug log page (Ronny, 9 December 2026): written by
   debug_log_write on core 0 only (core 1 runs the video and logs nothing), read on core 0. */
static char s_recent[DEBUG_LOG_RECENT][DEBUG_LOG_RECENT_LEN + 1u];
static unsigned s_recent_next;

static void recent_put(const char *line, size_t length)
{
    char *const to = s_recent[s_recent_next % DEBUG_LOG_RECENT];

    while ((length > 0u) && (*line == ' ')) /* the time is right-aligned: no lead spaces */
    {
        line++;
        length--;
    }
    length = (length > DEBUG_LOG_RECENT_LEN) ? DEBUG_LOG_RECENT_LEN : length;
    memcpy(to, line, length);
    to[length] = '\0';
    s_recent_next++;
}

int debug_log_recent(const char *lines[DEBUG_LOG_RECENT])
{
    const unsigned count = (s_recent_next < DEBUG_LOG_RECENT) ? s_recent_next : DEBUG_LOG_RECENT;

    for (unsigned i = 0u; i < count; i++)
    {
        lines[i] = s_recent[(s_recent_next - count + i) % DEBUG_LOG_RECENT];
    }
    return (int)count;
}

void debug_log_uart(bool on)
{
    s_uart_on = on;
    if (on)
    {
        stdio_set_driver_enabled(&stdio_uart, false); /* printf: RTT only from here */
    }
    else
    {
        s_uart_tail = s_uart_head; /* the port has another user: nothing more goes there */
    }
}

/* A line for the serial log port; one that does not fit is left out (LOG.TXT has it). */
static void uart_put(const char *line, size_t length)
{
    if (!s_uart_on || ((UART_BYTES - (s_uart_head - s_uart_tail)) < length))
    {
        return;
    }
    for (size_t i = 0u; i < length; i++)
    {
        s_uart[s_uart_head % UART_BYTES] = line[i];
        s_uart_head++;
    }
}

/* What the port has room for now, never waiting. */
static void uart_send(void)
{
    while (s_uart_on && (s_uart_head != s_uart_tail) && uart_is_writable(uart_default))
    {
        uart_putc_raw(uart_default, s_uart[s_uart_tail % UART_BYTES]);
        s_uart_tail++;
    }
}

void debug_log_write(LogCategory category, LogLevel level, const char *format, ...)
{
    char line[LINE_BYTES];
    const uint32_t now_ms = to_ms_since_boot(get_absolute_time());
    int length = snprintf(line, sizeof line, "%6lu.%03lu %-5s %c ", (unsigned long)(now_ms / 1000u),
                          (unsigned long)(now_ms % 1000u), k_category_names[category],
                          k_level_letters[level]);

    if ((length < 0) || ((size_t)length >= sizeof line))
    {
        return;
    }
    va_list args;

    va_start(args, format);
    const int text = vsnprintf(&line[length], sizeof line - (size_t)length, format, args);
    va_end(args);
    if (text < 0)
    {
        return;
    }
    length += text;
    if ((size_t)length > (sizeof line - 2u)) /* a cut line is still useful: keep room for \n */
    {
        length = (int)(sizeof line - 2u);
    }
    line[length] = '\n';
    line[length + 1] = '\0';
    printf("%s", line); /* stdio: RTT, and UART0 until debug_log_uart takes it over */
    uart_put(line, (size_t)length + 1u);
    ring_put(line, (size_t)length + 1u);
    recent_put(line, (size_t)length);
    if (s_sink != NULL)
    {
        s_sink(line, (size_t)length);
    }
}

void debug_log_set_sink(DebugLogSink sink)
{
    s_sink = sink;
}

unsigned debug_log_dropped(void)
{
    return (unsigned)s_ring.dropped;
}

void debug_log_poll(unsigned now_ms)
{
    uart_send();
#if RP2350PC_USB_KEYBOARD
    if ((now_ms < s_next_flush_ms) || (s_ring.used == 0u) || !usb_storage_is_ready())
    {
        return;
    }
    s_next_flush_ms = now_ms + FLUSH_MS;
    /* What is in the ring now; lines added while the stick is written wait for the next time. */
    const uint32_t start = s_ring.start;
    const uint32_t used = s_ring.used;
    const uint32_t first = ((start + used) <= RING_BYTES) ? used : (RING_BYTES - start);

    s_flushing = true;
    /* Into the PSRAM queue, which writes LOG.TXT only while the line is quiet (file_queue.h):
       a write to the card here held the main loop and bytes of the line were lost (Ronny,
       12 December 2026). LOG.TXT grew to 30 MB on the card (Ronny, 11 December 2026): over
       LOG_MAX_BYTES it becomes LOG.OLD and a new one starts, so at most twice that is kept.
       Lines in the queue are lost by a crash; those still in this ring are not. */
    if (file_queue_add("LOG.TXT", "LOG.OLD", LOG_MAX_BYTES, &s_ring.data[start], first) == 0)
    {
        ring_drop_written(first);
        if ((first < used) &&
            (file_queue_add("LOG.TXT", "LOG.OLD", LOG_MAX_BYTES, s_ring.data, used - first) == 0))
        {
            ring_drop_written(used - first);
        }
    }
    s_flushing = false;
#else
    (void)now_ms; /* no USB host in the USB serial build: no stick */
#endif
}

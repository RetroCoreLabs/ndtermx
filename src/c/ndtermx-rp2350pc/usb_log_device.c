/*
 * usb_log_device.c - the log to the PC over USB-PGM1, confirmed line by line
 * (usb_log_device.h). TinyUSB's CDC device class; the descriptors follow the pico-sdk's own USB
 * serial (pico_stdio_usb/stdio_usb_descriptors.c of pico-sdk 2.3.1): the Raspberry Pi vendor id
 * 0x2E8A, product 0x0009, one CDC interface with an interface association.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "usb_log_device.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico/bootrom.h"
#include "pico/time.h"
#include "pico/unique_id.h"
#include "tusb.h"

#define RING_BYTES   8192u /* lines kept until confirmed */
#define LINE_MAX     200u  /* "L <number> " and a log line (debug_log.c: 160) */
#define ANSWER_MAX   96u /* "! type ..." lines too (main.c run_command) */
#define RESET_BAUD   1200u /* the pico-sdk's PICO_STDIO_USB_RESET_MAGIC_BAUD_RATE */

/* Descriptor numbers. */
enum
{
    STR_LANGUAGE,
    STR_MANUFACTURER,
    STR_PRODUCT,
    STR_SERIAL,
    STR_CDC,
    STR_COUNT
};
#define ITF_CDC      0u
#define ITF_COUNT    2u /* CDC is two interfaces: control and data */
#define EP_NOTIFY    0x81u
#define EP_OUT       0x02u
#define EP_IN        0x82u
#define EP_SIZE      64u
#define CONFIG_BYTES (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)

static const tusb_desc_device_t k_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200u,
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x2E8Au,
    .idProduct = 0x0009u,
    .bcdDevice = 0x0100u,
    .iManufacturer = STR_MANUFACTURER,
    .iProduct = STR_PRODUCT,
    .iSerialNumber = STR_SERIAL,
    .bNumConfigurations = 1u,
};

static const uint8_t k_config[CONFIG_BYTES] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_COUNT, 0, CONFIG_BYTES, 0, 250),
    TUD_CDC_DESCRIPTOR(ITF_CDC, STR_CDC, EP_NOTIFY, 8, EP_OUT, EP_IN, EP_SIZE),
};

/* The kept lines, each "L <number> <text>\n", oldest first from s_start. */
static char s_ring[RING_BYTES];
static uint32_t s_start;     /* offset of the oldest kept line */
static uint32_t s_used;      /* bytes kept */
static uint32_t s_sent;      /* bytes of the kept ones sent since the last (re)send began */
static uint32_t s_count;     /* lines kept */
static uint32_t s_first;     /* number of the oldest kept line */
static uint32_t s_next = 1u; /* number of the next line */
static uint32_t s_last_progress_ms;
static char s_answer[ANSWER_MAX];
static size_t s_answer_used;
static bool s_running;
static bool s_had_pc;

static char ring_at(uint32_t i)
{
    return s_ring[(s_start + i) % RING_BYTES];
}

/* The oldest kept line goes. */
static void drop_oldest(void)
{
    uint32_t n = 0u;

    while ((n < s_used) && (ring_at(n) != '\n'))
    {
        n++;
    }
    n = (n < s_used) ? (n + 1u) : s_used;
    s_start = (s_start + n) % RING_BYTES;
    s_used -= n;
    s_sent = (s_sent > n) ? (s_sent - n) : 0u;
    s_count--;
    s_first++;
}

void usb_log_device_put(const char *line, size_t length)
{
    char text[LINE_MAX];
    int n = snprintf(text, sizeof text, "L %lu %.*s", (unsigned long)s_next,
                     (int)((length < LINE_MAX) ? length : LINE_MAX), line);

    if (n < 0)
    {
        return;
    }
    n = ((size_t)n >= (sizeof text - 1u)) ? (int)(sizeof text - 2u) : n; /* a cut line still helps */
    text[n] = '\n';
    n++;
    while ((s_count > 0u) && ((RING_BYTES - s_used) < (uint32_t)n))
    {
        drop_oldest(); /* lost on the board: the PC sees a gap in the numbers */
    }
    if (s_count == 0u)
    {
        s_first = s_next;
    }
    for (int i = 0; i < n; i++)
    {
        s_ring[(s_start + s_used + (uint32_t)i) % RING_BYTES] = text[i];
    }
    s_used += (uint32_t)n;
    s_count++;
    s_next++;
}

/* A command from the PC ("! <text>", as a shell escape; Ronny, 10 December 2026), kept until main.c takes it; one at a time. */
static char s_command[ANSWER_MAX];
static bool s_has_command;

bool usb_log_device_take_command(char *out, size_t cap)
{
    if (!s_has_command || (out == NULL) || (cap == 0u))
    {
        return false;
    }
    (void)snprintf(out, cap, "%s", s_command);
    s_has_command = false;
    return true;
}

/* "A <number>": every line up to number has arrived. "! <text>": a command (main.c). */
static void take_answer(void)
{
    char *end = NULL;

    if ((s_answer[0] == '!') && !s_has_command)
    {
        const char *text = &s_answer[1];

        while (*text == ' ')
        {
            text++;
        }
        (void)snprintf(s_command, sizeof s_command, "%s", text);
        s_has_command = true;
        return;
    }
    const unsigned long number = strtoul(&s_answer[1], &end, 10);

    if ((s_answer[0] != 'A') || (end == &s_answer[1]))
    {
        return;
    }
    while ((s_count > 0u) && (s_first <= number))
    {
        drop_oldest();
    }
    s_last_progress_ms = to_ms_since_boot(get_absolute_time());
}

/* Raw mode (usb_log_device_raw): the port is a plain byte line for a while, for a Kermit
   transfer with the PC (Ronny, 11 December 2026). Log lines are kept, not sent, meanwhile. */
static UsbLogRawFn s_raw_rx;
static void *s_raw_ctx;

void usb_log_device_raw(UsbLogRawFn rx, void *context)
{
    s_raw_rx = rx;
    s_raw_ctx = context;
    s_sent = 0u; /* back from raw: the kept lines go again, the PC confirms them anew */
}

void usb_log_device_raw_write(const uint8_t *bytes, size_t length)
{
    size_t done = 0u;
    const uint32_t start_ms = to_ms_since_boot(get_absolute_time());

    /* A packet is under 100 bytes and the PC reads at once; the wait is short. 500 ms is a
       choice: a PC program that stopped reading must not hang the board. */
    while ((done < length) && s_running &&
           ((to_ms_since_boot(get_absolute_time()) - start_ms) < 500u))
    {
        const uint32_t room = tud_cdc_write_available();

        if (room == 0u)
        {
            tud_task();
            continue;
        }
        const size_t step = ((length - done) < room) ? (length - done) : room;

        done += tud_cdc_write(&bytes[done], (uint32_t)step);
        (void)tud_cdc_write_flush();
    }
}

static void read_raw(void)
{
    uint8_t data[64];

    while (tud_cdc_available() > 0u)
    {
        const uint32_t n = tud_cdc_read(data, sizeof data);

        if (n == 0u)
        {
            return;
        }
        s_raw_rx(s_raw_ctx, data, n);
        if (s_raw_rx == NULL)
        {
            return; /* the callback ended raw mode: the rest is answers and commands again */
        }
    }
}

static void read_answers(void)
{
    char c = 0;

    while (tud_cdc_available() > 0u)
    {
        if (tud_cdc_read(&c, 1u) != 1u)
        {
            return;
        }
        if (c == '\n')
        {
            s_answer[s_answer_used] = '\0';
            take_answer();
            s_answer_used = 0u;
        }
        else if ((c != '\r') && (s_answer_used < (ANSWER_MAX - 1u)))
        {
            s_answer[s_answer_used] = c;
            s_answer_used++;
        }
    }
}

/* Unsent kept bytes into TinyUSB's send buffer, as far as it has room. */
static void send_kept(void)
{
    while (s_sent < s_used)
    {
        const uint32_t room = tud_cdc_write_available();

        if (room == 0u)
        {
            break;
        }
        const uint32_t at = (s_start + s_sent) % RING_BYTES;
        uint32_t n = s_used - s_sent;

        n = (n > (RING_BYTES - at)) ? (RING_BYTES - at) : n; /* to the end of the ring first */
        n = (n > room) ? room : n;
        n = tud_cdc_write(&s_ring[at], n);
        s_sent += n;
        if (n == 0u)
        {
            break;
        }
    }
    (void)tud_cdc_write_flush(); /* what did not go now goes with the next call */
}

void usb_log_device_start(void)
{
    const tusb_rhport_init_t device = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO};

    s_running = tusb_init(BOARD_TUD_RHPORT, &device);
}

void usb_log_device_poll(uint32_t now_ms)
{
    if (!s_running)
    {
        return;
    }
    tud_task();
    if (!tud_mounted() || !tud_cdc_connected())
    {
        return; /* no PC program has the port open: keep the lines */
    }
    s_had_pc = true;
    if (s_raw_rx != NULL)
    {
        read_raw();
        return; /* no log lines while the port carries a transfer */
    }
    read_answers();
    if ((s_count > 0u) && (s_sent >= s_used) &&
        ((now_ms - s_last_progress_ms) > USB_LOG_RESEND_MS))
    {
        s_sent = 0u; /* sent, not confirmed: again */
        s_last_progress_ms = now_ms;
    }
    send_kept();
}

bool usb_log_device_has_pc(void)
{
    return s_running && (s_had_pc || tud_mounted());
}

uint32_t usb_log_device_unconfirmed(void)
{
    return s_count;
}

void usb_log_device_stop(void)
{
    if (s_running)
    {
        (void)tusb_deinit(BOARD_TUD_RHPORT);
        s_running = false;
    }
}

/* The 1200 baud reset: the PC opens the port at 1200 baud and the board goes to its boot
   loader, as with the pico-sdk's USB serial (docs/c/rp2350pc/flashing.md). */
void tud_cdc_line_coding_cb(uint8_t itf, const cdc_line_coding_t *coding)
{
    (void)itf;
    if (coding->bit_rate == RESET_BAUD)
    {
        reset_usb_boot(0u, 0u);
    }
}

const uint8_t *tud_descriptor_device_cb(void)
{
    return (const uint8_t *)&k_device;
}

const uint8_t *tud_descriptor_configuration_cb(uint8_t index)
{
    (void)index;
    return k_config;
}

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    static uint16_t s_text[32];
    static char s_serial[(2u * PICO_UNIQUE_BOARD_ID_SIZE_BYTES) + 1u];
    static const char *const k_strings[STR_COUNT] = {
        [STR_MANUFACTURER] = "Raspberry Pi",
        [STR_PRODUCT] = "RP2350pc ndtermx log",
        [STR_SERIAL] = s_serial,
        [STR_CDC] = "ndtermx log",
    };
    size_t length = 0u;

    (void)langid;
    if (index == STR_LANGUAGE)
    {
        s_text[1] = 0x0409u; /* English (US) */
        length = 1u;
    }
    else
    {
        if (index >= STR_COUNT)
        {
            return NULL;
        }
        if (s_serial[0] == '\0')
        {
            pico_get_unique_board_id_string(s_serial, sizeof s_serial);
        }
        const char *const text = k_strings[index];

        for (length = 0u; (length < 31u) && (text[length] != '\0'); length++)
        {
            s_text[1u + length] = (uint8_t)text[length];
        }
    }
    s_text[0] = (uint16_t)((TUSB_DESC_STRING << 8u) | ((2u * length) + 2u));
    return s_text;
}

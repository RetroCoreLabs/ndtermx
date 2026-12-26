/*
 * app_host_rp2350pc.c - app_host.h for the RP2350pc board: the settings as the text of
 * settings_write (the same "name = value" lines as ndterm.ini on the PC), kept in flash
 * (flash_store.c). No files, so no --feed; no network, so no MCP server.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "app_host.h"

#include <stdio.h>
#include <string.h>

#include "debug_log.h"
#include "flash_store.h"
#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
#include "file_queue.h"
#include "usb_storage.h"
#endif
#if RP2350PC_USB_KEYBOARD
#include "usb_serial.h"
#endif

/* The settings text, out of the stack (SETTINGS_TEXT_MAX is 8 KB). */
static char s_text[SETTINGS_TEXT_MAX + 1u];

_Static_assert(SETTINGS_TEXT_MAX <= FLASH_STORE_TEXT_MAX, "the settings fit the flash area");

void app_host_settings_load(App *app, AppSettings *settings, char *error, size_t cap)
{
    const int length = flash_store_load(s_text, sizeof s_text);

    (void)snprintf(app->settings_file, sizeof app->settings_file, "flash");
    if (length < 0)
    {
        (void)snprintf(error, cap, "the settings in flash are too long: not read");
        return;
    }
    if (length == 0)
    {
        return; /* nothing kept yet: the defaults stay */
    }
    /* bad lines left out, and named in error */
    (void)settings_parse(settings, s_text, "flash", error, cap);
    LOG(LOG_CAT_MAIN, LOG_INFO, "settings: %d bytes read from flash", length);
}

/* The names of serial_rp2350pc.c: uext1, uext2 (or its older name uart1), usb, usb1, usb2. */
void app_host_file_list(App *app)
{
    (void)app; /* main.c lists the drive when the Files page opens (files_refresh) */
}

void app_host_file_action(App *app)
{
    if (app != NULL)
    {
        app->file_wanted = true; /* main.c files_act does it */
    }
}

int app_host_file_save(App *app, const char *name, const uint8_t *data, size_t length)
{
    (void)app;
#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
    /* the top folder of the drive in use (stick first, usb_storage.h) */
    if ((name == NULL) || (usb_storage_create(name) != 0))
    {
        return -1;
    }
    const int wrote = usb_storage_write(data, length);

    return ((usb_storage_close() == 0) && (wrote == 0)) ? 0 : -1;
#else
    (void)name;
    (void)data;
    (void)length;
    return -1;
#endif
}

void app_host_clock(const App *app, char *out, size_t cap)
{
    /* the board keeps no time of day (no clock is set at start): the time since the start,
       from the clock of app_tick */
    const unsigned seconds = (app != NULL) ? (unsigned)(app->now_ms / 1000u) : 0u;

    if ((out == NULL) || (cap == 0u))
    {
        return;
    }
    (void)snprintf(out, cap, "%02u:%02u:%02u", (seconds / 3600u) % 100u, (seconds / 60u) % 60u,
                   seconds % 60u);
}

void app_host_line_name(const char *host, char *out, size_t cap)
{
    if ((out == NULL) || (cap == 0u))
    {
        return;
    }
    if (host == NULL)
    {
        out[0] = '\0';
        return;
    }
    if (strcmp(host, "uext1") == 0)
    {
        (void)snprintf(out, cap, "UEXT1");
        return;
    }
    if ((strcmp(host, "uext2") == 0) || (strcmp(host, "uart1") == 0))
    {
        (void)snprintf(out, cap, "UEXT2");
        return;
    }
    if (strncmp(host, "usb", 3u) != 0)
    {
        (void)snprintf(out, cap, "%s", host);
        return;
    }
#if RP2350PC_USB_KEYBOARD
    /* The chip of the adapter (usb_serial_list: "FTDI", "CH340", "CP210x", ...). usbN is CDC
       index N-1 and "usb" the first one mounted, as usb_serial_choose picks them. */
    UsbSerialPort ports[USB_SERIAL_MAX];
    const int count = usb_serial_list(ports);
    const int want = ((host[3] >= '1') && (host[3] <= '9')) ? (host[3] - '1') : -1;

    for (int i = 0; i < count; i++)
    {
        if ((want < 0) || ((int)ports[i].index == want))
        {
            (void)snprintf(out, cap, "USB %s", ports[i].name);
            return;
        }
    }
    (void)snprintf(out, cap, "USB none"); /* the line is open, no adapter is plugged in */
#else
    (void)snprintf(out, cap, "USB");
#endif
}

int app_host_settings_save(App *app, const AppSettings *settings)
{
    (void)app;
    const int length = settings_write(settings, s_text, sizeof s_text);

    if ((length < 0) || (flash_store_save(s_text, (size_t)length) != 0))
    {
        LOG(LOG_CAT_MAIN, LOG_ERROR, "settings: not kept in flash");
        return -1;
    }
    LOG(LOG_CAT_MAIN, LOG_INFO, "settings: kept in flash, %d bytes", length);
    return 0;
}

int app_host_data_log(App *app, const char *text, size_t length)
{
    (void)app;
#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
    /* DATA.LOG on the stick or card, through the PSRAM queue that writes only while the line
       is quiet (file_queue.h; Ronny, 12 December 2026) */
    return file_queue_add("DATA.LOG", NULL, 0u, text, length);
#else
    (void)text;
    (void)length;
    return -1;
#endif
}

int app_host_opcom_log(App *app, const char *text, size_t length)
{
    (void)app;
#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
    /* OPCOM.LOG on the stick or card, through the same PSRAM queue as DATA.LOG: the name is
       kept by pointer, so it is the literal (file_queue.h) */
    return file_queue_add(OPCOM_TOOL_LOG_FILE, NULL, 0u, text, length);
#else
    (void)text;
    (void)length;
    return -1;
#endif
}

int app_host_feed(App *app, const char *path, char *error, size_t cap)
{
    (void)app;
    (void)snprintf(error, cap, "--feed %s: the board has no files", path);
    return -1;
}

int app_host_start(App *app, const AppOptions *options, char *error, size_t cap)
{
    (void)app;
    (void)options;
    (void)error;
    (void)cap;
    return 0; /* nothing besides the terminal: no MCP server without a network */
}

void app_host_poll(App *app, uint64_t now_ms)
{
    (void)app;
    (void)now_ms;
}

int app_host_mcp_port(const App *app)
{
    (void)app;
    return 0;
}

void app_host_stop(App *app)
{
    (void)app;
}

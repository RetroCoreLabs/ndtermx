/*
 * usb_devices.c - the list of usb_devices.h.
 *
 * The list is written only by TinyUSB callbacks, inside the USB interrupt with its lock held
 * (usb_host_task.h). The functions the main loop calls (usb_devices_count, _present, _report)
 * take that lock while they read it, so they never see a device half written.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "usb_devices.h"

#include <stdio.h>
#include <string.h>

#include "icons.h"
#include "usb_host_task.h"
#include "tusb.h"

typedef struct
{
    bool used;
    uint8_t address;
    uint16_t vid;
    uint16_t pid;
    unsigned kinds; /* UsbKind bits */
    char maker[24];   /* the device's own strings; empty: not given (yet) */
    char product[33];
} Device;

static Device s_devices[USB_DEVICES_MAX];

static Device *find(uint8_t address)
{
    for (int i = 0; i < USB_DEVICES_MAX; i++)
    {
        if (s_devices[i].used && (s_devices[i].address == address))
        {
            return &s_devices[i];
        }
    }
    return NULL;
}

void usb_devices_came(uint8_t address)
{
    Device *d = find(address);

    if (d != NULL)
    {
        /* already marked by its class driver, which TinyUSB calls before tuh_mount_cb: keep
           the kinds (wiping them here hid every status bar icon, 9 December 2026) */
        (void)tuh_vid_pid_get(address, &d->vid, &d->pid);
        return;
    }
    for (int i = 0; (d == NULL) && (i < USB_DEVICES_MAX); i++)
    {
        d = s_devices[i].used ? NULL : &s_devices[i];
    }
    if (d == NULL)
    {
        return; /* more than USB_DEVICES_MAX: the rest are not listed */
    }
    *d = (Device){.used = true, .address = address};
    (void)tuh_vid_pid_get(address, &d->vid, &d->pid);
}

void usb_devices_went(uint8_t address)
{
    Device *const d = find(address);

    if (d != NULL)
    {
        d->used = false;
    }
}

void usb_devices_mark(uint8_t address, UsbKind kind)
{
    Device *d = find(address);

    if (d == NULL)
    {
        /* the class driver can call before tuh_mount_cb (TinyUSB mounts interfaces first) */
        usb_devices_came(address);
        d = find(address);
    }
    if (d != NULL)
    {
        d->kinds |= (unsigned)kind;
    }
}

void usb_devices_name(uint8_t address, const char *maker, const char *product)
{
    Device *const d = find(address);

    if ((d != NULL) && (maker != NULL) && (product != NULL))
    {
        (void)snprintf(d->maker, sizeof d->maker, "%s", maker);
        (void)snprintf(d->product, sizeof d->product, "%s", product);
    }
}

static int count_devices(void)
{
    int n = 0;

    for (int i = 0; i < USB_DEVICES_MAX; i++)
    {
        n += s_devices[i].used ? 1 : 0;
    }
    return n;
}

bool usb_devices_has(uint8_t address, UsbKind kind)
{
    const Device *const d = find(address);

    return (d != NULL) && ((d->kinds & (unsigned)kind) != 0u);
}

static bool is_present(UsbKind kind)
{
    for (int i = 0; i < USB_DEVICES_MAX; i++)
    {
        if (s_devices[i].used && ((s_devices[i].kinds & (unsigned)kind) != 0u))
        {
            return true;
        }
    }
    return false;
}

/* Add a line when there is room. */
static void add(char lines[USB_DEVICES_LINES][USB_DEVICES_LINE_LEN + 1u], int *count,
                const char *text)
{
    if (*count < USB_DEVICES_LINES)
    {
        (void)snprintf(lines[*count], USB_DEVICES_LINE_LEN + 1u, "%s", text);
        (*count)++;
    }
}

static int make_report(char lines[USB_DEVICES_LINES][USB_DEVICES_LINE_LEN + 1u])
{
    static const struct
    {
        unsigned kind; /* 0: devices with no kind (the hub, others) */
        const char *icon;
        const char *name;
    } k_groups[] = {
        {USB_KIND_KEYBOARD, ICON_KEYBOARD_UTF8, "Keyboards"},
        {USB_KIND_MOUSE, ICON_MOUSE_UTF8, "Mice"},
        {USB_KIND_STICK, ICON_STICK_UTF8, "Memory sticks"},
        {USB_KIND_SERIAL, ICON_SERIAL_UTF8, "Serial adapters"},
        {USB_KIND_OTHER_HID, " ", "Other HID"},
        {0u, " ", "Other devices (the hub among them)"},
    };
    int count = 0;
    char line[USB_DEVICES_LINE_LEN + 1u];

    for (size_t g = 0u; g < (sizeof k_groups / sizeof k_groups[0]); g++)
    {
        bool heading = false;

        for (int i = 0; i < USB_DEVICES_MAX; i++)
        {
            const Device *const d = &s_devices[i];
            /* under each real kind it has (a receiver with keyboard and mouse is under both:
               Ronny, 10 December 2026, "grouped under Keyboards"); under Other HID only when it
               is nothing else (a keyboard's second HID interface for media keys was listed as
               "a repeat of the keyboard", the same day) */
            const unsigned real = USB_KIND_KEYBOARD | USB_KIND_MOUSE | USB_KIND_STICK |
                                  USB_KIND_SERIAL;
            const unsigned kinds = ((d->kinds & real) != 0u) ? (d->kinds & real) : d->kinds;
            const unsigned first = k_groups[g].kind;
            const bool in = d->used && ((kinds & first) != 0u);

            if (!in)
            {
                continue;
            }
            if (!heading)
            {
                (void)snprintf(line, sizeof line, "%s %s", k_groups[g].icon, k_groups[g].name);
                add(lines, &count, line);
                heading = true;
            }
            (void)snprintf(line, sizeof line, "    address %u  vid %04x  pid %04x  %.16s %.18s",
                           (unsigned)d->address, (unsigned)d->vid, (unsigned)d->pid, d->maker,
                           d->product);
            add(lines, &count, line);
            if ((kinds & ~first) != 0u)
            {
                (void)snprintf(line, sizeof line, "        also:%s%s%s%s",
                               ((kinds & ~first & USB_KIND_KEYBOARD) != 0u) ? " keyboard" : "",
                               ((kinds & ~first & USB_KIND_MOUSE) != 0u) ? " mouse" : "",
                               ((kinds & ~first & USB_KIND_STICK) != 0u) ? " stick" : "",
                               ((kinds & ~first & USB_KIND_SERIAL) != 0u) ? " serial" : "");
                add(lines, &count, line);
            }
        }
    }
    if (count == 0)
    {
        add(lines, &count, "No USB device seen. The PC cable in USB-PGM1 keeps the hub off.");
    }
    return count;
}

int usb_devices_count(void)
{
    usb_host_lock();
    const int n = count_devices();

    usb_host_unlock();
    return n;
}

bool usb_devices_present(UsbKind kind)
{
    usb_host_lock();
    const bool present = is_present(kind);

    usb_host_unlock();
    return present;
}

int usb_devices_report(char lines[USB_DEVICES_LINES][USB_DEVICES_LINE_LEN + 1u])
{
    usb_host_lock();
    const int count = make_report(lines);

    usb_host_unlock();
    return count;
}

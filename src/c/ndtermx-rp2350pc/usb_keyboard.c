/*
 * usb_keyboard.c - USB keyboards through TinyUSB host mode, as KeyEvents.
 *
 * Keyboards are read in the boot protocol, TinyUSB's default (hid_host.c): 8 bytes, the
 * modifier byte, a reserved byte and up to 6 usages of keys held (HID 1.11, appendix B.1). A
 * key is "pressed" when its usage is in a report and was not in the one before.
 *
 * The tuh_* callbacks here run inside the USB interrupt (usb_host_task.h): they fill the tables
 * of this file and pass keys, mouse reports and log lines on to handlers that only queue them.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "usb_keyboard.h"
#include "hid_mouse.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "pc_layout.h"
#include "retroterm/rt_keys.h"
#include "usb_devices.h"
#include "usb_host_task.h"
#include "tusb.h"
#include "win_key.h"

#define BOOT_REPORT_BYTES 8u
#define BOOT_KEYS         6u
#define USAGE_LEFT_GUI    0xE3u /* HID Usage Tables 1.4, chapter 10 */
#define MAX_KEYBOARDS     4u

typedef struct
{
    bool used;
    uint8_t address;
    uint8_t instance;
    uint8_t last[BOOT_KEYS];
    WinKey win;
} Keyboard;

static Keyboard s_keyboards[MAX_KEYBOARDS];
static PcLayout s_setting = PC_LAYOUT_AUTO; /* usb_keyboard_set_layout */
static PcLayout s_country = PC_LAYOUT_AUTO; /* from the last keyboard's HID country code */
static uint8_t s_config[256];              /* its configuration descriptor, read once */
static uint8_t s_waiting[8];               /* new devices still to be asked (ask_next) */
static int s_waiting_count;

static void ask_next(void);
static UsbKeyboardHandler s_handler;
static UsbMouseHandler s_mouse;
static void *s_mouse_context;
/* Mice by USB address and HID instance (boot protocol: TinyUSB's default, hid_host.c) */
#define MAX_MICE 2u
static struct
{
    bool used;
    uint8_t address;
    uint8_t instance;
    HidMouseLayout layout; /* from its report descriptor, else the boot layout (hid_mouse.h) */
} s_mice[MAX_MICE];
static void *s_context;
static UsbKeyboardLog s_log;
static void *s_log_context;

/* A line about USB to the log, if there is one. */
static void say(const char *format, unsigned a, unsigned b, unsigned c)
{
    char line[128];

    if (s_log != NULL)
    {
        (void)snprintf(line, sizeof line, format, a, b, c); /* a cut line is still useful */
        s_log(line, s_log_context);
    }
}

void usb_keyboard_set_mouse(UsbMouseHandler handler, void *context)
{
    s_mouse = handler;
    s_mouse_context = context;
}

void usb_keyboard_set_log(UsbKeyboardLog log, void *context)
{
    s_log = log;
    s_log_context = context;
}

/* Any device, the hub too (TinyUSB usbh.c callbacks). */
void tuh_mount_cb(uint8_t address)
{
    uint16_t vid = 0u;
    uint16_t pid = 0u;

    (void)tuh_vid_pid_get(address, &vid, &pid);
    say("usb: device %u came, vid %04x pid %04x", address, vid, pid);
    usb_devices_came(address);
    if (s_waiting_count < (int)sizeof s_waiting)
    {
        s_waiting[s_waiting_count++] = address;
    }
    ask_next();
}

void tuh_umount_cb(uint8_t address)
{
    say("usb: device %u went", address, 0u, 0u);
    usb_devices_went(address);
}

// clang-format off
/* US layout, HID usages 0x04 to 0x38 (HID Usage Tables 1.4, chapter 10): the character without
 * and with SHIFT; 0 for a usage handled by k_special. */
static const char k_us[0x39][2] = {
    [0x04] = {'a', 'A'}, [0x05] = {'b', 'B'}, [0x06] = {'c', 'C'}, [0x07] = {'d', 'D'},
    [0x08] = {'e', 'E'}, [0x09] = {'f', 'F'}, [0x0A] = {'g', 'G'}, [0x0B] = {'h', 'H'},
    [0x0C] = {'i', 'I'}, [0x0D] = {'j', 'J'}, [0x0E] = {'k', 'K'}, [0x0F] = {'l', 'L'},
    [0x10] = {'m', 'M'}, [0x11] = {'n', 'N'}, [0x12] = {'o', 'O'}, [0x13] = {'p', 'P'},
    [0x14] = {'q', 'Q'}, [0x15] = {'r', 'R'}, [0x16] = {'s', 'S'}, [0x17] = {'t', 'T'},
    [0x18] = {'u', 'U'}, [0x19] = {'v', 'V'}, [0x1A] = {'w', 'W'}, [0x1B] = {'x', 'X'},
    [0x1C] = {'y', 'Y'}, [0x1D] = {'z', 'Z'},
    [0x1E] = {'1', '!'}, [0x1F] = {'2', '@'}, [0x20] = {'3', '#'}, [0x21] = {'4', '$'},
    [0x22] = {'5', '%'}, [0x23] = {'6', '^'}, [0x24] = {'7', '&'}, [0x25] = {'8', '*'},
    [0x26] = {'9', '('}, [0x27] = {'0', ')'},
    [0x2D] = {'-', '_'}, [0x2E] = {'=', '+'}, [0x2F] = {'[', '{'}, [0x30] = {']', '}'},
    [0x31] = {'\\', '|'}, [0x33] = {';', ':'}, [0x34] = {'\'', '"'}, [0x35] = {'`', '~'},
    [0x36] = {',', '<'}, [0x37] = {'.', '>'}, [0x38] = {'/', '?'},
};

/* Keys that are not characters, by HID usage (HID Usage Tables 1.4, chapter 10), as RT_HOST_
 * codes (rt_keys.h). */
static const struct
{
    uint8_t usage;
    uint16_t host;
} k_special[] = {
    {0x28, RT_HOST_RETURN},   {0x29, RT_HOST_ESCAPE},   {0x2A, RT_HOST_BACKSPACE},
    {0x2B, RT_HOST_TAB},      {0x2C, RT_HOST_SPACE},    {0x39, RT_HOST_CAPS},
    {0x46, RT_HOST_PRINT},    {0x49, RT_HOST_INSERT},   {0x4A, RT_HOST_HOME},
    {0x4B, RT_HOST_PAGEUP},   {0x4C, RT_HOST_DELETE},   {0x4D, RT_HOST_END},
    {0x4E, RT_HOST_PAGEDOWN}, {0x4F, RT_HOST_RIGHT},    {0x50, RT_HOST_LEFT},
    {0x51, RT_HOST_DOWN},     {0x52, RT_HOST_UP},       {0x54, RT_HOST_PAD_DIVIDE},
    {0x55, RT_HOST_PAD_MULTIPLY}, {0x56, RT_HOST_PAD_MINUS}, {0x57, RT_HOST_PAD_PLUS},
    {0x58, RT_HOST_PAD_ENTER}, {0x63, RT_HOST_PAD_PERIOD},
};
// clang-format on

/* RT_MOD_ bits from the boot report's modifier byte (left and right the same). */
static unsigned mods_of(uint8_t modifiers)
{
    const unsigned both = (unsigned)(modifiers | (modifiers >> 4u)) & 0x0Fu;
    unsigned mods = 0u;

    mods |= ((both & 0x01u) != 0u) ? (unsigned)RT_MOD_CTRL : 0u;
    mods |= ((both & 0x02u) != 0u) ? (unsigned)RT_MOD_SHIFT : 0u;
    mods |= ((both & 0x04u) != 0u) ? (unsigned)RT_MOD_ALT : 0u;
    mods |= ((both & 0x08u) != 0u) ? (unsigned)RT_MOD_META : 0u;
    return mods;
}

bool usb_keyboard_event(uint8_t usage, uint8_t modifiers, KeyEvent *event)
{
    const unsigned mods = mods_of(modifiers);

    if (event == NULL)
    {
        return false;
    }
    memset(event, 0, sizeof *event);
    event->mods = mods;
    for (size_t i = 0u; i < (sizeof k_special / sizeof k_special[0]); i++)
    {
        if (k_special[i].usage == usage)
        {
            event->kind = KEY_EVENT_KEY;
            event->host = (int)k_special[i].host;
            return true;
        }
    }
    if ((usage >= 0x3Au) && (usage <= 0x45u)) /* F1 to F12 */
    {
        event->kind = KEY_EVENT_KEY;
        event->host = RT_HOST_F1 + (int)(usage - 0x3Au);
        return true;
    }
    if ((usage >= 0x59u) && (usage <= 0x62u)) /* keypad 1 to 9, then 0 */
    {
        event->kind = KEY_EVENT_KEY;
        event->host = RT_HOST_PAD_0 + ((usage == 0x62u) ? 0 : (int)(usage - 0x58u));
        return true;
    }
    /* AltGr is the right Alt (bit 6); the left Alt stays ALT for the TDV keys */
    const bool altgr = (modifiers & 0x40u) != 0u;
    const bool held = ((mods & ((unsigned)RT_MOD_CTRL | (unsigned)RT_MOD_META)) != 0u) ||
                      ((modifiers & 0x04u) != 0u);
    bool found = false;
    const uint32_t layout_char = pc_layout_char((PcLayout)usb_keyboard_layout(), usage,
                                                (mods & (unsigned)RT_MOD_SHIFT) != 0u, altgr,
                                                &found);

    if (found && (altgr || !held))
    {
        /* a key of the layout (pc_layout.h); with AltGr and no character: nothing */
        if (layout_char == 0u)
        {
            return false;
        }
        event->kind = KEY_EVENT_TEXT;
        event->mods = 0u;
        event->codepoint = layout_char;
        return true;
    }
    if ((usage == 0x64u) && !held)
    {
        /* US: the key left of Z on an ISO keyboard is \ and | (HID Usage Tables 1.4, 0x64) */
        event->kind = KEY_EVENT_TEXT;
        event->codepoint = ((mods & (unsigned)RT_MOD_SHIFT) != 0u) ? '|' : '\\';
        return true;
    }
    if ((usage >= 0x04u) && (usage < 0x39u) && (k_us[usage][0] != 0))
    {
        const char plain = k_us[usage][0];
        const char shifted = k_us[usage][1];

        /* With CTRL, ALT or META a letter or digit is a key (host code: upper case ASCII, as
           keys_in.h), so the shared code can make control codes and ALT keys of it. */
        if ((mods & ((unsigned)RT_MOD_CTRL | (unsigned)RT_MOD_ALT | (unsigned)RT_MOD_META)) != 0u)
        {
            event->kind = KEY_EVENT_KEY;
            event->host = ((plain >= 'a') && (plain <= 'z')) ? (int)shifted : (int)plain;
            return true;
        }
        event->kind = KEY_EVENT_TEXT;
        event->codepoint = (uint32_t)(uint8_t)(((mods & (unsigned)RT_MOD_SHIFT) != 0u) ? shifted
                                                                                       : plain);
        return true;
    }
    return false;
}

static Keyboard *find(uint8_t address, uint8_t instance)
{
    for (size_t i = 0u; i < MAX_KEYBOARDS; i++)
    {
        if (s_keyboards[i].used && (s_keyboards[i].address == address) &&
            (s_keyboards[i].instance == instance))
        {
            return &s_keyboards[i];
        }
    }
    return NULL;
}

void usb_keyboard_set_layout(int setting)
{
    s_setting = ((setting >= (int)PC_LAYOUT_AUTO) && (setting <= (int)PC_LAYOUT_DE))
                    ? (PcLayout)setting
                    : PC_LAYOUT_AUTO;
}

int usb_keyboard_layout(void)
{
    if (s_setting != PC_LAYOUT_AUTO)
    {
        return (int)s_setting;
    }
    return (s_country != PC_LAYOUT_AUTO) ? (int)s_country : (int)PC_LAYOUT_NO;
}

/* Questions to a new device, one after another (TinyUSB runs one control request per device
   at a time): maker, product and serial strings, then for a keyboard its configuration
   descriptor (country code). Devices that come while one is asked wait in s_waiting. */
static uint8_t s_asking;          /* address being asked; 0: none */
static uint16_t s_text[3][33];    /* the three strings as they came: UTF-16, with a header */

static void config_came(tuh_xfer_t *xfer);

/* A string descriptor as ASCII: '?' for any other character. */
static void ascii_of(const uint16_t *desc, char *out, size_t cap)
{
    const size_t chars = ((desc[0] & 0xFFu) >= 2u) ? (((desc[0] & 0xFFu) - 2u) / 2u) : 0u;
    size_t n = 0u;

    for (size_t i = 0u; (i < chars) && (i < 32u) && ((n + 1u) < cap); i++)
    {
        const uint16_t c = desc[1u + i];

        out[n++] = ((c >= 0x20u) && (c < 0x7Fu)) ? (char)c : '?';
    }
    out[n] = '\0';
}

/* The device is asked all: on to the next. */
static void ask_done(void)
{
    s_asking = 0u;
    ask_next();
}

static void string_came(tuh_xfer_t *xfer)
{
    const uintptr_t stage = xfer->user_data; /* 0 maker, 1 product, 2 serial */

    if (xfer->result != XFER_RESULT_SUCCESS)
    {
        s_text[stage][0] = 0u; /* the device has none */
    }
    if (stage == 0u)
    {
        if (!tuh_descriptor_get_product_string(s_asking, 0x0409u, s_text[1], sizeof s_text[1],
                                               string_came, 1u))
        {
            s_text[1][0] = 0u;
            xfer->user_data = 1u;
            string_came(xfer);
        }
        return;
    }
    if (stage == 1u)
    {
        if (!tuh_descriptor_get_serial_string(s_asking, 0x0409u, s_text[2], sizeof s_text[2],
                                              string_came, 2u))
        {
            s_text[2][0] = 0u;
            xfer->user_data = 2u;
            string_came(xfer);
        }
        return;
    }
    char maker[33];
    char product[33];
    char serial[33];
    char line[200];
    static const char *const k_speeds[] = {"full (12 Mbit/s)", "low (1.5 Mbit/s)",
                                           "high (480 Mbit/s)"};
    const unsigned speed = (unsigned)tuh_speed_get(s_asking); /* TUSB_SPEED_FULL 0, LOW 1, HIGH 2 */

    ascii_of(s_text[0], maker, sizeof maker);
    ascii_of(s_text[1], product, sizeof product);
    ascii_of(s_text[2], serial, sizeof serial);
    usb_devices_name(s_asking, maker, product);
    (void)snprintf(line, sizeof line, "usb: device %u: \"%s\" \"%s\" serial \"%s\", speed %s",
                   (unsigned)s_asking, maker, product, serial, (speed < 3u) ? k_speeds[speed] : "?");
    if (s_log != NULL)
    {
        s_log(line, s_log_context);
    }
    if (usb_devices_has(s_asking, USB_KIND_KEYBOARD) &&
        tuh_descriptor_get_configuration(s_asking, 0u, s_config, sizeof s_config, config_came, 0u))
    {
        return; /* config_came goes on */
    }
    ask_done();
}

/* Start on the next waiting device, when none is being asked. */
static void ask_next(void)
{
    while ((s_asking == 0u) && (s_waiting_count > 0))
    {
        s_asking = s_waiting[0];
        s_waiting_count--;
        memmove(&s_waiting[0], &s_waiting[1], (size_t)s_waiting_count);
        memset(s_text, 0, sizeof s_text);
        if (!tuh_descriptor_get_manufacturer_string(s_asking, 0x0409u, s_text[0],
                                                    sizeof s_text[0], string_came, 0u))
        {
            s_asking = 0u; /* gone again: the next one */
        }
    }
}

/* The configuration descriptor came: the country code of the first HID descriptor (type 0x21;
   bCountryCode at offset 4, HID 1.11 section 6.2.1). Most keyboards give 0, "not given". */
static void config_came(tuh_xfer_t *xfer)
{
    const uint16_t total = (uint16_t)(s_config[2] | (s_config[3] << 8u));
    const uint16_t end = (total < sizeof s_config) ? total : (uint16_t)sizeof s_config;

    if (xfer->result != XFER_RESULT_SUCCESS)
    {
        ask_done();
        return;
    }
    for (uint16_t at = 0u; (at + 5u) < end;)
    {
        const uint8_t length = s_config[at];

        if (length == 0u)
        {
            break;
        }
        if (s_config[at + 1u] == 0x21u)
        {
            const PcLayout found = pc_layout_of_country(s_config[at + 4u]);

            s_country = (found != PC_LAYOUT_AUTO) ? found : s_country;
            say("usb: keyboard country code %u (0: not given), layout in use %u (1 us, 2 no, "
                "3 sv, 4 da, 5 de)", s_config[at + 4u], (unsigned)usb_keyboard_layout(), 0u);
            ask_done();
            return;
        }
        at = (uint16_t)(at + length);
    }
    ask_done(); /* no HID descriptor found */
}

void tuh_hid_mount_cb(uint8_t address, uint8_t instance, const uint8_t *desc, uint16_t length)
{
    say("usb: device %u HID %u, protocol %u (1 keyboard, 2 mouse)", address, instance,
        tuh_hid_interface_protocol(address, instance));
    const uint8_t protocol = tuh_hid_interface_protocol(address, instance);

    usb_devices_mark(address, (protocol == HID_ITF_PROTOCOL_KEYBOARD) ? USB_KIND_KEYBOARD
                              : (protocol == HID_ITF_PROTOCOL_MOUSE)  ? USB_KIND_MOUSE
                                                                      : USB_KIND_OTHER_HID);
    if (protocol == HID_ITF_PROTOCOL_MOUSE)
    {
        for (size_t i = 0u; i < MAX_MICE; i++)
        {
            if (!s_mice[i].used)
            {
                s_mice[i].used = true;
                s_mice[i].address = address;
                s_mice[i].instance = instance;
                /* where its buttons, X and Y are: a mouse may send its own layout even in boot
                   protocol (the Glorious Model O Wireless, 10 December 2026) */
                if (hid_mouse_parse(desc, length, &s_mice[i].layout) != 0)
                {
                    s_mice[i].layout = g_hid_mouse_boot;
                    say("usb: mouse %u: no X and Y in its %u-byte descriptor, boot layout", address,
                        length, 0u);
                }
                else
                {
                    const HidMouseLayout *const l = &s_mice[i].layout;

                    say("usb: mouse %u: report id %u, %u buttons", address, l->report_id,
                        l->buttons.size);
                    say("usb: mouse: X at bit %u, %u bits; Y at bit %u", l->x.bit, l->x.size,
                        l->y.bit);
                }
                (void)tuh_hid_receive_report(address, instance);
                return;
            }
        }
        return;
    }
    if (protocol != HID_ITF_PROTOCOL_KEYBOARD)
    {
        return; /* another HID: not used */
    }
    for (size_t i = 0u; i < MAX_KEYBOARDS; i++)
    {
        if (!s_keyboards[i].used)
        {
            s_keyboards[i] = (Keyboard){.used = true, .address = address, .instance = instance};
            (void)tuh_hid_receive_report(address, instance); /* no report: nothing to do */
            return;
        }
    }
}

void tuh_hid_umount_cb(uint8_t address, uint8_t instance)
{
    for (size_t m = 0u; m < MAX_MICE; m++)
    {
        if (s_mice[m].used && (s_mice[m].address == address) && (s_mice[m].instance == instance))
        {
            s_mice[m].used = false;
        }
    }
    Keyboard *const k = find(address, instance);

    if (k != NULL)
    {
        k->used = false;
    }
}

void tuh_hid_report_received_cb(uint8_t address, uint8_t instance, const uint8_t *report,
                                uint16_t length)
{
    Keyboard *const k = find(address, instance);

    for (size_t i = 0u; i < MAX_MICE; i++)
    {
        if (s_mice[i].used && (s_mice[i].address == address) && (s_mice[i].instance == instance))
        {
            /* the first reports of each mouse in the log, raw, with the protocol it is in
               (0 boot, 1 report; tuh_hid_get_protocol): Ronny, 10 December 2026, saw only up
               and down movement from a mouse that shares its device with a keyboard */
            static unsigned s_logged;

            if (s_logged < 12u)
            {
                s_logged++;
                say("usb: mouse report, protocol %u, %u bytes, first 4 bytes %08x",
                    tuh_hid_get_protocol(address, instance), length,
                    ((unsigned)report[0] << 24) | ((length > 1u) ? ((unsigned)report[1] << 16) : 0u) |
                        ((length > 2u) ? ((unsigned)report[2] << 8) : 0u) |
                        ((length > 3u) ? (unsigned)report[3] : 0u));
            }
            uint8_t buttons = 0u;
            int dx = 0;
            int dy = 0;

            /* read with the layout of its descriptor (hid_mouse.c); another report of the same
               interface (other id) is passed by */
            if ((s_mouse != NULL) &&
                hid_mouse_read(&s_mice[i].layout, report, length, &buttons, &dx, &dy))
            {
                s_mouse(buttons, dx, dy, s_mouse_context);
            }
            (void)tuh_hid_receive_report(address, instance);
            return;
        }
    }
    if ((k != NULL) && (length >= BOOT_REPORT_BYTES))
    {
        const uint8_t *const keys = &report[2];

        for (size_t i = 0u; i < BOOT_KEYS; i++)
        {
            KeyEvent event;
            const bool held_before = (keys[i] != 0u) && (memchr(k->last, keys[i], BOOT_KEYS) != NULL);

            if ((keys[i] > 0x03u) && !held_before && usb_keyboard_event(keys[i], report[0], &event) &&
                (s_handler != NULL))
            {
                s_handler(&event, keys[i], s_context);
            }
        }
        memcpy(k->last, keys, BOOT_KEYS);
        if (win_key_report(&k->win, report[0], keys, BOOT_KEYS) && (s_handler != NULL))
        {
            const KeyEvent event = {.kind = KEY_EVENT_KEY,
                                    .host = RT_HOST_LWIN,
                                    .mods = mods_of(k->win.modifiers)};

            s_handler(&event, USAGE_LEFT_GUI, s_context); /* FUNK */
        }
    }
    (void)tuh_hid_receive_report(address, instance);
}

void usb_keyboard_start(UsbKeyboardHandler handler, void *context)
{
    /* The board has no operating system under it: the Windows key is FUNK (windowsKeyRule of
       src/shared/spec/tdv2200/pc-keymap.json, Ronny 2026-12-09). */
    rt_keys_set_windows_key(true);
    s_handler = handler;
    s_context = context;
    memset(s_keyboards, 0, sizeof s_keyboards);
    say("usb: host start ", 0u, 0u, 0u);
    const tusb_rhport_init_t host = {.role = TUSB_ROLE_HOST, .speed = TUSB_SPEED_AUTO};

    if (!tusb_init(BOARD_TUH_RHPORT, &host))
    {
        say("usb: host FAILED", 0u, 0u, 0u);
        return;
    }
    say("usb: host running", 0u, 0u, 0u); /* before the interrupt: say is not locked here */
    if (usb_host_task_start() != 0)
    {
        say("usb: host task FAILED: no interrupt or timer, USB does not run", 0u, 0u, 0u);
    }
}

int usb_keyboard_count(void)
{
    int count = 0;

    usb_host_lock(); /* s_keyboards is written by tuh_hid_mount_cb, in the USB interrupt */
    for (size_t i = 0u; i < MAX_KEYBOARDS; i++)
    {
        count += s_keyboards[i].used ? 1 : 0;
    }
    usb_host_unlock();
    return count;
}

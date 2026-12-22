/*
 * usb_devices.h - the USB devices plugged into the RP2350pc's USB-A sockets, with what each is
 * used as: for the icons on the status line and the F12 "USB Devices" page (Ronny, 9 December
 * 2026). Filled from the TinyUSB callbacks of usb_keyboard.c, usb_storage.c and usb_serial.c,
 * all in tuh_task on core 0; read from the main loop on core 0, so no locking.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef USB_DEVICES_H
#define USB_DEVICES_H

#include <stdbool.h>
#include <stdint.h>

/** What a device is used as; a device can be more than one (a keyboard with a mouse). */
typedef enum
{
    USB_KIND_KEYBOARD = 1, /**< HID boot keyboard */
    USB_KIND_MOUSE = 2,    /**< HID boot mouse (seen, not used yet) */
    USB_KIND_STICK = 4,    /**< mass storage */
    USB_KIND_SERIAL = 8,   /**< CDC or vendor serial adapter */
    USB_KIND_OTHER_HID = 16
} UsbKind;

#define USB_DEVICES_MAX 8
#define USB_DEVICES_LINES 16
#define USB_DEVICES_LINE_LEN 72u

/** @brief A device came (tuh_mount_cb). @param address Its USB address. */
void usb_devices_came(uint8_t address);

/** @brief A device went (tuh_umount_cb). @param address Its USB address. */
void usb_devices_went(uint8_t address);

/**
 * @brief A class driver took the device as kind.
 * @param address Its USB address.
 * @param kind    One UsbKind.
 */
void usb_devices_mark(uint8_t address, UsbKind kind);

/**
 * @brief The maker and product strings a device gave (usb_keyboard.c asks for them).
 * @param address USB address.
 * @param maker   Its manufacturer string, ASCII; "" when it has none.
 * @param product Its product string.
 */
void usb_devices_name(uint8_t address, const char *maker, const char *product);

/**
 * @brief Devices plugged in now, the hub among them. Main loop only: takes usb_host_lock.
 * @return The count.
 */
int usb_devices_count(void);

/**
 * @brief Whether a device is of a kind. Inside the USB interrupt only (no lock taken).
 * @param address USB address.
 * @param kind    One UsbKind.
 * @return true when it is.
 */
bool usb_devices_has(uint8_t address, UsbKind kind);

/**
 * @brief Whether any device of a kind is plugged in. Main loop only: takes usb_host_lock.
 * @param kind One UsbKind.
 * @return true when one is.
 */
bool usb_devices_present(UsbKind kind);

/**
 * @brief The report for the F12 page: a heading per kind (with its icon character, see
 *        icons.h) and a line per device with vendor and product id. Main loop only: takes
 *        usb_host_lock.
 * @param lines Gets the lines (UTF-8).
 * @return How many.
 */
int usb_devices_report(char lines[USB_DEVICES_LINES][USB_DEVICES_LINE_LEN + 1u]);

#endif

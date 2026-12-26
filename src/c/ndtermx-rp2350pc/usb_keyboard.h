/*
 * usb_keyboard.h - a USB keyboard on the RP2350pc's USB-A sockets, as the key events of the
 * shared program code (src/c/shared/ui/keys_in.h, KeyEvent).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef USB_KEYBOARD_H
#define USB_KEYBOARD_H

#include <stdbool.h>
#include <stdint.h>

#include "keys_in.h"

/** Called with a line of text about USB (a device came or went), for a test screen. */
typedef void (*UsbKeyboardLog)(const char *line, void *context);

/** Called for each key pressed (not for releases). */
typedef void (*UsbKeyboardHandler)(const KeyEvent *event, uint8_t usage, void *context);

/**
 * @brief Start USB as host, and the interrupt that runs it from then on (usb_host_task.h).
 *        Uses the RP2350's one USB controller, so USB serial is not there. Set the mouse
 *        handler and the logs before: the interrupt calls them from here on.
 * @param handler Called inside the USB interrupt for each key: it may only queue the key.
 * @param context Given to the handler.
 */
void usb_keyboard_start(UsbKeyboardHandler handler, void *context);

/**
 * @brief Gets each report of a USB mouse (boot protocol, HID 1.11 appendix B.2).
 * @param buttons Bit 0 left, bit 1 right, bit 2 middle.
 * @param dx      Movement right, -127..127.
 * @param dy      Movement down, -127..127.
 * @param context As given to usb_keyboard_set_mouse.
 */
typedef void (*UsbMouseHandler)(uint8_t buttons, int dx, int dy, void *context);

/**
 * @brief Where mouse reports go; NULL for nowhere. Called inside the USB interrupt: it may only
 *        queue the report.
 * @param handler The function.
 * @param context Given to it.
 */
void usb_keyboard_set_mouse(UsbMouseHandler handler, void *context);

/**
 * @brief Where the lines about USB go; NULL for nowhere. Called inside the USB interrupt, and
 *        from the main loop with usb_host_lock held: it may only put the line in a RAM log.
 * @param log     The function.
 * @param context Given to it.
 */
void usb_keyboard_set_log(UsbKeyboardLog log, void *context);

/**
 * @brief Keyboards attached now. Main loop only: takes usb_host_lock.
 * @return The count.
 */
int usb_keyboard_count(void);

/**
 * @brief The layout setting (pckeyboard): PC_LAYOUT_AUTO uses the country code the last
 *        keyboard gave, else Norwegian.
 * @param setting A PcLayout.
 */
void usb_keyboard_set_layout(int setting);

/**
 * @brief The layout in use now, after AUTO is decided.
 * @return A PcLayout other than PC_LAYOUT_AUTO.
 */
int usb_keyboard_layout(void);

/**
 * @brief A USB HID key as a KeyEvent, in the layout of usb_keyboard_set_layout.
 *        Pure: no USB, so it can be tested on the PC.
 * @param usage     HID usage of the key (HID Usage Tables 1.4, Keyboard/Keypad page 0x07).
 * @param modifiers The modifier byte of a boot report: bit 0 left CTRL, 1 left SHIFT, 2 left
 *                  ALT, 3 left GUI, 4 to 7 the same on the right (HID 1.11, appendix B.1).
 * @param event     Set.
 * @return true, or false for a key that gives nothing (a modifier alone, an unknown usage).
 */
bool usb_keyboard_event(uint8_t usage, uint8_t modifiers, KeyEvent *event);

#endif

/*
 * usb_log_device.h - the log over the USB-PGM1 cable, confirmed by the PC: the board is a USB
 * serial device at start and sends each log line until the PC program src/c/tools/rp2350pc_log.py
 * confirms it. Debug build only (CMake option RP2350PC_DEBUG), keyboard build only.
 *
 * Why only at start: the RP2350 has one USB controller, wired to USB-PGM1 and to the hub in
 * parallel, and a powered cable in USB-PGM1 holds the hub in reset (transistor T1,
 * docs/c/rp2350pc/hardware.md, "USB"). So the board is EITHER the PC's USB serial device
 * (cable in USB-PGM1) OR the host of the keyboard, adapter and stick (cable in USB-PWR1). At
 * start it waits USB_LOG_WAIT_MS for a PC; with none it becomes the host (Ronny, 7 December
 * 2026).
 *
 * The lines on the wire, ASCII:
 *   board to PC:  "L <number> <text>\n"   numbers count up from 1; a gap means lines lost on the
 *                                           board (its buffer was full)
 *   PC to board:  "A <number>\n"           every line up to <number> has arrived
 * Lines with no answer for USB_LOG_RESEND_MS are sent again. The 1200 baud reset to the boot
 * loader works as in the pico-sdk's USB serial, so a new program loads without the buttons.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef USB_LOG_DEVICE_H
#define USB_LOG_DEVICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define USB_LOG_WAIT_MS   3000u /* how long a PC has to take the board as a device */
#define USB_LOG_RESEND_MS 1000u

/**
 * @brief Keep a log line for the PC (debug_log's sink). Lines come before the device is
 *        started too; they wait. A full buffer drops the oldest.
 * @param line   The text, without the line end.
 * @param length Its bytes.
 */
void usb_log_device_put(const char *line, size_t length);

/** @brief Start the USB controller as the PC's USB serial device. */
void usb_log_device_start(void);

/**
 * @brief Run USB and send and resend lines; call every pass of the main loop.
 * @param now_ms Milliseconds since start.
 */
void usb_log_device_poll(uint32_t now_ms);

/**
 * @brief Has a PC taken the board as its device (USB configured)?
 * @return true once it has, and while it stays.
 */
bool usb_log_device_has_pc(void);

/**
 * @brief Lines kept and not yet confirmed by the PC.
 * @return The count.
 */
uint32_t usb_log_device_unconfirmed(void);

/** Bytes the PC sent while the port is in raw mode. */
typedef void (*UsbLogRawFn)(void *context, const uint8_t *bytes, size_t length);

/**
 * @brief Make the port a plain byte line (a Kermit transfer with the PC; Ronny, 11 December
 *        2026), or a log port again. While raw, log lines are kept and not sent, and the PC's
 *        bytes go to rx in place of being read as answers and commands.
 * @param rx      Gets the PC's bytes; NULL ends raw mode.
 * @param context Given to rx.
 */
void usb_log_device_raw(UsbLogRawFn rx, void *context);

/**
 * @brief Send bytes to the PC in raw mode, at once (up to 500 ms when the PC does not read).
 * @param bytes  The bytes.
 * @param length How many.
 */
void usb_log_device_raw_write(const uint8_t *bytes, size_t length);

/** @brief Stop the device, so that the controller can become the USB host. */
void usb_log_device_stop(void);

/**
 * @brief A command line the PC sent ("! <text>", src/c/tools/rp2350pc_log.py --send), so the
 *        board can be tested over USB-PGM1 without its keys (Ronny, 10 December 2026).
 * @param out Gets the text after "!" and its blanks.
 * @param cap Size of out.
 * @return true when one was waiting.
 */
bool usb_log_device_take_command(char *out, size_t cap);

#endif

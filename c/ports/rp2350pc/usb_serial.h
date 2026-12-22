/*
 * usb_serial.h - a USB serial adapter (USB to RS-232 or TTL) on the RP2350pc's USB-A sockets as
 * the terminal's line: CDC-ACM, FTDI, CP210x, CH34x or PL2303 (TinyUSB host drivers). Uses the
 * USB host started by usb_keyboard_start.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef USB_SERIAL_H
#define USB_SERIAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Called with a line of text about the adapter, for a test screen. */
typedef void (*UsbSerialLog)(const char *line, void *context);

/**
 * @brief The line's speed and frame. The first adapter that connects is the line; it is set to
 *        these, with DTR and RTS on. An adapter already there is set again now.
 * @param baud      Bits a second, more than 0.
 * @param data_bits 5 to 8.
 * @param parity    'N', 'E' or 'O'.
 * @param stop_bits 1 or 2.
 * @return 0, or -1 for a value outside these.
 */
int usb_serial_set_frame(uint32_t baud, int data_bits, char parity, int stop_bits);

/**
 * @brief Bytes that came in on the line, kept from the USB interrupt until read.
 * @param data Gets them.
 * @param cap  Room in data.
 * @return How many, 0 for none.
 */
size_t usb_serial_read(uint8_t *data, size_t cap);

/**
 * @brief Bytes lost because the receive ring was full.
 * @return The count since start.
 */
uint32_t usb_serial_lost(void);

/**
 * @brief Where the lines about the adapter go; NULL for nowhere.
 * @param log     The function.
 * @param context Given to it.
 */
void usb_serial_set_log(UsbSerialLog log, void *context);

/**
 * @brief Is an adapter connected?
 * @return true when there is a line.
 */
bool usb_serial_is_open(void);

/**
 * @brief Send bytes on the line: they go into the send ring (byte_ring.h, BYTE_RING_BYTES) and
 *        out to the adapter in usb_serial_pump. TinyUSB is not called here.
 * @param bytes  The bytes.
 * @param length How many.
 * @return Bytes taken (the rest did not fit the send ring and is counted in
 *         usb_serial_send_lost), 0 with no line.
 */
size_t usb_serial_write(const uint8_t *bytes, size_t length);

/**
 * @brief Move what waits in the send ring to the adapter, as much as TinyUSB's send FIFO has
 *        room for, and flush it. Called by the USB interrupt right after tuh_task, with the
 *        lock held (usb_host_task.c); nowhere else.
 */
void usb_serial_pump(void);

/**
 * @brief Bytes thrown away because the send ring was full.
 * @return The count since start.
 */
uint32_t usb_serial_send_lost(void);

/**
 * @brief Bytes received from and taken for sending on the line since start.
 * @param in  Set when not NULL.
 * @param out Set when not NULL.
 */
void usb_serial_counts(uint32_t *in, uint32_t *out);

#define USB_SERIAL_MAX 2 /**< adapters at once: CFG_TUH_CDC of tusb_config.h */

/** One adapter plugged in. */
typedef struct
{
    int index;     /**< TinyUSB CDC index: "usb1" is 0, "usb2" is 1 */
    uint16_t vid;  /**< USB vendor id */
    uint16_t pid;  /**< USB product id */
    bool in_use;   /**< it is the line now */
    char name[16]; /**< the chip, from vid and pid: "FTDI", "CH340", ... or "serial" */
} UsbSerialPort;

/**
 * @brief Use one adapter as the line, by CDC index, or -1 for the first that comes. Call from
 *        the main loop; it takes usb_host_lock.
 * @param want The index, or -1.
 */
void usb_serial_choose(int want);

/**
 * @brief The adapters plugged in now, in CDC index order.
 * @param ports Gets them.
 * @return How many.
 */
int usb_serial_list(UsbSerialPort ports[USB_SERIAL_MAX]);

#endif

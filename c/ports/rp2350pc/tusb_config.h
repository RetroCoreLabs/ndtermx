/*
 * tusb_config.h - TinyUSB settings of the RP2350pc build, keyboard mode: USB host through the
 * board's FE1.1s hub (c/docs/rp2350pc/hardware.md, "USB") for keyboards and USB serial adapters,
 * and in the debug build a USB stick.
 * Made after TinyUSB's
 * examples/host/hid_controller/src/tusb_config.h.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

#ifndef CFG_TUSB_MCU
#error CFG_TUSB_MCU must be defined
#endif

#ifndef CFG_TUSB_OS /* the pico-sdk sets it on the command line */
#define CFG_TUSB_OS          OPT_OS_NONE
#endif
/* CFG_TUSB_DEBUG is not set here: TinyUSB puts it on the compiler command line from the CMake
 * variable LOG (hw/bsp/rp2040/family.cmake), which CMakeLists.txt sets from RP2350PC_TUSB_DEBUG
 * in the debug build and to 0 otherwise. */
#define CFG_TUH_MEM_SECTION
#define CFG_TUH_MEM_ALIGN    __attribute__((aligned(4)))

#define CFG_TUH_ENABLED      1
#define BOARD_TUH_RHPORT     0

/* The debug build is first the PC's USB serial device for the log (usb_log_device.c), then the
 * host: the same controller, switched with tusb_deinit. One CDC device interface. */
#if RP2350PC_DEBUG
#define CFG_TUD_ENABLED        1
#define BOARD_TUD_RHPORT       0
#define CFG_TUD_ENDPOINT0_SIZE 64
#define CFG_TUD_CDC            1
#define CFG_TUD_CDC_RX_BUFSIZE 64
#define CFG_TUD_CDC_TX_BUFSIZE 1024
#define CFG_TUD_CDC_EP_BUFSIZE 64
#define CFG_TUD_MEM_SECTION
#define CFG_TUD_MEM_ALIGN      __attribute__((aligned(4)))
#endif
#define CFG_TUH_MAX_SPEED    OPT_MODE_DEFAULT_SPEED

#define CFG_TUH_ENUMERATION_BUFSIZE 256
/* The hub chip is between the RP2350 and the four USB-A sockets, so hub support is needed. */
#define CFG_TUH_HUB          1
#define CFG_TUH_DEVICE_MAX   (4u + 1u) /* four sockets and the hub */
/* USB serial adapters (CDC-ACM and the vendor chips), Ronny 6 December 2026: "support all".
 * The four vendor drivers are in TinyUSB from 0.19.0 (tinyusb-version.txt). */
#define CFG_TUH_CDC          2
#define CFG_TUH_CDC_FTDI     1
#define CFG_TUH_CDC_CP210X   1
#define CFG_TUH_CDC_CH34X    1
#define CFG_TUH_CDC_PL2303   1
/* What a USB serial adapter can be given at once. TinyUSB's default is one packet, 64 bytes
   (cdc_host.h), and a speed loader block of about 390 bytes, four at a time, was mostly dropped
   ("send buffer full"; the blocks never came whole, 20 December 2026). */
#define CFG_TUH_CDC_TX_BUFSIZE 4096
#define CFG_TUH_HID          8 /* a keyboard can have 2 to 4 HID interfaces */
/* A USB stick for the log and screenshots (usb_storage.c): debug build only. */
#if RP2350PC_DEBUG
#define CFG_TUH_MSC          1
#else
#define CFG_TUH_MSC          0
#endif
#define CFG_TUH_VENDOR       0
#define CFG_TUH_HID_EP_BUFSIZE 64

#endif

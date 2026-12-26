/*
 * olimex_rp2350pc.h - pico-sdk board header for the Olimex RP2350pc, Rev A1. The pico-sdk
 * (2.3.1) has headers for the Olimex RP2350-XL and XXL but not for this board. Every value here
 * is from the board's own papers, with the source in docs/c/rp2350pc/hardware.md.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef BOARDS_OLIMEX_RP2350PC_H
#define BOARDS_OLIMEX_RP2350PC_H

pico_board_cmake_set(PICO_PLATFORM, rp2350)

#define OLIMEX_RP2350PC

/* U3 is an RP2350B-A4, the QFN-80 with 48 GPIOs (hardware.md, BOM #85). */
#define PICO_RP2350A 0

/* The SDK's own text output (stdio) goes to UART0 on UEXT1 pins 3 and 4, GPIO0 TX and GPIO1 RX,
 * nothing else on them (hardware.md, "Free pins"). The terminal's main line is UART1 on UEXT2
 * (docs/c/rp2350pc/README.md); this keeps diagnostics off it. A choice, not a board fact. */
#ifndef PICO_DEFAULT_UART
#define PICO_DEFAULT_UART 0
#endif
#ifndef PICO_DEFAULT_UART_TX_PIN
#define PICO_DEFAULT_UART_TX_PIN 0
#endif
#ifndef PICO_DEFAULT_UART_RX_PIN
#define PICO_DEFAULT_UART_RX_PIN 1
#endif

/* The user LED LED1 on GPIO25 (hardware.md, GPIO list). */
#ifndef PICO_DEFAULT_LED_PIN
#define PICO_DEFAULT_LED_PIN 25
#endif

/* Flash U1 is a W25Q128JVSIQ, 16 MB, on the QSPI pins (hardware.md, BOM #19). */
#define PICO_BOOT_STAGE2_CHOOSE_W25Q080 1
#ifndef PICO_FLASH_SPI_CLKDIV
#define PICO_FLASH_SPI_CLKDIV 2
#endif
pico_board_cmake_set_default(PICO_FLASH_SIZE_BYTES, (16 * 1024 * 1024))
#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (16 * 1024 * 1024)
#endif

/* Crystal Q1 is 12 MHz (hardware.md, BOM #64), the SDK's default XOSC_HZ. */

/* The PSRAM (APS6404L, U10) chip select is GPIO8 (hardware.md, net GPIO8\QMI_CS1n). pico-sdk
   sets it up at start and reads its size from the chip (hardware/psram.h); board_psram.c sets
   the timing again for the clock main uses. */
#ifndef PICO_PSRAM_CS_PIN
#define PICO_PSRAM_CS_PIN 8
#endif
#ifndef PICO_AUTO_DETECT_PSRAM_SIZE
#define PICO_AUTO_DETECT_PSRAM_SIZE 1
#endif

pico_board_cmake_set_default(PICO_RP2350_A2_SUPPORTED, 1)
#ifndef PICO_RP2350_A2_SUPPORTED
#define PICO_RP2350_A2_SUPPORTED 1
#endif

#endif

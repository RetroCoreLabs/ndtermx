/*
 * uart_line.h - UART1 on the RP2350pc's UEXT2 connector as the terminal's line: pin 3 GPIO38
 * TX, pin 4 GPIO39 RX, pin 2 GND, 3.3 V levels with no level shifter on the board
 * (c/docs/rp2350pc/hardware.md, "Free pins for a 3.3 V UART"). Real RS-232 needs a level shifter
 * outside. Bytes in and out go through buffers filled and emptied by the UART's interrupt, so a
 * slow pass of the main loop loses nothing and a slow line does not hold the loop.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef UART_LINE_H
#define UART_LINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @brief Start the UART of a UEXT connector, or set it again with another speed and frame; a
 *        line open on the other connector is closed first. UEXT1 takes UART0 from the log.
 * @param connector 1 (UEXT1, UART0, GPIO0/1) or 2 (UEXT2, UART1, GPIO38/39).
 * @param baud      Bits a second, 300 to 921600.
 * @param data_bits 5 to 8.
 * @param parity    'N', 'E' or 'O'.
 * @param stop_bits 1 or 2.
 * @return 0, or -1 for a value outside these.
 */
int uart_line_open(int connector, uint32_t baud, int data_bits, char parity, int stop_bits);

/** @brief Stop UART1 and its interrupt; the buffers are emptied. */
void uart_line_close(void);

/**
 * @brief Bytes that have come.
 * @param data Gets them.
 * @param cap  Room in data.
 * @return How many, 0 for none.
 */
size_t uart_line_read(uint8_t *data, size_t cap);

/**
 * @brief Bytes to send; they go out from the buffer under the interrupt.
 * @param data   The bytes.
 * @param length How many.
 * @return Bytes taken; fewer than length when the send buffer is full.
 */
size_t uart_line_write(const uint8_t *data, size_t length);

/**
 * @brief A break condition: the TX pin held low for 250 ms (waits that long).
 * @return 0, or -1 when UART1 is not open.
 */
int uart_line_break(void);

/** @brief Whether the line is open on UEXT1, the port the debug log uses otherwise. */
bool uart_line_has_uext1(void);

/**
 * @brief Bytes lost because the receive buffer was full, or the UART reported an overrun.
 * @return The count since uart_line_open.
 */
uint32_t uart_line_lost(void);

#endif

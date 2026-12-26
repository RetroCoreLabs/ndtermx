/*
 * byte_ring.h - a ring of bytes between one producer and one consumer with no lock: the
 * producer writes only head (and lost), the consumer writes only tail. Used for the board's
 * lines in both directions, UART (uart_line.c) and USB adapter (usb_serial.c), where one side
 * is an interrupt and the other the main loop (docs/c/rp2350pc/line-io-plan.md, 3.1).
 *
 * Plain C with no pico-sdk call, so the PC tests build it (src/c/tests/test_byte_ring.c).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef BYTE_RING_H
#define BYTE_RING_H

#include <stddef.h>
#include <stdint.h>

/* A power of two: the free-running indices wrap with a mask. 4096 holds four speed loader
   blocks of about 390 bytes at once (opcom_tool.c), the size uart_line.c used before. */
#define BYTE_RING_BYTES 4096u

/** One ring. Zero it (static storage, or byte_ring_clear) before use. */
typedef struct
{
    uint8_t data[BYTE_RING_BYTES];
    volatile uint32_t head; /**< bytes put since clear; written by the producer only */
    volatile uint32_t tail; /**< bytes taken since clear; written by the consumer only */
    volatile uint32_t lost; /**< bytes put that did not fit; written by the producer only */
} ByteRing;

/**
 * @brief Producer: put bytes in; what does not fit is thrown away and added to lost.
 * @param ring   The ring.
 * @param data   The bytes.
 * @param length How many.
 * @return Bytes that fitted, 0 for a NULL ring or data.
 */
size_t byte_ring_put(ByteRing *ring, const uint8_t *data, size_t length);

/**
 * @brief Consumer: take bytes out, oldest first.
 * @param ring The ring.
 * @param data Gets them.
 * @param cap  Room in data.
 * @return How many, 0 for none or a NULL ring or data.
 */
size_t byte_ring_get(ByteRing *ring, uint8_t *data, size_t cap);

/**
 * @brief Bytes in the ring now.
 * @param ring The ring.
 * @return 0 to BYTE_RING_BYTES, 0 for a NULL ring.
 */
uint32_t byte_ring_used(const ByteRing *ring);

/**
 * @brief Room in the ring now.
 * @param ring The ring.
 * @return 0 to BYTE_RING_BYTES, 0 for a NULL ring.
 */
uint32_t byte_ring_free(const ByteRing *ring);

/**
 * @brief Empty the ring and zero its lost count. Writes head and tail both, so only call it
 *        while neither the producer nor the consumer can run (its interrupt off).
 * @param ring The ring; NULL does nothing.
 */
void byte_ring_clear(ByteRing *ring);

#endif

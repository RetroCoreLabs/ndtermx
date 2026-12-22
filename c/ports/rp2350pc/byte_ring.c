/*
 * byte_ring.c - a ring of bytes between one producer and one consumer with no lock
 * (byte_ring.h).
 *
 * Ordering: the producer must store the byte before it moves head, and the consumer must read
 * the byte before it moves tail, or the other side can see an index that is ahead of the data.
 * head and tail are volatile but data is not, and the compiler may move a plain store past a
 * volatile one (C11 5.1.2.3), so a fence sits between them. atomic_thread_fence is also a
 * memory barrier (DMB on the Cortex-M33), so it holds as well if the two sides ever run on
 * different cores.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "byte_ring.h"

#include <stdatomic.h>

#define RING_MASK (BYTE_RING_BYTES - 1u)

_Static_assert((BYTE_RING_BYTES & RING_MASK) == 0u, "BYTE_RING_BYTES must be a power of two");

uint32_t byte_ring_used(const ByteRing *ring)
{
    if (ring == NULL)
    {
        return 0u;
    }
    /* Free-running indices: the difference is right across the 2^32 wrap too. */
    return ring->head - ring->tail;
}

uint32_t byte_ring_free(const ByteRing *ring)
{
    if (ring == NULL)
    {
        return 0u;
    }
    return BYTE_RING_BYTES - byte_ring_used(ring);
}

size_t byte_ring_put(ByteRing *ring, const uint8_t *data, size_t length)
{
    if ((ring == NULL) || (data == NULL))
    {
        return 0u;
    }
    const uint32_t room = byte_ring_free(ring);
    const size_t taken = (length < (size_t)room) ? length : (size_t)room;
    uint32_t head = ring->head;

    for (size_t i = 0u; i < taken; i++)
    {
        ring->data[head & RING_MASK] = data[i];
        head++;
    }
    atomic_thread_fence(memory_order_release); /* the bytes are stored before head moves */
    ring->head = head;
    if (taken < length)
    {
        ring->lost += (uint32_t)(length - taken);
    }
    return taken;
}

size_t byte_ring_get(ByteRing *ring, uint8_t *data, size_t cap)
{
    if ((ring == NULL) || (data == NULL))
    {
        return 0u;
    }
    const uint32_t used = byte_ring_used(ring);
    const size_t n = (cap < (size_t)used) ? cap : (size_t)used;
    uint32_t tail = ring->tail;

    atomic_thread_fence(memory_order_acquire); /* head was read before the bytes are */
    for (size_t i = 0u; i < n; i++)
    {
        data[i] = ring->data[tail & RING_MASK];
        tail++;
    }
    atomic_thread_fence(memory_order_release); /* the bytes are read before tail moves */
    ring->tail = tail;
    return n;
}

void byte_ring_clear(ByteRing *ring)
{
    if (ring == NULL)
    {
        return;
    }
    ring->head = 0u;
    ring->tail = 0u;
    ring->lost = 0u;
}

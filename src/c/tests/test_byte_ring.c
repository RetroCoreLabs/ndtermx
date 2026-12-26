/*
 * test_byte_ring.c - the lock-free byte ring of the board's lines (ndtermx-rp2350pc/byte_ring.h),
 * on the PC: empty, full, wrap-around, the lost count and clear.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "byte_ring.h"
#include "test_support.h"

static ByteRing s_ring; /* static: 4 KiB is too much for some test stacks */

static void test_empty(void)
{
    uint8_t out[4] = {0};

    byte_ring_clear(&s_ring);
    CHECK_INT(byte_ring_used(&s_ring), 0);
    CHECK_INT(byte_ring_free(&s_ring), BYTE_RING_BYTES);
    CHECK_INT(byte_ring_get(&s_ring, out, sizeof out), 0);
    CHECK_INT(s_ring.lost, 0);
}

static void test_order(void)
{
    static const uint8_t in[5] = {1u, 2u, 3u, 4u, 5u};
    uint8_t out[5] = {0};

    byte_ring_clear(&s_ring);
    CHECK_INT(byte_ring_put(&s_ring, in, sizeof in), 5);
    CHECK_INT(byte_ring_used(&s_ring), 5);
    CHECK_INT(byte_ring_get(&s_ring, out, 2u), 2); /* cap smaller than what is there */
    CHECK_INT(out[0], 1);
    CHECK_INT(out[1], 2);
    CHECK_INT(byte_ring_get(&s_ring, out, sizeof out), 3);
    CHECK_INT(out[0], 3);
    CHECK_INT(out[2], 5);
    CHECK_INT(byte_ring_used(&s_ring), 0);
}

static void test_full_and_lost(void)
{
    static uint8_t in[BYTE_RING_BYTES + 10u];
    static uint8_t out[BYTE_RING_BYTES + 10u];

    for (size_t i = 0u; i < sizeof in; i++)
    {
        in[i] = (uint8_t)i;
    }
    byte_ring_clear(&s_ring);
    CHECK_INT(byte_ring_put(&s_ring, in, sizeof in), BYTE_RING_BYTES);
    CHECK_INT(s_ring.lost, 10);
    CHECK_INT(byte_ring_free(&s_ring), 0);
    CHECK_INT(byte_ring_put(&s_ring, in, 3u), 0); /* full: nothing fits */
    CHECK_INT(s_ring.lost, 13);
    CHECK_INT(byte_ring_get(&s_ring, out, sizeof out), BYTE_RING_BYTES);
    CHECK_INT(out[0], 0);
    CHECK_INT(out[BYTE_RING_BYTES - 1u], (uint8_t)(BYTE_RING_BYTES - 1u));
    byte_ring_clear(&s_ring);
    CHECK_INT(s_ring.lost, 0);
    CHECK_INT(byte_ring_used(&s_ring), 0);
}

/* The data index wraps at BYTE_RING_BYTES, and the free-running head and tail at 2^32. */
static void test_wrap(void)
{
    static const uint8_t in[7] = {10u, 11u, 12u, 13u, 14u, 15u, 16u};
    uint8_t out[7] = {0};

    byte_ring_clear(&s_ring);
    s_ring.head = BYTE_RING_BYTES - 3u;
    s_ring.tail = BYTE_RING_BYTES - 3u;
    CHECK_INT(byte_ring_put(&s_ring, in, sizeof in), 7);
    CHECK_INT(s_ring.data[0], 13); /* the fourth byte went to the start of the array */
    CHECK_INT(byte_ring_get(&s_ring, out, sizeof out), 7);
    CHECK_INT(out[0], 10);
    CHECK_INT(out[6], 16);

    s_ring.head = UINT32_MAX - 1u;
    s_ring.tail = UINT32_MAX - 1u;
    CHECK_INT(byte_ring_put(&s_ring, in, sizeof in), 7);
    CHECK_INT(byte_ring_used(&s_ring), 7);
    CHECK_INT(byte_ring_free(&s_ring), BYTE_RING_BYTES - 7u);
    CHECK_INT(byte_ring_get(&s_ring, out, sizeof out), 7);
    CHECK_INT(out[0], 10);
    CHECK_INT(out[6], 16);
    CHECK_INT(byte_ring_used(&s_ring), 0);
}

static void test_null(void)
{
    uint8_t byte = 0u;

    CHECK_INT(byte_ring_put(NULL, &byte, 1u), 0);
    CHECK_INT(byte_ring_get(NULL, &byte, 1u), 0);
    CHECK_INT(byte_ring_put(&s_ring, NULL, 1u), 0);
    CHECK_INT(byte_ring_get(&s_ring, NULL, 1u), 0);
    CHECK_INT(byte_ring_used(NULL), 0);
    CHECK_INT(byte_ring_free(NULL), 0);
    byte_ring_clear(NULL);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"empty", test_empty},
        {"order", test_order},
        {"full_and_lost", test_full_and_lost},
        {"wrap", test_wrap},
        {"null", test_null},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

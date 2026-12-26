/*
 * test_win_key.c - the left Windows key alone is a key, with another key it is not
 * (ndtermx-rp2350pc/win_key.h), on the PC.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "win_key.h"
#include "test_support.h"

#define LEFT_WIN  0x08u
#define RIGHT_WIN 0x80u
#define SHIFT_KEY 0x02u
#define KEY_S     0x16u /* HID Usage Tables 1.4, chapter 10 */

/* A report with at most one key held. */
static bool report(WinKey *key, uint8_t modifiers, uint8_t usage)
{
    const uint8_t keys[6] = {usage};

    return win_key_report(key, modifiers, keys, sizeof keys);
}

static void test_alone(void)
{
    WinKey key = {0};

    CHECK(!report(&key, LEFT_WIN, 0u));
    CHECK(!report(&key, LEFT_WIN, 0u)); /* held: nothing, no repeat */
    CHECK(report(&key, 0u, 0u));
    CHECK_INT(key.modifiers, 0);
    CHECK(!report(&key, 0u, 0u)); /* once */
    CHECK(!report(&key, RIGHT_WIN, 0u)); /* the right one is no key */
    CHECK(!report(&key, 0u, 0u));
}

static void test_shortcut(void)
{
    WinKey key = {0};

    CHECK(!report(&key, LEFT_WIN, 0u));
    CHECK(!report(&key, LEFT_WIN, KEY_S));
    CHECK(!report(&key, LEFT_WIN, 0u)); /* S goes first */
    CHECK(!report(&key, 0u, 0u));
    CHECK(!report(&key, LEFT_WIN, KEY_S));
    CHECK(!report(&key, 0u, KEY_S)); /* Windows goes first */
    CHECK(!report(&key, 0u, 0u));
    CHECK(!report(&key, LEFT_WIN, 0u)); /* alone again: a key again */
    CHECK(report(&key, 0u, 0u));
}

static void test_shift(void)
{
    WinKey key = {0};

    CHECK(!report(&key, SHIFT_KEY, 0u));
    CHECK(!report(&key, SHIFT_KEY | LEFT_WIN, 0u));
    CHECK(!report(&key, LEFT_WIN, 0u));
    CHECK(report(&key, 0u, 0u));
    CHECK_INT(key.modifiers, SHIFT_KEY); /* held with it, though released first */
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"alone", test_alone},
        {"shortcut", test_shortcut},
        {"shift", test_shift},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

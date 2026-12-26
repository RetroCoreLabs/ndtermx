/*
 * test_hid_mouse.c - the USB mouse report layout read from a HID report descriptor
 * (ndtermx-rp2350pc/hid_mouse.h), on the PC.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The boot mouse descriptor is that of HID 1.11 appendix E.10 with a Report ID added. The wide
 * one is made here to the shape the Glorious Model O Wireless sent (8 bytes, X as 16 bits in
 * bytes 2 and 3; measured on the RP2350pc 10 December 2026); its real descriptor is not known.
 */
#include <stdint.h>

#include "hid_mouse.h"
#include "test_support.h"

// clang-format off
static const uint8_t k_boot[] = {
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, 0x02, 0x09, 0x01, 0xA1, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x05, 0x81, 0x01, 0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x15, 0x81, 0x25, 0x7F,
    0x75, 0x08, 0x95, 0x02, 0x81, 0x06, 0xC0, 0xC0,
};
/* buttons 5 + pad 3, a constant byte, X and Y 16 bits, wheel 8 */
static const uint8_t k_wide[] = {
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x09, 0x01, 0xA1, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x05, 0x15, 0x00, 0x25, 0x01, 0x95, 0x05, 0x75, 0x01, 0x81, 0x02,
    0x95, 0x03, 0x81, 0x01, 0x75, 0x08, 0x95, 0x01, 0x81, 0x01,
    0x05, 0x01, 0x16, 0x01, 0x80, 0x26, 0xFF, 0x7F, 0x75, 0x10, 0x95, 0x02, 0x09, 0x30, 0x09, 0x31,
    0x81, 0x06, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x09, 0x38, 0x81, 0x06, 0xC0, 0xC0,
};
// clang-format on

/* A report id: only reports with that id are read, the id byte is skipped. */
static void test_boot_with_id(void)
{
    HidMouseLayout l;
    uint8_t b = 0u;
    int dx = 0;
    int dy = 0;
    static const uint8_t k_report[] = {2u, 0x05u, 0xFDu, 0x04u};
    static const uint8_t k_other[] = {1u, 0u, 0u, 0u};

    CHECK_INT(hid_mouse_parse(k_boot, sizeof k_boot, &l), 0);
    CHECK_INT(l.report_id, 2);
    CHECK_INT(l.buttons.size, 3);
    CHECK_INT(l.x.bit, 8);
    CHECK_INT(l.x.size, 8);
    CHECK_INT(l.y.bit, 16);
    CHECK(hid_mouse_read(&l, k_report, sizeof k_report, &b, &dx, &dy));
    CHECK_INT(b, 5);
    CHECK_INT(dx, -3);
    CHECK_INT(dy, 4);
    CHECK(!hid_mouse_read(&l, k_other, sizeof k_other, &b, &dx, &dy));
}

/* 16-bit X and Y after a constant byte; the wheel after them is found too. */
static void test_wide(void)
{
    HidMouseLayout l;
    uint8_t b = 0u;
    int dx = 0;
    int dy = 0;
    static const uint8_t k_report[] = {0x02u, 0x00u, 0xFDu, 0xFFu, 0x02u, 0x00u, 0x00u, 0x00u};

    CHECK_INT(hid_mouse_parse(k_wide, sizeof k_wide, &l), 0);
    CHECK_INT(l.report_id, 0);
    CHECK_INT(l.buttons.size, 5);
    CHECK_INT(l.x.bit, 16);
    CHECK_INT(l.x.size, 16);
    CHECK_INT(l.y.bit, 32);
    CHECK_INT(l.wheel.bit, 48);
    CHECK(hid_mouse_read(&l, k_report, sizeof k_report, &b, &dx, &dy));
    CHECK_INT(b, 2);
    CHECK_INT(dx, -3);
    CHECK_INT(dy, 2);
    CHECK_INT(hid_mouse_parse(k_wide, 10u, &l), -1); /* cut short: no X and Y */
}

/* The boot layout for a mouse whose descriptor gives no X and Y. */
static void test_boot_layout(void)
{
    uint8_t b = 0u;
    int dx = 0;
    int dy = 0;
    static const uint8_t k_report[] = {0x01u, 0x05u, 0xFDu};

    CHECK(hid_mouse_read(&g_hid_mouse_boot, k_report, sizeof k_report, &b, &dx, &dy));
    CHECK_INT(b, 1);
    CHECK_INT(dx, 5);
    CHECK_INT(dy, -3);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"boot_with_id", test_boot_with_id},
        {"wide", test_wide},
        {"boot_layout", test_boot_layout},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

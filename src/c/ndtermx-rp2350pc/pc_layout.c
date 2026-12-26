/*
 * pc_layout.c - the keys of Nordic and German PC keyboards; see pc_layout.h for the source.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "pc_layout.h"

#include <stddef.h>

/* One key: HID usage, then the character plain, with SHIFT, with AltGr (0: none). Characters
   above 0x7E as hex: 0xA4 currency sign, 0xA7 section, 0xBD one half, 0xA3 pound, 0xB4 acute,
   0xA8 diaeresis, 0xE5 a-ring, 0xE6 ae, 0xF8 o-slash, 0xE4 a-umlaut, 0xF6 o-umlaut, 0xFC
   u-umlaut, 0xDF sharp s, 0xB0 degree, 0xB2/0xB3 superscript 2/3, 0xB5 micro, 0x20AC euro. */
typedef struct
{
    uint8_t usage;
    uint16_t plain;
    uint16_t shift;
    uint16_t altgr;
} Key;

// clang-format off
/* Keys the three Nordic layouts share (KBDNO, KBDSW, KBDDA): the digit row and the right side. */
static const Key k_nordic[] = {
    {0x1E, '1', '!', 0},      {0x1F, '2', '"', '@'},    {0x20, '3', '#', 0xA3},
    {0x21, '4', 0xA4, '$'},   {0x22, '5', '%', 0x20AC}, {0x23, '6', '&', 0},
    {0x24, '7', '/', '{'},    {0x25, '8', '(', '['},    {0x26, '9', ')', ']'},
    {0x27, '0', '=', '}'},    {0x2D, '+', '?', 0},      {0x2F, 0xE5, 0xC5, 0},
    {0x30, 0xA8, '^', '~'},   {0x31, '\'', '*', 0},     {0x32, '\'', '*', 0},
    {0x36, ',', ';', 0},      {0x37, '.', ':', 0},      {0x38, '-', '_', 0},
    {0x08, 'e', 'E', 0x20AC}, {0x10, 'm', 'M', 0xB5},
};

static const Key k_no[] = {
    {0x35, '|', 0xA7, 0},     {0x2E, '\\', '`', 0xB4},  {0x33, 0xF8, 0xD8, 0},
    {0x34, 0xE6, 0xC6, 0},    {0x64, '<', '>', 0},
};

static const Key k_sv[] = {
    {0x35, 0xA7, 0xBD, 0},    {0x2D, '+', '?', '\\'},   {0x2E, 0xB4, '`', 0},
    {0x33, 0xF6, 0xD6, 0},    {0x34, 0xE4, 0xC4, 0},    {0x64, '<', '>', '|'},
};

static const Key k_da[] = {
    {0x35, 0xBD, 0xA7, 0},    {0x2E, 0xB4, '`', '|'},   {0x33, 0xE6, 0xC6, 0},
    {0x34, 0xF8, 0xD8, 0},    {0x64, '<', '>', '\\'},
};

static const Key k_de[] = {
    {0x35, '^', 0xB0, 0},     {0x1E, '1', '!', 0},      {0x1F, '2', '"', 0xB2},
    {0x20, '3', 0xA7, 0xB3},  {0x21, '4', '$', 0},      {0x22, '5', '%', 0},
    {0x23, '6', '&', 0},      {0x24, '7', '/', '{'},    {0x25, '8', '(', '['},
    {0x26, '9', ')', ']'},    {0x27, '0', '=', '}'},    {0x2D, 0xDF, '?', '\\'},
    {0x2E, 0xB4, '`', 0},     {0x2F, 0xFC, 0xDC, 0},    {0x30, '+', '*', '~'},
    {0x31, '#', '\'', 0},     {0x32, '#', '\'', 0},     {0x33, 0xF6, 0xD6, 0},
    {0x34, 0xE4, 0xC4, 0},    {0x36, ',', ';', 0},      {0x37, '.', ':', 0},
    {0x38, '-', '_', 0},      {0x64, '<', '>', '|'},    {0x1C, 'z', 'Z', 0},
    {0x1D, 'y', 'Y', 0},      {0x14, 'q', 'Q', '@'},    {0x08, 'e', 'E', 0x20AC},
    {0x10, 'm', 'M', 0xB5},
};
// clang-format on

PcLayout pc_layout_of_country(uint8_t country)
{
    switch (country)
    {
    case 6u:
        return PC_LAYOUT_DA;
    case 9u:
        return PC_LAYOUT_DE;
    case 19u:
        return PC_LAYOUT_NO;
    case 26u:
        return PC_LAYOUT_SV;
    case 33u:
        return PC_LAYOUT_US;
    default:
        return PC_LAYOUT_AUTO;
    }
}

/* The key in a table, or NULL. */
static const Key *find(const Key *keys, size_t count, uint8_t usage)
{
    for (size_t i = 0u; i < count; i++)
    {
        if (keys[i].usage == usage)
        {
            return &keys[i];
        }
    }
    return NULL;
}

uint32_t pc_layout_char(PcLayout layout, uint8_t usage, bool shift, bool altgr, bool *found)
{
    const Key *key = NULL;

    switch (layout)
    {
    case PC_LAYOUT_NO:
        key = find(k_no, sizeof k_no / sizeof k_no[0], usage);
        break;
    case PC_LAYOUT_SV:
        key = find(k_sv, sizeof k_sv / sizeof k_sv[0], usage);
        break;
    case PC_LAYOUT_DA:
        key = find(k_da, sizeof k_da / sizeof k_da[0], usage);
        break;
    case PC_LAYOUT_DE:
        key = find(k_de, sizeof k_de / sizeof k_de[0], usage);
        break;
    default:
        break;
    }
    if ((key == NULL) && (layout >= PC_LAYOUT_NO) && (layout <= PC_LAYOUT_DA))
    {
        key = find(k_nordic, sizeof k_nordic / sizeof k_nordic[0], usage);
    }
    *found = key != NULL;
    if (key == NULL)
    {
        return 0u;
    }
    return altgr ? key->altgr : (shift ? key->shift : key->plain);
}

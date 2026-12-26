/*
 * pc_layout.h - the characters of the keys of a PC keyboard by its layout, for the RP2350pc's
 * USB keyboard: the keys a Nordic or German layout has other than US (Ronny, 10 December 2026:
 * "a setting for pc keyboard type, like US or NORDIC or some way to autodetect").
 *
 * Source of the tables: the Windows layouts KBDNO (Norwegian), KBDSW (Swedish), KBDDA (Danish)
 * and KBDGR (German), as kbdlayout.info shows them. Written from that source by hand; not yet
 * checked key by key on a real keyboard on the board. Dead keys type the accent itself.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef PC_LAYOUT_H
#define PC_LAYOUT_H

#include <stdbool.h>
#include <stdint.h>

/** A layout; the numbers are those of the setting pckeyboard (settings.h). */
typedef enum
{
    PC_LAYOUT_AUTO = 0, /**< the keyboard's own country code, else Norwegian */
    PC_LAYOUT_US = 1,
    PC_LAYOUT_NO = 2,
    PC_LAYOUT_SV = 3,
    PC_LAYOUT_DA = 4,
    PC_LAYOUT_DE = 5
} PcLayout;

/**
 * @brief The layout of a keyboard's HID country code (HID 1.11, section 6.2.1: 6 Danish,
 *        9 German, 19 Norwegian, 26 Swedish, 33 US).
 * @param country bCountryCode of the HID descriptor; 0: the keyboard does not say.
 * @return The layout, or PC_LAYOUT_AUTO when not one of these.
 */
PcLayout pc_layout_of_country(uint8_t country);

/**
 * @brief The character of a key in a layout, where the layout differs from US.
 * @param layout PC_LAYOUT_NO .. PC_LAYOUT_DE (US and AUTO give 0).
 * @param usage  HID usage of the key (HID Usage Tables 1.4, chapter 10).
 * @param shift  SHIFT held.
 * @param altgr  AltGr (the right Alt) held.
 * @param found  Set true when the layout has the key: then the result is its character, or 0
 *               for none (as AltGr with most keys); false: use the US character.
 * @return The Unicode character, or 0.
 */
uint32_t pc_layout_char(PcLayout layout, uint8_t usage, bool shift, bool altgr, bool *found);

#endif

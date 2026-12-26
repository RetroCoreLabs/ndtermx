/*
 * keys_pc_map.c - the PC key map Ronny decided, written by src/c/tools/gen-pc-keymap.mjs from
 * src/shared/spec/tdv2200/pc-keymap.json (2026-12-11). Do not edit: change the spec, run the tool.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "keys_internal.h"

const RtPcKey g_rt_pc_keys[] =
{
    {0x08, "E14"}, /* Back */
    {0x09, "A49"}, /* Tab */
    {0x0D, "C13"}, /* Return/Enter */
    {0x13, "G14"}, /* Pause */
    {0x1B, "G0"}, /* Escape */
    {0x20, "A5"}, /* Space */
    {0x21, "D47"}, /* PageUp/Prior */
    {0x22, "D49"}, /* PageDown/Next */
    {0x23, "G54"}, /* End */
    {0x24, "B48"}, /* Home */
    {0x25, "B47"}, /* Left */
    {0x26, "C48"}, /* Up */
    {0x27, "B49"}, /* Right */
    {0x28, "A48"}, /* Down */
    {0x2E, "E14"}, /* Delete */
    {0x30, "E10"}, /* D0 */
    {0x31, "E1"}, /* D1 */
    {0x32, "E2"}, /* D2 */
    {0x33, "E3"}, /* D3 */
    {0x34, "E4"}, /* D4 */
    {0x35, "E5"}, /* D5 */
    {0x36, "E6"}, /* D6 */
    {0x37, "E7"}, /* D7 */
    {0x38, "E8"}, /* D8 */
    {0x39, "E9"}, /* D9 */
    {0x41, "C1"}, /* A */
    {0x42, "B5"}, /* B */
    {0x43, "B3"}, /* C */
    {0x44, "C3"}, /* D */
    {0x45, "D3"}, /* E */
    {0x46, "C4"}, /* F */
    {0x47, "C5"}, /* G */
    {0x48, "C6"}, /* H */
    {0x49, "D8"}, /* I */
    {0x4A, "C7"}, /* J */
    {0x4B, "C8"}, /* K */
    {0x4C, "C9"}, /* L */
    {0x4D, "B7"}, /* M */
    {0x4E, "B6"}, /* N */
    {0x4F, "D9"}, /* O */
    {0x50, "D10"}, /* P */
    {0x51, "D1"}, /* Q */
    {0x52, "D4"}, /* R */
    {0x53, "C2"}, /* S */
    {0x54, "D5"}, /* T */
    {0x55, "D7"}, /* U */
    {0x56, "B4"}, /* V */
    {0x57, "D2"}, /* W */
    {0x58, "B2"}, /* X */
    {0x59, "D6"}, /* Y */
    {0x5A, "B1"}, /* Z */
    {0x60, "A51"}, /* NumPad0 */
    {0x61, "B51"}, /* NumPad1 */
    {0x62, "B52"}, /* NumPad2 */
    {0x63, "B53"}, /* NumPad3 */
    {0x64, "C51"}, /* NumPad4 */
    {0x65, "C52"}, /* NumPad5 */
    {0x66, "C53"}, /* NumPad6 */
    {0x67, "D51"}, /* NumPad7 */
    {0x68, "D52"}, /* NumPad8 */
    {0x69, "D53"}, /* NumPad9 */
    {0x6D, "C54"}, /* Subtract */
    {0x6E, "A53"}, /* Decimal */
    {0x10D, "B54"}, /* NumPadEnter */
    {0x70, "G1"}, /* F1 */
    {0x71, "G2"}, /* F2 */
    {0x72, "G3"}, /* F3 */
    {0x73, "G4"}, /* F4 */
    {0x74, "G5"}, /* F5 */
    {0x75, "G6"}, /* F6 */
    {0x76, "G7"}, /* F7 */
    {0x77, "G8"}, /* F8 */
    {0x7A, "G53"}, /* F11 */
    {0x7B, "G54"}, /* F12 */
    {0xBB, "E11"}, /* OemPlus */
    {0xBC, "B8"}, /* OemComma */
    {0xBD, "B10"}, /* OemMinus */
    {0xBE, "B9"}, /* OemPeriod */
    {0xDB, "D11"}, /* NordicAA */
    {0xBA, "C11"}, /* NordicAE */
    {0xDE, "C10"}, /* NordicOE */
    {0xDD, "D12"}, /* NordicDiaeresis */
    {0xDC, "C12"}, /* NordicAposAsterisk */
    {0xC0, "E12"}, /* NordicPipeSection */
    {0xE2, "B0"}, /* NordicLessGreater */
    {0x14, "E0"}, /* CapsLock */
    {0x91, "C0"}, /* Scroll */
    {0x78, "G53"}, /* F9 */
    {0x79, "G51"}, /* F10 */
    {0x5B, "G51"}, /* LWin */
    {0x2D, "D99"}, /* Insert */
};
const size_t g_rt_pc_key_count = sizeof g_rt_pc_keys / sizeof g_rt_pc_keys[0];

const RtPcKey g_rt_pc_alt_keys[] =
{
    {0x53, "G47"}, /* Alt+S */
    {0x41, "D48"}, /* Alt+A */
    {0x4D, "G9"}, /* Alt+M */
    {0x46, "G10"}, /* Alt+F */
    {0x56, "G11"}, /* Alt+V */
    {0x4E, "G12"}, /* Alt+N */
    {0x4F, "G13"}, /* Alt+O */
    {0x4A, "E48"}, /* Alt+J */
    {0x4B, "G48"}, /* Alt+K */
    {0x59, "G49"}, /* Alt+Y */
    {0x50, "G52"}, /* Alt+P */
    {0x55, "G51"}, /* Alt+U */
    {0x48, "G53"}, /* Alt+H */
    {0x58, "G54"}, /* Alt+X */
    {0x49, "D99"}, /* Alt+I */
    {0x54, "A49"}, /* Alt+T */
    {0x52, "A47"}, /* Alt+R */
    {0x47, "C49"}, /* Alt+G */
    {0x44, "C47"}, /* Alt+D */
    {0x45, "E13"}, /* Alt+E */
    {0x42, "E47"}, /* Alt+B */
    {0x43, "E49"}, /* Alt+C */
    {0x57, "F48"}, /* Alt+W */
    {0x51, "F49"}, /* Alt+Q */
    {0x5A, "C99"}, /* Alt+Z */
};
const size_t g_rt_pc_alt_key_count = sizeof g_rt_pc_alt_keys / sizeof g_rt_pc_alt_keys[0];

const RtPcKey g_rt_pc_ctrl_keys[] =
{
    {0x09, "F47"}, /* Ctrl+Tab */
};
const size_t g_rt_pc_ctrl_key_count = sizeof g_rt_pc_ctrl_keys / sizeof g_rt_pc_ctrl_keys[0];

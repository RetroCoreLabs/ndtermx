/*
 * keys_in.h - the bytes that a terminal window of the operating system sends for keys, as key
 * events for the terminal's keyboard.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No operating system. Read, as xterm and the windows that copy it send them (the control
 * sequences document of xterm, "PC-Style Function Keys"):
 *
 *   arrows, Home, End    CSI A B C D H F, SS3 A B C D H F, with ;M for the modifiers
 *   Insert, Delete,      CSI 2 ~, 3 ~, 5 ~, 6 ~, 1 ~ and 7 ~ (Home), 4 ~ and 8 ~ (End)
 *   Page Up and Down
 *   F1 to F20            SS3 P Q R S, CSI 1;M P Q R S, CSI 11 ~ to 34 ~
 *   Shift+Tab            CSI Z
 *   ALT and a key        ESC and the key, or ;M in the sequence (M - 1: 1 SHIFT, 2 ALT,
 *                        4 CTRL, 8 META)
 *   CTRL and a letter    01 to 1A; 00 is CTRL and the space bar
 *   Backspace            7F and 08
 *
 * 1C to 1F (Ctrl+\, Ctrl+], Ctrl+^, Ctrl+_) are given as typed characters and go to the host
 * as they are. A lone ESC can not be told from the start of a sequence until the next bytes
 * come or do not: keys_in_flush gives it as the ESC key
 * when no more came in a short time.
 */
#ifndef KEYS_IN_H
#define KEYS_IN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Bytes of a sequence that is not yet complete; a longer one is not a key and is dropped. */
#define KEYS_IN_PENDING_MAX 32u

/** What came. */
typedef enum
{
    KEY_EVENT_KEY, /**< a key: host and mods */
    KEY_EVENT_TEXT /**< a typed character: codepoint and mods */
} KeyEventKind;

/** One key or character. */
typedef struct
{
    KeyEventKind kind;
    int host;           /**< RT_HOST_ code, or the upper case ASCII code of a letter or digit */
    unsigned mods;      /**< RT_MOD_ bits */
    uint32_t codepoint; /**< of KEY_EVENT_TEXT */
} KeyEvent;

/** Bytes kept from one call to the next. Zero it before the first. */
typedef struct
{
    uint8_t pending[KEYS_IN_PENDING_MAX];
    size_t length;
} KeysIn;

/**
 * @brief Take bytes from the window and give the keys among them. The start of a sequence at
 *        the end is kept for the next call.
 * @param in     The state.
 * @param bytes  Bytes from the window.
 * @param length How many.
 * @param events Gets the events.
 * @param cap    Room in events; bytes whose events do not fit are kept for the next call.
 * @return Number of events; 0 for a NULL pointer.
 */
int keys_in_feed(KeysIn *in, const uint8_t *bytes, size_t length, KeyEvent *events, int cap);

/**
 * @brief Tell if bytes are kept that may be the start of a sequence.
 * @param in The state.
 * @return true when keys_in_flush should be called if no more bytes come soon.
 */
bool keys_in_waiting(const KeysIn *in);

/**
 * @brief No more bytes came: give what is kept as it stands. A lone ESC is the ESC key.
 * @param in     The state.
 * @param events Gets the events.
 * @param cap    Room in events.
 * @return Number of events; 0 for a NULL pointer.
 */
int keys_in_flush(KeysIn *in, KeyEvent *events, int cap);

#endif

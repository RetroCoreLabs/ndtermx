/*
 * rt_vkeyboard.h - the TDV 2200 keyboard on the screen, as data that a host draws.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No drawing, no operating system, no memory allocation. One RtVKeyboard is not safe for use from
 * two threads at once. Positions and sizes are those of TDV2200KeyVisualRegistry.cs of the C#
 * emulator, in whole units: a standard key is 60 by 60; x grows to the right, y downwards.
 *
 * This is the keyboard of a TDV 2200 and rt_vkeyboard_press always gives TDV codes. A window with
 * a VT100 may still show it, so that the special characters can be found when the PC keyboard
 * has another layout (Ronny, 4 December 2026): rt_vkeyboard_char gives the character a key types,
 * for the VT100 to send as text.
 *
 * A NULL pointer never crashes a function here: it gives RT_KEYS_E_ARGUMENT, no modifiers, or
 * false; rt_vkeyboard_size leaves out the size that has no place to go.
 */
#ifndef RT_VKEYBOARD_H
#define RT_VKEYBOARD_H

#include "retroterm/rt_keymap.h"
#include "retroterm/rt_keys.h"

#define RT_VK_KEYS_MAX 128 /**< room for the keys of the keyboard (121, rt_vkeyboard_count) */

/** Drawings used instead of a label. */
typedef enum
{
    RT_GLYPH_NONE, /**< draw the labels */
    RT_GLYPH_UP,
    RT_GLYPH_DOWN,
    RT_GLYPH_LEFT,
    RT_GLYPH_RIGHT,
    RT_GLYPH_DOUBLE_LEFT,
    RT_GLYPH_DOUBLE_RIGHT,
    RT_GLYPH_TAB_LEFT,
    RT_GLYPH_TAB_RIGHT,
    RT_GLYPH_RETURN,
    RT_GLYPH_NEW_PARAGRAPH
} RtKeyGlyph;

/** Place of a key on the screen keyboard. */
typedef struct
{
    int key; /**< number for the rt_keys_ functions */
    int x;
    int y;
    int width;
    int height;
    RtKeyGlyph glyph;
} RtVKey;

/** State of a screen keyboard. Set it to zero, then set language. */
typedef struct
{
    RtLanguage language;
    bool shift; /**< held until the next key */
    bool ctrl;  /**< held until the next key */
    bool caps;
    bool lock;
    bool extended; /**< set by the host before a press: the terminal's Extended Control Mode */
    int held; /**< set by the host: index + 1 of the key that is held down, 0 for none */
    /** Set by the host with rt_vkeyboard_light: keys drawn as pressed because a key of the PC
     *  that reaches them is down, as RetroTerm shows typed keys (MirrorKeyEvent). */
    uint32_t lit[RT_VK_KEYS_MAX / 32];
} RtVKeyboard;

/** @brief Number of keys on the screen keyboard. @return Keys; they are numbered from 0. */
int rt_vkeyboard_count(void);

/**
 * @brief Get a key of the screen keyboard.
 * @param index Key from 0.
 * @param vkey  Filled in.
 * @return 1, or RT_KEYS_E_ARGUMENT.
 */
int rt_vkeyboard_key(int index, RtVKey *vkey);

/**
 * @brief Size of the drawing, with a border of 10 at the right and at the bottom.
 * @param width  Set.
 * @param height Set.
 */
void rt_vkeyboard_size(int *width, int *height);

/**
 * @brief Find the key at a point.
 * @param x Units from the left.
 * @param y Units from the top.
 * @return The index of the key, or RT_KEYS_E_UNKNOWN between the keys.
 */
int rt_vkeyboard_at(int x, int y);

/**
 * @brief Place and label of a lamp of the terminal. The place is this library's: the empty part of
 *        row F. The C# emulator draws the lamps in a bar above the keys.
 * @param lamp  Lamp from 0 to RT_LAMPS - 1, as rt_term_lamp.
 * @param x     Set to the centre of the lamp.
 * @param y     Set to the centre of the lamp.
 * @param label Set to EXP, APP, BUSY or MSG, to be drawn at the right of the lamp.
 * @return 1, or RT_KEYS_E_ARGUMENT.
 */
int rt_vkeyboard_lamp(int lamp, int *x, int *y, const char **label);

/**
 * @brief Press a key. SHIFT and CTRL stay on until the next other key; CAPS and LOCK until they
 *        are pressed again. Keys give the codes of the terminal's Extended Control Mode, which
 *        the host puts in keyboard->extended first; with the mode off, CTRL and a key sends
 *        nothing, as on the real 2200/9 S.
 * @param keyboard State, changed.
 * @param index    Key from 0.
 * @param mods     RT_MOD_ bits held on the host's keyboard, added to the state.
 * @param out      Buffer.
 * @param cap      Its size; RT_KEYS_MAX is always enough.
 * @return The answer, with the modifiers the key was pressed with.
 */
RtKeyPress rt_vkeyboard_press(RtVKeyboard *keyboard, int index, unsigned mods, uint8_t *out,
                              size_t cap);

/**
 * @brief The RT_MOD_ bits of a keyboard, for rt_keys_push_number and for keys of the host.
 * @param keyboard State.
 * @return Bits.
 */
unsigned rt_vkeyboard_mods(const RtVKeyboard *keyboard);

/**
 * @brief Tell if a key has a lamp.
 * @param index Key from 0.
 * @return true for CAPS and LOCK.
 */
bool rt_vkeyboard_has_lamp(int index);

/**
 * @brief Tell if a key is to be drawn as held down or, for CAPS and LOCK, with its lamp lit; held
 *        counts too.
 * @param keyboard State.
 * @param index    Key from 0.
 * @return true for SHIFT, CTRL, CAPS and LOCK while they are on, and for the key in held.
 */
bool rt_vkeyboard_is_on(const RtVKeyboard *keyboard, int index);

/**
 * @brief The keys of the keyboard that a key of the PC reaches, to light while it is down. As
 *        MirrorKeyEvent of VirtualKeyboardPanel.axaml.cs in the C# RetroTerm: the TDV key the
 *        key bindings give it (here map: the ALT keys with ALT held, the plain keys alone or with
 *        SHIFT), and the first key whose PC key it is (RtKeyInfo.host; RT_HOST_LSHIFT,
 *        RT_HOST_RSHIFT and RT_HOST_LCTRL for SHIFT and CTRL alone).
 * @param map     The keymap; NULL for the library's table.
 * @param host    RT_HOST_ code.
 * @param mods    RT_MOD_ bits held.
 * @param indices Gets the indices of the keys, for rt_vkeyboard_light.
 * @param cap     Room in indices; 2 is always enough.
 * @return Number of indices written.
 */
int rt_vkeyboard_mirror(const RtKeymap *map, int host, unsigned mods, int *indices, int cap);

/**
 * @brief The character a key of the keyboard types, by its label in a language: for a VT100
 *        that shows this keyboard. A letter key types its small letter, and its capital with
 *        SHIFT or CAPS (not both); another key with two labels types its lower label, and its
 *        upper one with SHIFT. A key whose label is a word (RETURN, HJELP) types none.
 * @param key      TDV key.
 * @param language Keyboard language of the labels.
 * @param shift    SHIFT is held.
 * @param caps     CAPS is on.
 * @return The Unicode character, or 0 for none.
 */
uint32_t rt_vkeyboard_char(int key, RtLanguage language, bool shift, bool caps);

/**
 * @brief Draw a key as pressed or not, for the keys rt_vkeyboard_mirror gives.
 * @param keyboard State.
 * @param index    Key; a bad index is left out.
 * @param on       true to light it.
 */
void rt_vkeyboard_light(RtVKeyboard *keyboard, int index, bool on);

/**
 * @brief Light no key: for a key-up that was lost (RetroTerm puts them all back after 2000 ms).
 * @param keyboard State.
 */
void rt_vkeyboard_light_none(RtVKeyboard *keyboard);

#endif

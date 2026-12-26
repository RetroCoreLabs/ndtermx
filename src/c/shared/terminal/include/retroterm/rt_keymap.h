/*
 * rt_keymap.h - the keys of the PC and the TDV 2200 keys they send, as a program shows and
 * changes them: the keys that can be given another TDV key, and the text of a key list.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No operating system, no files. A program keeps an RtKeymap where it likes and writes each
 * changed key as one line of text, which rt_keymap_take reads back:
 *
 *   alt.H = G53         ALT and H sends key G53 (HJELP). The value may be a key number or any
 *                       name rt_keys_find_name knows; rt_keymap_line writes the number, which
 *                       can not be read two ways.
 *   alt.Q = none        ALT and Q sends no TDV key.
 *   key.Home = G48      the Home key alone sends G48.
 *   key.Shift+F1 = G54  SHIFT and F1 send G54 (SLUTT).
 *
 * Two kinds of slot:
 *   - ALT slots ("alt."): ALT with a letter, Backspace, Delete, Page Up or Page Down. Not
 *     written, the slot has the key of the library's ALT table (rt_keys_find_alt). ALT and
 *     SHIFT keep the meaning of the library (Alt+Shift+F1 to F8 are PUSH keys 9 to 16), and so
 *     do Alt+1 to Alt+8 and Alt+F1 to Alt+F8 (PUSH keys 1 to 8).
 *   - Plain slots ("key."): Home, End, Page Up, Page Down, Insert, Delete and F1 to F11, alone
 *     or with SHIFT. Not written, the key does what the library does with it (rt_keys_tdv_host).
 *     F12 has no slot: the programs open their menu with it.
 *
 * A NULL pointer never crashes a function here: the RtKeymap functions then use the library's
 * table, and the text functions give the empty text.
 */
#ifndef RT_KEYMAP_H
#define RT_KEYMAP_H

#include <stdbool.h>
#include <stddef.h>

#include "retroterm/rt_keys.h"

#define RT_KEYMAP_SLOTS   58   /**< keys of the PC that can be given another TDV key */
#define RT_KEYMAP_DEFAULT (-2) /**< the slot has the key of the library's table */
#define RT_KEYMAP_NONE    (-1) /**< the slot sends no TDV key */

/** One key of the PC, alone or with ALT or SHIFT, that can be given another TDV key. */
typedef struct
{
    int host;         /**< RT_HOST_ code, or the upper case ASCII code of a letter */
    unsigned mods;    /**< RT_MOD_ALT, RT_MOD_SHIFT or 0 */
    const char *name; /**< as in the text form and a menu: "Alt+H", "PageUp", "Shift+F1" */
} RtKeymapSlot;

/** The keys as a user has set them. */
typedef struct
{
    int key[RT_KEYMAP_SLOTS]; /**< by slot: RT_KEYMAP_DEFAULT, RT_KEYMAP_NONE or a key */
} RtKeymap;

/**
 * @brief Give every slot the key of the library's table.
 * @param map The keymap; nothing for NULL.
 */
void rt_keymap_defaults(RtKeymap *map);

/**
 * @brief The keys of the PC that can be changed, in the order of a menu: the ALT slots first.
 * @param count Set to their number, RT_KEYMAP_SLOTS; may be NULL.
 * @return The slots; constant.
 */
const RtKeymapSlot *rt_keymap_slots(int *count);

/**
 * @brief The TDV key that ALT and a key of the PC sends.
 * @param map   The keymap; NULL for the library's table.
 * @param host  RT_HOST_ code, or the upper case ASCII code of a letter or digit.
 * @param shift SHIFT is held too.
 * @return The key, or RT_KEYMAP_NONE.
 */
int rt_keymap_alt(const RtKeymap *map, int host, bool shift);

/**
 * @brief The TDV key that a key of the PC alone, or with SHIFT, sends by a plain slot.
 * @param map  The keymap; NULL gives RT_KEYMAP_DEFAULT.
 * @param host RT_HOST_ code.
 * @param mods RT_MOD_ bits held; only 0 and RT_MOD_SHIFT can find a slot.
 * @return The key; RT_KEYMAP_NONE: send nothing; RT_KEYMAP_DEFAULT: no slot or not changed, so
 *         the key does what the library does with it.
 */
int rt_keymap_plain(const RtKeymap *map, int host, unsigned mods);

/**
 * @brief The key a slot has before it is changed, for a menu.
 * @param slot Slot from 0 to RT_KEYMAP_SLOTS - 1.
 * @return The key of the library's ALT table, or the TDV key rt_keys_find_host gives a plain key
 *         alone; RT_KEYMAP_NONE when there is none, or when it is not known (a plain key with
 *         SHIFT), or for a bad slot.
 */
int rt_keymap_first(int slot);

/**
 * @brief Read one setting of the text form.
 * @param map   The keymap; changed only when 0 is returned.
 * @param name  The name, for example "alt.H" or "key.Shift+F1"; upper and lower case are the same.
 * @param value The value: a key number, a key name, or "none".
 * @return 0; RT_KEYS_E_UNKNOWN when name is not a key setting, so that the caller may read it
 *         as one of its own; RT_KEYS_E_ARGUMENT for a value that is no key, or a NULL pointer.
 */
int rt_keymap_take(RtKeymap *map, const char *name, const char *value);

/**
 * @brief Write one slot in the text form, "alt.H = G53" or "key.F9 = none", without a line end.
 * @param map  The keymap.
 * @param slot Slot from 0 to RT_KEYMAP_SLOTS - 1.
 * @param out  Gets the text, always ended with NUL; empty for a slot that is not changed.
 * @param cap  Room in out; 40 is always enough.
 * @return Length of the text; 0 for a slot that is not written, or for a bad argument.
 */
size_t rt_keymap_line(const RtKeymap *map, int slot, char *out, size_t cap);

/**
 * @brief The keys of the PC that send a TDV key, for a key list: plain keys by
 *        rt_keys_find_host and the plain slots of the map, then the ALT keys of the map, then the
 *        PUSH keys of the library. For example "End Alt+S" for SLUTT, "Alt+1 Alt+F1" for P1.
 * @param map The keymap; NULL for the library's table.
 * @param key TDV key from 0 to rt_keys_count() - 1.
 * @param out Gets the names separated by blanks, always ended with NUL; empty when none.
 * @param cap Room in out.
 * @return Length of the text.
 */
size_t rt_keymap_sent_by(const RtKeymap *map, int key, char *out, size_t cap);

/**
 * @brief A TDV key for a key list: its number and name, and the label of the key top in a
 *        language when that differs from the name. For example "G54  SLUTT", "B48  HOME (HJEM)".
 * @param key      TDV key.
 * @param language Keyboard language of the label.
 * @param out      Gets the text, UTF-8, always ended with NUL; "-" for a key that does not exist.
 * @param cap      Room in out.
 * @return Length of the text.
 */
size_t rt_keymap_title(int key, RtLanguage language, char *out, size_t cap);

#endif

/*
 * keys_internal.h - tables and helpers shared by the keyboard files.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef KEYS_INTERNAL_H
#define KEYS_INTERNAL_H

#include "retroterm/rt_keys.h"

/** A key and its codes; NULL where it has none. */
typedef struct
{
    RtKeyInfo info;
    const char *ext_normal; /**< Extended Control Mode on */
    const char *ext_shift;
    const char *ext_ctrl;
    const char *simple;       /**< Extended Control Mode off */
    const char *pad_function; /**< numeric pad in Function mode */
    const char *text;         /**< character typed where the label is not that character */
} RtKeyDef;

/** A second name of a key. */
typedef struct
{
    const char *name;
    const char *grid;
} RtKeyAlias;

/** A label and the languages that use it, bit n for RtLanguage n. */
typedef struct
{
    const char *grid;
    uint16_t languages;
    RtKeyLabel label;
} RtLabelRow;

extern const RtKeyDef g_rt_key_defs[];

/** A PC key, as its RT_HOST_ code, and the 4580 key it presses. */
typedef struct
{
    uint16_t host;
    const char *grid;
} RtPcKey;

/** The PC key map Ronny decided (spec/tdv2200/pc-keymap.json), written into keys_pc_map.c by
    c/tools/gen-pc-keymap.mjs: the plain keys, the Alt+ keys, and the Ctrl+ keys that press a TDV
    key of their own. */
extern const RtPcKey g_rt_pc_keys[];
extern const size_t g_rt_pc_key_count;
extern const RtPcKey g_rt_pc_alt_keys[];
extern const size_t g_rt_pc_alt_key_count;
extern const RtPcKey g_rt_pc_ctrl_keys[];
extern const size_t g_rt_pc_ctrl_key_count;
extern const size_t g_rt_key_def_count;
extern const RtKeyAlias g_rt_key_aliases[];
extern const size_t g_rt_key_alias_count;
extern const RtLabelRow g_rt_label_rows[];
extern const size_t g_rt_label_row_count;

/**
 * @brief Copy a code to the caller.
 * @param text Code, or NULL.
 * @param out  Buffer.
 * @param cap  Its size.
 * @return Number of bytes, RT_KEYS_E_NOTHING for NULL, or RT_KEYS_E_SPACE.
 */
/**
 * @brief CTRL with a key of the host, the same on both terminals: MapUniversalControl in
 *        KeyboardMapper.cs of the C# emulator.
 * @param host RT_HOST_ code.
 * @param mods RT_MOD_ bits.
 * @param out  Buffer.
 * @param cap  Its size.
 * @return 1, RT_KEYS_E_SPACE, or RT_KEYS_E_NOTHING when the key has no control code.
 */
int rt_keys_host_control(int host, unsigned mods, uint8_t *out, size_t cap);

int rt_keys_put(const char *text, uint8_t *out, size_t cap);

/**
 * @brief With Extended Control Mode off the real 2200/9 S sends nothing for a key with Ctrl or
 *        Ctrl+Shift held: its keyboard ROM has no Ctrl code for those keys (EPROMs U93/U32,
 *        keyboard ROM 965313, measured 6 December 2026). Used for the keys of the host and of
 *        the drawn keyboard, so both send the same. Only keys that have an extended code (the
 *        function keys) were measured; a typewriter key keeps its control code (Ctrl+A 01).
 * @param key      The key.
 * @param bytes    The answer of rt_keys_tdv_code or rt_keys_tdv_press.
 * @param mods     RT_MOD_ bits the key was pressed with.
 * @param extended Extended Control Mode of the terminal.
 * @return RT_KEYS_E_NOTHING when bytes would be sent with Ctrl and the mode off, else bytes.
 */
int rt_keys_mode_off_ctrl(int key, int bytes, unsigned mods, bool extended);

/* Names compared without regard to case, ASCII only: the C library has no such call, and
 * strcasecmp is POSIX, which this library does not use. */
bool rt_keys_same_name(const char *a, const char *b);

/* true when text starts with start, without regard to case. */
bool rt_keys_starts_with(const char *text, const char *start);

#endif

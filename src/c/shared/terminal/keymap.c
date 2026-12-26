/*
 * keymap.c - the keys a user can change, and the text of a key list.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Moved here from the settings and the menu of ndterm (src/c/shared/ui), so that ndterm, ndtermx
 * and sintranx share one copy. The plain keys (Home ... F11) were added after the move.
 */
#include "retroterm/rt_keymap.h"

#include <stdio.h>
#include <string.h>

#include "keys_internal.h"

#define PUSH_KEYS 8  /* Alt+1 to Alt+8 and Alt+F1 to Alt+F8 of the library: PUSH keys 1 to 8 */
#define ALT_SLOTS 30 /* the first slots: Alt with every letter A-Z, and four more keys */
#define ALT_      RT_MOD_ALT
#define SHIFT_    RT_MOD_SHIFT
#define F_(n)     (RT_HOST_F1 + (n) - 1)

/* The ALT slots: every letter, so each Alt key of src/shared/spec/tdv2200/pc-keymap.json can be
 * changed, the same in ndtermx, on the board and on the web (Ronny, 9 December 2026). Settings are
 * kept by name ("alt.H"), so the order of the slots is free. Then the plain
 * keys Ronny asked for (4 December 2026): Home, End, Page Up, Page Down, Insert, Delete and the
 * F keys, alone and with SHIFT. F12 opens the menu of the programs and has no slot. */
// clang-format off
static const RtKeymapSlot k_slots[RT_KEYMAP_SLOTS] = {
    {'H', ALT_, "Alt+H"}, {'S', ALT_, "Alt+S"}, {'U', ALT_, "Alt+U"}, {'P', ALT_, "Alt+P"},
    {'K', ALT_, "Alt+K"}, {'V', ALT_, "Alt+V"}, {'D', ALT_, "Alt+D"}, {'F', ALT_, "Alt+F"},
    {'M', ALT_, "Alt+M"}, {'A', ALT_, "Alt+A"}, {'L', ALT_, "Alt+L"}, {'R', ALT_, "Alt+R"},
    {'E', ALT_, "Alt+E"}, {'W', ALT_, "Alt+W"}, {'J', ALT_, "Alt+J"}, {'I', ALT_, "Alt+I"},
    {'X', ALT_, "Alt+X"}, {'B', ALT_, "Alt+B"}, {'Q', ALT_, "Alt+Q"}, {'T', ALT_, "Alt+T"},
    {'C', ALT_, "Alt+C"}, {'G', ALT_, "Alt+G"}, {'N', ALT_, "Alt+N"}, {'O', ALT_, "Alt+O"},
    {'Y', ALT_, "Alt+Y"}, {'Z', ALT_, "Alt+Z"},
    {RT_HOST_BACKSPACE, ALT_, "Alt+Backspace"}, {RT_HOST_DELETE, ALT_, "Alt+Delete"},
    {RT_HOST_PAGEUP, ALT_, "Alt+PageUp"}, {RT_HOST_PAGEDOWN, ALT_, "Alt+PageDown"},
    {RT_HOST_HOME, 0u, "Home"}, {RT_HOST_END, 0u, "End"},
    {RT_HOST_PAGEUP, 0u, "PageUp"}, {RT_HOST_PAGEDOWN, 0u, "PageDown"},
    {RT_HOST_INSERT, 0u, "Insert"}, {RT_HOST_DELETE, 0u, "Delete"},
    {F_(1), 0u, "F1"}, {F_(2), 0u, "F2"}, {F_(3), 0u, "F3"}, {F_(4), 0u, "F4"},
    {F_(5), 0u, "F5"}, {F_(6), 0u, "F6"}, {F_(7), 0u, "F7"}, {F_(8), 0u, "F8"},
    {F_(9), 0u, "F9"}, {F_(10), 0u, "F10"}, {F_(11), 0u, "F11"},
    {F_(1), SHIFT_, "Shift+F1"}, {F_(2), SHIFT_, "Shift+F2"}, {F_(3), SHIFT_, "Shift+F3"},
    {F_(4), SHIFT_, "Shift+F4"}, {F_(5), SHIFT_, "Shift+F5"}, {F_(6), SHIFT_, "Shift+F6"},
    {F_(7), SHIFT_, "Shift+F7"}, {F_(8), SHIFT_, "Shift+F8"}, {F_(9), SHIFT_, "Shift+F9"},
    {F_(10), SHIFT_, "Shift+F10"}, {F_(11), SHIFT_, "Shift+F11"},
};

/* Keys of the PC that stand for a TDV key by rt_keys_find_host, with the names shown. */
static const struct
{
    int host;
    const char *name;
} k_pc_keys[] = {
    {RT_HOST_ESCAPE, "Esc"},       {RT_HOST_TAB, "Tab"},         {RT_HOST_RETURN, "Return"},
    {RT_HOST_BACKSPACE, "Backspace"}, {RT_HOST_INSERT, "Insert"}, {RT_HOST_DELETE, "Delete"},
    {RT_HOST_HOME, "Home"},        {RT_HOST_END, "End"},         {RT_HOST_PAGEUP, "PageUp"},
    {RT_HOST_PAGEDOWN, "PageDown"}, {RT_HOST_UP, "Up"},          {RT_HOST_DOWN, "Down"},
    {RT_HOST_LEFT, "Left"},        {RT_HOST_RIGHT, "Right"},     {RT_HOST_PRINT, "PrintScreen"},
    {F_(1), "F1"}, {F_(2), "F2"}, {F_(3), "F3"}, {F_(4), "F4"}, {F_(5), "F5"}, {F_(6), "F6"},
    {F_(7), "F7"}, {F_(8), "F8"}, {F_(9), "F9"}, {F_(10), "F10"}, {F_(11), "F11"},
};
// clang-format on

void rt_keymap_defaults(RtKeymap *map)
{
    if (map == NULL)
    {
        return;
    }
    for (int i = 0; i < RT_KEYMAP_SLOTS; i++)
    {
        map->key[i] = RT_KEYMAP_DEFAULT;
    }
}

const RtKeymapSlot *rt_keymap_slots(int *count)
{
    if (count != NULL)
    {
        *count = RT_KEYMAP_SLOTS;
    }
    return k_slots;
}

static int slot_of_host(int host, unsigned mods)
{
    for (int i = 0; i < RT_KEYMAP_SLOTS; i++)
    {
        if ((k_slots[i].host == host) && (k_slots[i].mods == mods))
        {
            return i;
        }
    }
    return -1;
}

/* The name of a slot in the text form: "alt.H", "key.Shift+F1". */
static void setting_name(int slot, char *out, size_t cap)
{
    const bool alt = (k_slots[slot].mods == (unsigned)ALT_);

    (void)snprintf(out, cap, "%s%s", alt ? "alt." : "key.",
                   alt ? &k_slots[slot].name[4] : k_slots[slot].name); /* past "Alt+" */
}

static int slot_of_setting(const char *name)
{
    char text[32];

    for (int i = 0; i < RT_KEYMAP_SLOTS; i++)
    {
        setting_name(i, text, sizeof text);
        if (rt_keys_same_name(text, name))
        {
            return i;
        }
    }
    return -1;
}

int rt_keymap_alt(const RtKeymap *map, int host, bool shift)
{
    const int slot = (!shift && (map != NULL)) ? slot_of_host(host, ALT_) : -1;
    const int key = (slot >= 0) ? map->key[slot] : RT_KEYMAP_DEFAULT;

    if (key != RT_KEYMAP_DEFAULT)
    {
        return key;
    }
    const int library = rt_keys_find_alt(host, shift);

    return (library >= 0) ? library : RT_KEYMAP_NONE;
}

int rt_keymap_plain(const RtKeymap *map, int host, unsigned mods)
{
    const bool plain = (mods == 0u) || (mods == (unsigned)SHIFT_);
    const int slot = (plain && (map != NULL)) ? slot_of_host(host, mods) : -1;

    return (slot >= 0) ? map->key[slot] : RT_KEYMAP_DEFAULT;
}

int rt_keymap_first(int slot)
{
    if ((slot < 0) || (slot >= RT_KEYMAP_SLOTS) || (k_slots[slot].mods == (unsigned)SHIFT_))
    {
        return RT_KEYMAP_NONE;
    }
    const int key = (k_slots[slot].mods == (unsigned)ALT_)
                        ? rt_keys_find_alt(k_slots[slot].host, false)
                        : rt_keys_find_host(k_slots[slot].host);

    return (key >= 0) ? key : RT_KEYMAP_NONE;
}

int rt_keymap_take(RtKeymap *map, const char *name, const char *value)
{
    if ((map == NULL) || (name == NULL) || (value == NULL))
    {
        return RT_KEYS_E_ARGUMENT;
    }
    const int slot = slot_of_setting(name);

    if (slot < 0)
    {
        return RT_KEYS_E_UNKNOWN;
    }
    if (rt_keys_same_name(value, "none"))
    {
        map->key[slot] = RT_KEYMAP_NONE;
        return 0;
    }
    const int by_name = rt_keys_find_name(value);
    const int key = (by_name >= 0) ? by_name : rt_keys_find_grid(value);

    if (key < 0)
    {
        return RT_KEYS_E_ARGUMENT;
    }
    map->key[slot] = key;
    return 0;
}

size_t rt_keymap_line(const RtKeymap *map, int slot, char *out, size_t cap)
{
    char name[32];

    if ((out == NULL) || (cap == 0u))
    {
        return 0u;
    }
    out[0] = '\0';
    if ((map == NULL) || (slot < 0) || (slot >= RT_KEYMAP_SLOTS))
    {
        return 0u;
    }
    const RtKeyInfo *info = rt_keys_info(map->key[slot]);
    int length = 0;

    setting_name(slot, name, sizeof name);
    if (map->key[slot] == RT_KEYMAP_NONE)
    {
        length = snprintf(out, cap, "%s = none", name);
    }
    else if (info != NULL)
    {
        length = snprintf(out, cap, "%s = %s", name, info->grid);
    }
    else
    {
        /* not changed: not written */
    }
    return (length > 0) ? strlen(out) : 0u;
}

/* Add a name to a list of names separated by blanks; a name that does not fit is left out. */
static void add_name(char *out, size_t cap, const char *name)
{
    const size_t used = strlen(out);
    const size_t need = strlen(name) + ((used > 0u) ? 1u : 0u);

    if ((used + need) < cap)
    {
        (void)snprintf(&out[used], cap - used, "%s%s", (used > 0u) ? " " : "", name);
    }
}

size_t rt_keymap_sent_by(const RtKeymap *map, int key, char *out, size_t cap)
{
    char name[32];

    if ((out == NULL) || (cap == 0u))
    {
        return 0u;
    }
    out[0] = '\0';
    for (size_t i = 0u; i < (sizeof k_pc_keys / sizeof k_pc_keys[0]); i++)
    {
        /* A plain key changed in the map sends its new key, which the loop below names. */
        if ((rt_keymap_plain(map, k_pc_keys[i].host, 0u) == RT_KEYMAP_DEFAULT) &&
            (rt_keys_find_host(k_pc_keys[i].host) == key))
        {
            add_name(out, cap, k_pc_keys[i].name);
        }
        if (rt_keys_find_ctrl(k_pc_keys[i].host) == key)
        {
            char ctrl[32];

            (void)snprintf(ctrl, sizeof ctrl, "Ctrl+%s", k_pc_keys[i].name);
            add_name(out, cap, ctrl);
        }
    }
    for (int i = ALT_SLOTS; i < RT_KEYMAP_SLOTS; i++)
    {
        if ((map != NULL) && (map->key[i] == key))
        {
            add_name(out, cap, k_slots[i].name);
        }
    }
    for (int i = 0; i < ALT_SLOTS; i++)
    {
        if (rt_keymap_alt(map, k_slots[i].host, false) == key)
        {
            add_name(out, cap, k_slots[i].name);
        }
    }
    for (int i = 0; i < PUSH_KEYS; i++)
    {
        if (rt_keys_find_alt('1' + i, false) == key)
        {
            (void)snprintf(name, sizeof name, "Alt+%d Alt+F%d", i + 1, i + 1);
            add_name(out, cap, name);
        }
    }
    return strlen(out);
}

size_t rt_keymap_title(int key, RtLanguage language, char *out, size_t cap)
{
    const RtKeyInfo *info = rt_keys_info(key);
    RtKeyLabel label = {0};

    if ((out == NULL) || (cap == 0u))
    {
        return 0u;
    }
    if (info == NULL)
    {
        (void)snprintf(out, cap, "-");
        return strlen(out);
    }
    const bool labelled = (rt_keys_label(key, language, &label) == 1) && (label.primary != NULL) &&
                          (strcmp(label.primary, info->name) != 0);

    (void)snprintf(out, cap, "%-4s %s%s%s%s", info->grid, info->name, labelled ? " (" : "",
                   labelled ? label.primary : "", labelled ? ")" : "");
    return strlen(out);
}

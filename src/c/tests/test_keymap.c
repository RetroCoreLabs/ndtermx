/*
 * test_keymap.c - the keys a user can change, the text of a key list, and pasted text.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "test_support.h"

#include <string.h>

#include "retroterm/rt_keymap.h"
#include "retroterm/rt_keys.h"

static void test_alt(void)
{
    RtKeymap map;
    const int hjelp = rt_keys_find_name("HJELP");

    rt_keymap_defaults(&map);
    CHECK_INT(rt_keymap_alt(&map, 'H', false), hjelp);
    CHECK_INT(rt_keymap_alt(NULL, 'H', false), hjelp);
    CHECK_INT(rt_keymap_alt(&map, 'S', false), rt_keys_find_name("STRYK")); /* pc-keymap.json */
    map.key[1] = hjelp; /* slot 1 is S */
    map.key[0] = RT_KEYMAP_NONE;
    CHECK_INT(rt_keymap_alt(&map, 'S', false), hjelp);
    CHECK_INT(rt_keymap_alt(&map, 'H', false), RT_KEYMAP_NONE);
    /* With SHIFT, and on keys without a slot, the library's table always holds. */
    CHECK_INT(rt_keymap_alt(&map, 'S', true),
              (rt_keys_find_alt('S', true) >= 0) ? rt_keys_find_alt('S', true) : RT_KEYMAP_NONE);
    CHECK_INT(rt_keymap_alt(&map, '1', false), rt_keys_find_name("P1"));
    int count = 0;
    const RtKeymapSlot *slots = rt_keymap_slots(&count);

    CHECK_INT(count, RT_KEYMAP_SLOTS);
    CHECK_STR(slots[0].name, "Alt+H");
}

/* Home, End ... and the F keys, alone and with SHIFT (Ronny, 4 December 2026). */
static void test_plain(void)
{
    RtKeymap map;
    char line[40];
    char text[160];
    const int slutt = rt_keys_find_name("SLUTT");
    const int home = 30;     /* the first plain slot */
    const int shift_f1 = 47; /* Shift+F1 */

    rt_keymap_defaults(&map);
    CHECK_INT(rt_keymap_plain(&map, RT_HOST_HOME, 0u), RT_KEYMAP_DEFAULT);
    CHECK_INT(rt_keymap_plain(NULL, RT_HOST_HOME, 0u), RT_KEYMAP_DEFAULT);
    CHECK_INT(rt_keymap_take(&map, "key.Home", "SLUTT"), 0);
    CHECK_INT(rt_keymap_plain(&map, RT_HOST_HOME, 0u), slutt);
    CHECK_INT(rt_keymap_plain(&map, RT_HOST_HOME, RT_MOD_SHIFT), RT_KEYMAP_DEFAULT);
    CHECK(rt_keymap_line(&map, home, line, sizeof line) > 0u);
    CHECK_STR(line, "key.Home = G54");
    CHECK_INT(rt_keymap_take(&map, "KEY.shift+f1", "none"), 0);
    CHECK_INT(rt_keymap_plain(&map, RT_HOST_F1, RT_MOD_SHIFT), RT_KEYMAP_NONE);
    CHECK_INT(rt_keymap_plain(&map, RT_HOST_F1, 0u), RT_KEYMAP_DEFAULT);
    CHECK_INT(rt_keymap_plain(&map, RT_HOST_F1, RT_MOD_ALT), RT_KEYMAP_DEFAULT);
    CHECK(rt_keymap_line(&map, shift_f1, line, sizeof line) > 0u);
    CHECK_STR(line, "key.Shift+F1 = none");
    CHECK_INT(rt_keymap_take(&map, "key.F12", "G54"), RT_KEYS_E_UNKNOWN); /* the menu key */
    /* The changed Home is named after the plain keys the library knows. */
    (void)rt_keymap_sent_by(&map, slutt, text, sizeof text);
    CHECK_STR(text, "End Home Alt+X");
    CHECK_INT(rt_keymap_first(home), rt_keys_find_host(RT_HOST_HOME));
    CHECK_INT(rt_keymap_first(shift_f1), RT_KEYMAP_NONE);
    CHECK_INT(rt_keymap_first(0), rt_keys_find_name("HJELP"));
}

static void test_text_form(void)
{
    RtKeymap map;
    char line[40];

    rt_keymap_defaults(&map);
    CHECK_INT(rt_keymap_line(&map, 0, line, sizeof line), 0);
    CHECK_STR(line, "");
    CHECK_INT(rt_keymap_take(&map, "alt.H", "none"), 0);
    CHECK(rt_keymap_line(&map, 0, line, sizeof line) > 0u);
    CHECK_STR(line, "alt.H = none");
    CHECK_INT(rt_keymap_take(&map, "ALT.s", "hjelp"), 0); /* by name, any case */
    CHECK(rt_keymap_line(&map, 1, line, sizeof line) > 0u);
    CHECK_STR(line, "alt.S = G53"); /* written by number */
    CHECK_INT(rt_keymap_take(&map, "alt.S", "G54"), 0);
    CHECK_INT(map.key[1], rt_keys_find_name("SLUTT"));
    CHECK_INT(rt_keymap_take(&map, "model", "vt100"), RT_KEYS_E_UNKNOWN);
    CHECK_INT(rt_keymap_take(&map, "alt.1", "G53"), RT_KEYS_E_UNKNOWN); /* Alt+1 is P1, not changeable */
    CHECK_INT(rt_keymap_take(&map, "alt.H", "nokey"), RT_KEYS_E_ARGUMENT);
    CHECK_INT(map.key[0], RT_KEYMAP_NONE); /* unchanged by the bad value */
    CHECK_INT(rt_keymap_take(NULL, "alt.H", "G53"), RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_keymap_line(&map, RT_KEYMAP_SLOTS, line, sizeof line), 0);
}

static void test_key_list(void)
{
    RtKeymap map;
    char text[160];
    const int slutt = rt_keys_find_name("SLUTT");

    rt_keymap_defaults(&map);
    (void)rt_keymap_sent_by(&map, slutt, text, sizeof text);
    CHECK_STR(text, "End Alt+X");
    (void)rt_keymap_sent_by(NULL, rt_keys_find_name("P1"), text, sizeof text);
    CHECK_STR(text, "F1 Alt+1 Alt+F1"); /* F1 presses P1: src/shared/spec/tdv2200/pc-keymap.json */
    map.key[16] = RT_KEYMAP_NONE; /* slot 16 is X: Alt+X sends nothing now */
    (void)rt_keymap_sent_by(&map, slutt, text, sizeof text);
    CHECK_STR(text, "End");
    (void)rt_keymap_sent_by(&map, slutt, text, 3u); /* "End" does not fit: left out */
    CHECK_STR(text, "");
    (void)rt_keymap_title(slutt, RT_LANG_NORWEGIAN, text, sizeof text);
    CHECK_STR(text, "G54  SLUTT");
    (void)rt_keymap_title(rt_keys_find_grid("B48"), RT_LANG_NORWEGIAN, text, sizeof text);
    CHECK_STR(text, "B48  HOME"); /* the Norwegian key top of B48 is HOME too */
    (void)rt_keymap_title(rt_keys_find_grid("B48"), RT_LANG_NORWEGIAN, text, 6u);
    CHECK_STR(text, "B48  "); /* cut to the room given */
    (void)rt_keymap_title(-1, RT_LANG_NORWEGIAN, text, sizeof text);
    CHECK_STR(text, "-");
}

static void test_paste(void)
{
    uint8_t out[32];
    const RtEncoding tdv = rt_keys_encoding(RT_MODEL_TDV2200);

    /* AE, OE, AA of Norwegian go as [ \ ] (the 7-bit codes of rt_keys_char). */
    CHECK_INT(rt_keys_text("\xc3\x86\xc3\x98\xc3\x85", 6u, RT_LANG_NORWEGIAN, tdv, out, sizeof out),
              3);
    CHECK((out[0] == '[') && (out[1] == '\\') && (out[2] == ']'));
    /* Line ends as they are, as the C# emulator pastes. */
    CHECK_INT(rt_keys_text("a\r\nb", 4u, RT_LANG_USASCII, tdv, out, sizeof out), 4);
    CHECK(memcmp(out, "a\r\nb", 4u) == 0);
    /* Text that does not fit stops at a whole character. */
    CHECK_INT(rt_keys_text("abc", 3u, RT_LANG_USASCII, tdv, out, 2u), 2);
    CHECK((out[0] == 'a') && (out[1] == 'b'));
    /* A byte that is not UTF-8 goes as U+FFFD would, the rest is kept. */
    CHECK(rt_keys_text("\xffx", 2u, RT_LANG_USASCII, tdv, out, sizeof out) >= 2u);
    CHECK_INT(rt_keys_text(NULL, 3u, RT_LANG_USASCII, tdv, out, sizeof out), 0);
    CHECK_INT(rt_keys_text("a", 1u, RT_LANG_COUNT, tdv, out, sizeof out), 0);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"alt", test_alt},           {"plain", test_plain}, {"text_form", test_text_form},
        {"key_list", test_key_list}, {"paste", test_paste},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

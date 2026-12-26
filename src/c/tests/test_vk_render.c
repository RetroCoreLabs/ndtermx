/*
 * test_vk_render.c - the picture of the keyboard against the rules of rt_vk_render.h.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "retroterm/rt_vk_render.h"

#include <stdio.h>

#include "test_support.h"

#define MAX_W   2000
#define MAX_H   600
#define PADDING 0xDEADBEEFu
#define PANEL   0xFF2D2D30u
#define WHITE   0xFFF5F5F0u
#define PRESSED 0xFFC8C8C3u
#define GREEN   0xFF00DC00u
#define GREY    0xFF505050u
#define BLACK   0xFF000000u

static uint32_t s_pixels[MAX_H][MAX_W];
static uint32_t s_other[MAX_H][MAX_W];
static const RtSurface k_surface = {s_pixels, MAX_W, MAX_H, sizeof s_pixels[0], RT_PIXEL_ARGB32};

#define PIXEL(x, y, want) CHECK_INT(s_pixels[(y)][(x)], (want))

static int draw(const RtVKeyboard *keyboard, const RtLampState *lamps, uint32_t now_ms)
{
    for (int y = 0; y < MAX_H; y++)
    {
        for (int x = 0; x < MAX_W; x++)
        {
            s_pixels[y][x] = PADDING;
        }
    }
    return rt_vk_render(keyboard, lamps, 100, now_ms, &k_surface);
}

static RtVKey key_of(const char *grid, int *index)
{
    RtVKey vkey = {0};

    for (int i = 0; rt_vkeyboard_key(i, &vkey) > 0; i++)
    {
        if (strcmp(rt_keys_info(vkey.key)->grid, grid) == 0)
        {
            *index = i;
            return vkey;
        }
    }
    *index = -1;
    return vkey;
}

/* C1 is A: the key is 60 x 60, the label 8 x 14 in its middle. */
static void test_key(void)
{
    static const char *const k_a[14] = {"........", "..###...", ".#...#..", "#.....#.", "#.....#.",
                                        "#.....#.", "#######.", "#.....#.", "#.....#.", "#.....#.",
                                        "........", "........", "........", "........"};
    const RtVKeyboard keyboard = {.language = RT_LANG_NORWEGIAN};
    int index = 0;
    const RtVKey a = key_of("C1", &index);

    CHECK_INT(draw(&keyboard, NULL, 0u), 0);
    PIXEL(a.x, a.y, 0xFF808080u);
    PIXEL(a.x + 1, a.y + 1, 0xFFEBEBE1u);
    PIXEL(a.x + 6, a.y + 6, WHITE);
    PIXEL(a.x + 59, a.y + 59, 0xFF808080u);
    PIXEL(a.x + 60, a.y + 30, PANEL);
    for (int y = 0; y < 14; y++)
    {
        for (int x = 0; x < 8; x++)
        {
            CHECK_INT(s_pixels[a.y + 23 + y][a.x + 26 + x], (k_a[y][x] == '#') ? BLACK : WHITE);
        }
    }
    PIXEL(1578, 459, PANEL);
    PIXEL(1579, 0, PADDING);
    PIXEL(0, 460, PADDING);
}

static void test_colors(void)
{
    const RtVKeyboard keyboard = {.language = RT_LANG_NORWEGIAN};
    int index = 0;
    RtVKey vkey = {0};

    CHECK_INT(draw(&keyboard, NULL, 0u), 0);
    for (int i = 0; rt_vkeyboard_key(i, &vkey) > 0; i++)
    {
        static const uint32_t k_tops[3] = {WHITE, 0xFFE6C378u, 0xFFAA8255u};

        CHECK_INT(s_pixels[vkey.y + 7][vkey.x + 7], k_tops[rt_keys_info(vkey.key)->color]);
        index++;
    }
    CHECK_INT(index, rt_vkeyboard_count());
}

/* SHIFT changes the two SHIFT keys and nothing else. */
static void test_on(void)
{
    RtVKeyboard keyboard = {.language = RT_LANG_NORWEGIAN};
    int left = 0;
    int right = 0;
    int changed = 0;
    int other = 0;

    (void)key_of("B99", &left);
    (void)key_of("B11", &right);
    CHECK_INT(draw(&keyboard, NULL, 0u), 0);
    memcpy(s_other, s_pixels, sizeof s_pixels);
    keyboard.shift = true;
    CHECK_INT(draw(&keyboard, NULL, 0u), 0);
    for (int y = 0; y < 460; y++)
    {
        for (int x = 0; x < 1579; x++)
        {
            if (s_pixels[y][x] != s_other[y][x])
            {
                const int at = rt_vkeyboard_at(x, y);

                changed++;
                other += ((at != left) && (at != right)) ? 1 : 0;
            }
        }
    }
    CHECK(changed > 0);
    CHECK_INT(other, 0);
    const RtVKey shift = key_of("B99", &left);

    PIXEL(shift.x, shift.y, 0xFF00008Bu);
    PIXEL(shift.x + 7, shift.y + 7, PRESSED);
}

static void test_held(void)
{
    RtVKeyboard keyboard = {.language = RT_LANG_NORWEGIAN};
    int index = 0;
    const RtVKey a = key_of("C1", &index);

    keyboard.held = index + 1;
    CHECK_INT(draw(&keyboard, NULL, 0u), 0);
    PIXEL(a.x + 7, a.y + 7, PRESSED);
    PIXEL(a.x + 65 + 7, a.y + 7, WHITE);
}

static void test_lamps(void)
{
    const RtLampState lamps[RT_LAMPS] = {RT_LAMP_ON, RT_LAMP_OFF, RT_LAMP_BLINK, RT_LAMP_OFF};
    RtVKeyboard keyboard = {.language = RT_LANG_NORWEGIAN, .caps = true};
    int index = 0;
    const RtVKey caps = key_of("E0", &index);
    const RtVKey lock = key_of("C0", &index);

    CHECK_INT(draw(&keyboard, lamps, 499u), 0);
    PIXEL(85, 95, GREEN);
    PIXEL(215, 95, GREY);
    PIXEL(345, 95, GREEN);
    PIXEL(475, 95, GREY);
    PIXEL(85 + 9, 95, PANEL);
    PIXEL(caps.x + 7 + 5, caps.y + 30, GREEN); /* 88 / 12 and the radius */
    PIXEL(lock.x + 6 + 5, lock.y + 30, GREY);
    CHECK_INT(draw(&keyboard, lamps, 500u), 0);
    PIXEL(85, 95, GREEN);
    PIXEL(345, 95, GREY);
    CHECK_INT(draw(&keyboard, NULL, 0u), 0);
    PIXEL(85, 95, GREY);
}

/* At one pixel a unit every label of every language is shown whole. */
static void test_languages(void)
{
    for (int language = 0; language < RT_LANG_COUNT; language++)
    {
        const RtVKeyboard keyboard = {.language = (RtLanguage)language};

        CHECK_INT(draw(&keyboard, NULL, 0u), 0);
    }
}

static void test_sizes(void)
{
    const RtVKeyboard keyboard = {.language = RT_LANG_NORWEGIAN};
    RtSurface small = k_surface;
    int width = 0;
    int height = 0;
    int f54 = 0;
    const RtVKey vkey = key_of("F54", &f54);

    rt_vk_render_size(50, &width, &height);
    CHECK_INT(width, 789);
    CHECK_INT(height, 230);
    CHECK(rt_vk_render(&keyboard, NULL, 50, 0u, &k_surface) > 0); /* long labels are cut */
    CHECK_INT(rt_vk_render_at(50, (vkey.x + 30) / 2, (vkey.y + 30) / 2), f54);
    CHECK_INT(rt_vk_render_at(100, vkey.x, vkey.y), f54);
    CHECK_INT(rt_vk_render_at(200, 2 * vkey.x, 2 * vkey.y), f54);
    CHECK_INT(rt_vk_render_at(100, 1065, 5), RT_KEYS_E_UNKNOWN);
    CHECK_INT(rt_vk_render_at(100, -1, 5), RT_KEYS_E_UNKNOWN);
    CHECK_INT(rt_vk_render(&keyboard, NULL, 24, 0u, &k_surface), RT_RENDER_E_ARGUMENT);
    CHECK_INT(rt_vk_render(&keyboard, NULL, 401, 0u, &k_surface), RT_RENDER_E_ARGUMENT);
    CHECK_INT(rt_vk_render(NULL, NULL, 100, 0u, &k_surface), RT_RENDER_E_ARGUMENT);
    small.height = 459;
    CHECK_INT(rt_vk_render(&keyboard, NULL, 100, 0u, &small), RT_RENDER_E_SURFACE);
}

/* A font of the host that draws nothing and counts: lines, the labels it says it lacks, and
 * whether a line ever had the height 14 * percent / 100 and lay inside the keyboard. */
typedef struct
{
    int calls;
    int wrong;
    int line;
} FakeFont;

static int fake_draw(void *context, const RtSurface *surface, RtRect area, RtRect clip,
                     const char *utf8, uint32_t color)
{
    FakeFont *font = context;

    (void)surface;
    (void)color;
    font->calls++;
    font->wrong += ((area.h != font->line) || (area.x < clip.x) || (area.y < clip.y)) ? 1 : 0;
    /* "SLUTT" is said to lack a character: it must then come in the ROM font. */
    return (utf8[0] == 'S') && (utf8[1] == 'L') ? -1 : 0;
}

/* The labels go to the host's font at any scale; a label it lacks is drawn in the ROM font. */
static void test_font(void)
{
    RtVKeyboard keyboard = {.language = RT_LANG_NORWEGIAN};
    FakeFont fake = {.line = (14 * 125) / 100};
    const RtVkFont font = {fake_draw, &fake};
    int index = 0;
    const RtVKey slutt = key_of("G54", &index);
    int dark = 0;

    for (int y = 0; y < MAX_H; y++)
    {
        for (int x = 0; x < MAX_W; x++)
        {
            s_pixels[y][x] = PADDING;
        }
    }
    CHECK_INT(rt_vk_render_font(&keyboard, NULL, 125, 0u, &k_surface, &font), 0);
    CHECK(fake.calls > 100);
    CHECK_INT(fake.wrong, 0);
    /* SLUTT in the ROM font: black pixels on its key top */
    for (int y = (slutt.y * 5) / 4; y < (((slutt.y + slutt.height) * 5) / 4); y++)
    {
        for (int x = (slutt.x * 5) / 4; x < (((slutt.x + slutt.width) * 5) / 4); x++)
        {
            dark += (s_pixels[y][x] == 0xFF000000u) ? 1 : 0;
        }
    }
    CHECK(dark > 0);
    /* NULL font: the same as rt_vk_render */
    CHECK_INT(rt_vk_render_font(&keyboard, NULL, 100, 0u, &k_surface, NULL), 0);
}

/* Keys of the PC light the keys they reach, as MirrorKeyEvent of the C# RetroTerm. */
static void test_mirror(void)
{
    int found[2] = {0, 0};
    int h = 0;
    int hjelp = 0;
    int shift = 0;
    int slutt = 0;
    int home = 0;
    RtKeymap map;
    RtVKeyboard keyboard = {.language = RT_LANG_NORWEGIAN};

    (void)key_of("C6", &h);
    (void)key_of("G53", &hjelp);
    (void)key_of("B99", &shift);
    (void)key_of("G54", &slutt);
    (void)key_of("B48", &home);
    CHECK_INT(rt_vkeyboard_count() <= RT_VK_KEYS_MAX, 1);
    CHECK_INT(rt_vkeyboard_mirror(NULL, 'H', 0u, found, 2), 1);
    CHECK_INT(found[0], h);
    /* ALT and H: HJELP by the bindings, and the H key itself */
    CHECK_INT(rt_vkeyboard_mirror(NULL, 'H', RT_MOD_ALT, found, 2), 2);
    CHECK_INT(found[0], hjelp);
    CHECK_INT(found[1], h);
    CHECK_INT(rt_vkeyboard_mirror(NULL, RT_HOST_LSHIFT, 0u, found, 2), 1);
    CHECK_INT(found[0], shift);
    /* Home given SLUTT in the keymap: SLUTT and HOME */
    rt_keymap_defaults(&map);
    CHECK_INT(rt_keymap_take(&map, "key.Home", "SLUTT"), 0);
    CHECK_INT(rt_vkeyboard_mirror(&map, RT_HOST_HOME, 0u, found, 2), 2);
    CHECK_INT(found[0], slutt);
    CHECK_INT(found[1], home);
    CHECK_INT(rt_vkeyboard_mirror(NULL, 'H', 0u, found, 1), 0); /* too little room */
    /* lit keys are on until let go, or until all are put back */
    rt_vkeyboard_light(&keyboard, h, true);
    rt_vkeyboard_light(&keyboard, hjelp, true);
    CHECK(rt_vkeyboard_is_on(&keyboard, h));
    rt_vkeyboard_light(&keyboard, h, false);
    CHECK(!rt_vkeyboard_is_on(&keyboard, h));
    CHECK(rt_vkeyboard_is_on(&keyboard, hjelp));
    rt_vkeyboard_light_none(&keyboard);
    CHECK(!rt_vkeyboard_is_on(&keyboard, hjelp));
    rt_vkeyboard_light(&keyboard, RT_VK_KEYS_MAX, true); /* left out, no crash */
}

/* The character a key types for a VT100 that shows this keyboard. */
static void test_char(void)
{
    const RtLanguage no = RT_LANG_NORWEGIAN;

    CHECK_INT(rt_vkeyboard_char(rt_keys_find_grid("C1"), no, false, false), 'a');
    CHECK_INT(rt_vkeyboard_char(rt_keys_find_grid("C1"), no, true, false), 'A');
    CHECK_INT(rt_vkeyboard_char(rt_keys_find_grid("C1"), no, false, true), 'A');
    CHECK_INT(rt_vkeyboard_char(rt_keys_find_grid("C1"), no, true, true), 'a');
    CHECK_INT(rt_vkeyboard_char(rt_keys_find_grid("C11"), no, false, false), 0xE6); /* ae */
    CHECK_INT(rt_vkeyboard_char(rt_keys_find_grid("D11"), no, true, false), 0xC5);  /* AA */
    CHECK_INT(rt_vkeyboard_char(rt_keys_find_grid("E2"), no, false, false), '2');
    CHECK_INT(rt_vkeyboard_char(rt_keys_find_grid("E2"), no, true, false), '"');
    CHECK_INT(rt_vkeyboard_char(rt_keys_find_grid("A5"), no, false, false), ' ');
    CHECK_INT(rt_vkeyboard_char(rt_keys_find_grid("G53"), no, false, false), 0); /* HJELP */
    CHECK_INT(rt_vkeyboard_char(rt_keys_find_grid("C13"), no, false, false), 0); /* RETURN */
    CHECK_INT(rt_vkeyboard_char(-1, no, false, false), 0);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"key", test_key},     {"colors", test_colors}, {"on", test_on},
        {"held", test_held},   {"lamps", test_lamps},   {"languages", test_languages},
        {"sizes", test_sizes}, {"font", test_font},     {"mirror", test_mirror},
        {"char", test_char},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

/*
 * test_key_font.c - the TrueType fonts of ndtermx: the labels of the drawn keyboard in DejaVu
 * Sans (key_font.c) fit their keys whole from the smallest keyboard to the largest, and the
 * screen font (screen_font.c) draws what it has and hands the rest to the ROM font.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <SDL.h>
#include <stdlib.h>

#include "key_font.h"
#include "screen_font.h"
#include "retroterm/rt_vk_render.h"
#include "test_support.h"

/* Draw the keyboard in every language at a scale; returns the labels not shown whole. */
static int cut_at(int percent)
{
    int width = 0;
    int height = 0;
    int cut = 0;
    const RtVkFont font = {key_font_draw, NULL};

    rt_vk_render_size(percent, &width, &height);
    RtSurface surface = {calloc((size_t)width * (size_t)height, 4u), width, height,
                         (size_t)width * 4u, RT_PIXEL_ARGB32};

    if (surface.pixels == NULL)
    {
        return -1;
    }
    for (int language = 0; language < (int)RT_LANG_COUNT; language++)
    {
        const RtVKeyboard keyboard = {.language = (RtLanguage)language};

        cut += rt_vk_render_font(&keyboard, NULL, percent, 0u, &surface, &font);
    }
    free(surface.pixels);
    return cut;
}

/* From 48 percent, the smallest keyboard ndtermx draws (KEYS_PERCENT_MIN in ndtermx/main.c), no
 * label is cut; at 46 percent one is, which is why 48 is the smallest. */
static void test_fits(void)
{
    CHECK_INT(key_font_open(), 0);
    CHECK(cut_at(46) > 0);
    CHECK_INT(cut_at(48), 0);
    CHECK_INT(cut_at(81), 0);
    CHECK_INT(cut_at(100), 0);
    CHECK_INT(cut_at(162), 0);
    key_font_close();
}

/* A label the font lacks a character of goes back to the library (-1); an empty label is 0. */
static void test_missing(void)
{
    uint32_t pixels[64 * 32];
    const RtSurface surface = {pixels, 64, 32, 64u * 4u, RT_PIXEL_ARGB32};
    const RtRect area = {0, 0, 64, 20};

    CHECK_INT(key_font_open(), 0);
    CHECK_INT(key_font_draw(NULL, &surface, area, area, "\xEE\x80\x80", 0xFF000000u), -1);
    CHECK_INT(key_font_draw(NULL, &surface, area, area, "", 0xFF000000u), 0);
    CHECK_INT(key_font_draw(NULL, &surface, area, area, "HJELP", 0xFF000000u), 0);
    key_font_close();
}

/* The screen font: built-in DejaVu Sans Mono, a file that is not there, and the ROM font. */
static void test_screen(void)
{
    static uint32_t pixels[28 * 16];
    const RtSurface surface = {pixels, 16, 28, 16u * 4u, RT_PIXEL_ARGB32};
    const RtRect cell = {0, 0, 16, 28};
    int ink = 0;

    CHECK_INT(key_font_open(), 0);
    CHECK_INT(screen_font_choose("truetype"), 1);
    CHECK_INT(screen_font_draw(NULL, &surface, cell, cell, 'A', false, 0xFFFFFFFFu), 0);
    for (int i = 0; i < (28 * 16); i++)
    {
        ink += (pixels[i] != 0u) ? 1 : 0;
    }
    CHECK(ink > 10); /* the A is drawn */
    CHECK_INT(screen_font_draw(NULL, &surface, cell, cell, 0xE000u, false, 0xFFFFFFFFu), -1);
    CHECK_INT(screen_font_draw(NULL, &surface, cell, cell, 'B', true, 0xFFFFFFFFu), 0);
    CHECK_INT(screen_font_choose("no-such-font.ttf"), -1);
    CHECK_INT(screen_font_draw(NULL, &surface, cell, cell, 'A', false, 0xFFFFFFFFu), -1);
    CHECK_INT(screen_font_choose("rom"), 0);
    CHECK_INT(screen_font_draw(NULL, &surface, cell, cell, 'A', false, 0xFFFFFFFFu), -1);
    screen_font_close();
    key_font_close();
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"fits", test_fits}, {"missing", test_missing}, {"screen", test_screen}};

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

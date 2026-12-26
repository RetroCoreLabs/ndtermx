/*
 * test_arguments.c - every public function that takes a pointer is called with NULL.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * A program must not be able to crash the library with a pointer it forgot to set. Each call
 * here gives NULL for one or all of the pointers and checks the answer that the header promises.
 * A pointer that the header allows to be NULL (the switches and callbacks of a new terminal, the
 * lamps of the drawn keyboard, the paint job) is given as NULL too.
 */
#include "test_support.h"

#include "retroterm/rt_keys.h"
#include "retroterm/rt_render.h"
#include "retroterm/rt_screen.h"
#include "retroterm/rt_vk_render.h"
#include "retroterm/rt_vkeyboard.h"

static void test_terminal(void)
{
    RtState state = {.row = 7};
    size_t length = 9u;
    const uint8_t byte = 'A';
    RtTerm *t = rt_term_create(RT_MODEL_TDV2200, NULL, NULL);

    CHECK(t != NULL);
    CHECK(rt_term_init(NULL, 0u, RT_MODEL_VT100, NULL, NULL) == NULL);
    rt_term_destroy(NULL);
    rt_term_reset(NULL);
    rt_term_feed(NULL, &byte, 1u);
    rt_term_feed(t, NULL, 1u);
    rt_term_state(t, &state);
    CHECK_INT(state.col, 0); /* nothing was fed */
    rt_term_clear_key(NULL);
    CHECK_INT(rt_term_model(NULL), RT_MODEL_TDV2200);
    CHECK_INT(rt_term_rows(NULL), 0);
    CHECK_INT(rt_term_cols(NULL), 0);
    CHECK(rt_term_row(NULL, 0) == NULL);
    CHECK_INT(rt_term_line_size(NULL, 0), RT_LINE_SINGLE);
    CHECK_INT(rt_term_version(NULL), 0);
    CHECK_INT(rt_term_row_version(NULL, 0), 0);
    CHECK_INT(rt_term_lamp(NULL, 0), RT_LAMP_OFF);
    CHECK_INT(rt_term_unhandled(NULL), 0);
    rt_term_state(NULL, &state);
    CHECK_INT(state.row, 0); /* all zero */
    rt_term_state(t, NULL);
    CHECK(rt_term_push_key(NULL, 1, &length) == NULL);
    CHECK_INT(length, 0);
    CHECK(rt_term_push_key(t, 1, NULL) == NULL);
    CHECK_INT(rt_cell_unicode(NULL), 0);
    rt_term_destroy(t);
}

static void test_screen(void)
{
    static RtScreen screen;
    RtTerm *t = rt_term_create(RT_MODEL_VT100, NULL, NULL);
    char text[8] = "x";

    CHECK(t != NULL);
    CHECK(!rt_term_copy(NULL, &screen));
    CHECK(!rt_term_copy(t, NULL));
    CHECK_INT(rt_screen_text(NULL, NULL, text, sizeof text), 0);
    CHECK_INT(text[0], 0);
    CHECK(rt_term_copy(t, &screen));
    CHECK_INT(rt_screen_text(&screen, NULL, NULL, 0u), 23); /* 23 line ends of 24 empty rows */
    rt_term_destroy(t);
}

static void test_render(void)
{
    static RtScreen screen;
    static RtPainter painter;
    static uint32_t pixels[8];
    const RtSurface surface = {pixels, 2, 2, 8u, RT_PIXEL_ARGB32};
    const RtLook look = rt_render_look(RT_MODEL_VT100);
    int a = 5;
    int b = 6;

    rt_render_size(NULL, &look, &a, &b);
    CHECK_INT(a, 0);
    CHECK_INT(b, 0);
    rt_render_size(&screen, NULL, &a, &b);
    rt_render_size(&screen, &look, NULL, NULL);
    CHECK_INT(rt_render_paint(NULL, &screen, &look, &surface, NULL), RT_RENDER_E_ARGUMENT);
    CHECK_INT(rt_render_paint(&painter, NULL, &look, &surface, NULL), RT_RENDER_E_ARGUMENT);
    CHECK_INT(rt_render_paint(&painter, &screen, NULL, &surface, NULL), RT_RENDER_E_ARGUMENT);
    CHECK_INT(rt_render_paint(&painter, &screen, &look, NULL, NULL), RT_RENDER_E_ARGUMENT);
    CHECK(rt_render_next(NULL, 0u) == UINT32_MAX);
    CHECK(!rt_render_cell_at(NULL, &look, 0, 0, &a, &b));
    CHECK(!rt_render_cell_at(&screen, NULL, 0, 0, &a, &b));
    CHECK(!rt_render_cell_at(&screen, &look, 0, 0, NULL, &b));
    CHECK(!rt_render_cell_at(&screen, &look, 0, 0, &a, NULL));
}

static void test_keys(void)
{
    const RtKeyModes modes = {.extended = true};
    RtKeyLabel label;
    uint8_t out[RT_KEYS_MAX];
    const int key = rt_keys_find_grid("G53");

    CHECK(!rt_keys_modes(NULL, RT_LANG_GERMAN).extended);
    CHECK_INT(rt_keys_modes(NULL, RT_LANG_GERMAN).language, RT_LANG_GERMAN);
    CHECK_INT(rt_keys_find_grid(NULL), RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_keys_find_name(NULL), RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_keys_label(key, RT_LANG_NORWEGIAN, NULL), RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_keys_label(key, RT_LANG_NORWEGIAN, &label), 1);
    CHECK_INT(rt_keys_tdv_code(key, 0u, NULL, out, sizeof out), RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_keys_tdv_code(key, 0u, &modes, NULL, sizeof out), RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_keys_tdv_press(key, 0u, NULL, out, sizeof out), RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_keys_tdv_press(key, 0u, &modes, NULL, sizeof out), RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_keys_tdv_host(72, 0u, NULL, out, sizeof out).bytes, RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_keys_tdv_host(72, 0u, &modes, NULL, sizeof out).bytes, RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_keys_vt100_host(112, 0u, NULL, out, sizeof out), RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_keys_vt100_host(112, 0u, &modes, NULL, sizeof out), RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_keys_char('a', 0u, RT_LANG_USASCII, RT_ENCODING_8BIT, NULL, sizeof out),
              RT_KEYS_E_ARGUMENT);
}

static void test_keyboard(void)
{
    static uint32_t pixels[8];
    const RtSurface surface = {pixels, 2, 2, 8u, RT_PIXEL_ARGB32};
    RtVKeyboard keyboard = {.language = RT_LANG_NORWEGIAN};
    uint8_t out[RT_KEYS_MAX];
    const char *label = NULL;
    int a = 5;
    int b = 6;

    CHECK_INT(rt_vkeyboard_key(0, NULL), RT_KEYS_E_ARGUMENT);
    rt_vkeyboard_size(NULL, &b);
    rt_vkeyboard_size(&a, NULL);
    rt_vkeyboard_size(&a, &b);
    CHECK((a > 0) && (b > 0));
    CHECK_INT(rt_vkeyboard_lamp(0, NULL, &b, &label), RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_vkeyboard_lamp(0, &a, NULL, &label), RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_vkeyboard_lamp(0, &a, &b, NULL), RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_vkeyboard_press(NULL, 0, 0u, out, sizeof out).bytes, RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_vkeyboard_press(&keyboard, 0, 0u, NULL, sizeof out).bytes, RT_KEYS_E_ARGUMENT);
    CHECK_INT(rt_vkeyboard_mods(NULL), 0);
    CHECK(!rt_vkeyboard_is_on(NULL, 0));
    rt_vk_render_size(100, NULL, &b);
    rt_vk_render_size(100, &a, NULL);
    CHECK_INT(rt_vk_render(NULL, NULL, 100, 0u, &surface), RT_RENDER_E_ARGUMENT);
    CHECK_INT(rt_vk_render(&keyboard, NULL, 100, 0u, NULL), RT_RENDER_E_ARGUMENT);
    CHECK_INT(rt_vk_render(&keyboard, NULL, 100, 0u, &surface), RT_RENDER_E_SURFACE);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"terminal", test_terminal}, {"screen", test_screen},     {"render", test_render},
        {"keys", test_keys},         {"keyboard", test_keyboard},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

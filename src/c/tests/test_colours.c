/*
 * test_colours.c - the colour sets and their text form.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "test_support.h"

#include "retroterm/rt_colours.h"

static void test_sets(void)
{
    int count = 0;
    const RtColourSet *sets = rt_colours_sets(&count);
    const RtLook look = rt_render_look(RT_MODEL_TDV2200);

    CHECK_INT(count, 12);
    CHECK_STR(sets[0].name, "RetroTerm");
    /* set 0 is the look the library had before colours could be chosen */
    CHECK(sets[0].foreground == look.foreground);
    CHECK(sets[0].background == look.background);
}

static void test_text(void)
{
    RtColours colours;
    RtLook look = rt_render_look(RT_MODEL_TDV2200);
    char text[32];
    uint32_t color = 0u;

    rt_colours_defaults(&colours);
    CHECK_INT(rt_colours_take(&colours, "amber"), 0);
    CHECK_INT((int)rt_colours_text(&colours, text, sizeof text), 5);
    CHECK_STR(text, "Amber");
    rt_colours_apply(&colours, &look);
    CHECK(look.foreground == 0xFFFFBF00u);
    CHECK(look.cursor == 0xFFFFBF00u);
    CHECK_INT(rt_colours_take(&colours, "#00ff88  102030"), 0);
    CHECK_INT(colours.set, RT_COLOURS_OWN);
    CHECK((int)rt_colours_text(&colours, text, sizeof text) > 0);
    CHECK_STR(text, "#00FF88 #102030");
    CHECK_INT(rt_colours_take(&colours, "Green Phosphor"), 0);
    CHECK_INT(colours.set, 6);
    /* bad values change nothing */
    CHECK_INT(rt_colours_take(&colours, "#00FF8"), -1);
    CHECK_INT(rt_colours_take(&colours, "#00FF88"), -1);
    CHECK_INT(rt_colours_take(&colours, "Pink"), -1);
    CHECK_INT(colours.set, 6);
    CHECK_INT(rt_colours_hex("#0a0B0c", &color), 0);
    CHECK(color == 0xFF0A0B0Cu);
    CHECK_INT(rt_colours_hex("0A0B0CX", &color), -1);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {{"sets", test_sets}, {"text", test_text}};

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

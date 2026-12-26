/*
 * test_fonts.c - glyphs against pictures drawn by hand from src/web/shared/fonts.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <stdio.h>

#include "../shared/terminal/font_internal.h"
#include "../shared/terminal/term_internal.h"
#include "test_support.h"

static const uint8_t *glyph(RtModel model, int font, uint32_t codepoint)
{
    RtCell cell = {.codepoint = codepoint, .font = (uint8_t)font};

    return rt_font_glyph(model, &cell);
}

static void check_rows(const uint8_t *got, const char *const *want, int rows, int line)
{
    char text[9] = "";

    check_true(got != NULL, line, "there is a glyph");
    for (int row = 0; (got != NULL) && (row < rows); row++)
    {
        for (int col = 0; col < 8; col++)
        {
            text[col] = (((got[row] >> (7 - col)) & 1) != 0) ? '#' : '.';
        }
        check_str(text, want[row], line);
    }
}

#define CHECK_TDV(got, want) check_rows((got), (want), RT_TDV_HEIGHT, __LINE__)
#define CHECK_VT(got, want)  check_rows((got), (want), RT_VT_HEIGHT, __LINE__)

// clang-format off
static const char *const k_a[RT_TDV_HEIGHT] = {
    "........", "..###...", ".#...#..", "#.....#.", "#.....#.", "#.....#.", "#######.",
    "#.....#.", "#.....#.", "#.....#.", "........", "........", "........", "........"};
static const char *const k_bracket[RT_TDV_HEIGHT] = {
    "........", "..####..", "..#.....", "..#.....", "..#.....", "..#.....", "..#.....",
    "..#.....", "..#.....", "..####..", "........", "........", "........", "........"};
static const char *const k_ae[RT_TDV_HEIGHT] = {
    "........", ".######.", "#..#....", "#..#....", "#..#....", "#######.", "#..#....",
    "#..#....", "#..#....", "#..####.", "........", "........", "........", "........"};
static const char *const k_o_dots[RT_TDV_HEIGHT] = {
    "........", ".#...#..", "........", ".#####..", "#.....#.", "#.....#.", "#.....#.",
    "#.....#.", "#.....#.", ".#####..", "........", "........", "........", "........"};
static const char *const k_sharp_s[RT_TDV_HEIGHT] = {
    "........", ".####...", ".#..#...", ".#..#...", ".###....", ".#..#...", ".#..#...",
    ".#..#...", ".###....", ".#......", ".#......", ".#......", "........", "........"};
static const char *const k_corner[RT_TDV_HEIGHT] = { /* set 2, 61: up and right */
    "....#...", "....#...", "....#...", "....#...", "....#...", "....#...", "....#...",
    "....####", "........", "........", "........", "........", "........", "........"};
static const char *const k_vt_a[RT_VT_HEIGHT] = {
    "........", "...#....", "..#.#...", ".#...#..", "#.....#.",
    "#######.", "#.....#.", "#.....#.", "........", "........"};
static const char *const k_vt_corner[RT_VT_HEIGHT] = {
    "...#....", "...#....", "...#....", "...#....", "...#####",
    "........", "........", "........", "........", "........"};
static const char *const k_scan1[RT_VT_HEIGHT] = {
    "########", "........", "........", "........", "........",
    "........", "........", "........", "........", "........"};
// clang-format on

static void test_tdv(void)
{
    CHECK_TDV(glyph(RT_MODEL_TDV2200, 0, 'A'), k_a);
    CHECK_TDV(glyph(RT_MODEL_TDV2200, 2, 0x61u), k_corner);
    CHECK(glyph(RT_MODEL_TDV2200, 4, 0x0Du) == g_rt_font_tdv2200[384 + 0x0D]);
    CHECK(glyph(RT_MODEL_TDV2200, 3, 0x7Eu) == g_rt_font_tdv2200[256 + 0x7E]);
}

/*
 * A national position (# $ % & ' @ [ \ ] ^ _ ` { | } ~) is drawn as the ROM picture 100h + the
 * byte the terminal stores for it, the table at U93 2A2C by position and national column (U93
 * 2B2C; src/c/shared/terminal/tdv2200.c store_bytes), as the 2200/9 S does: the stored attribute
 * byte has bits 6-7 = 1, page 1 of the character ROM. Each of the 12 national columns of the set-up
 * list (CSI n U, n = column + 1, U93 34F0), every position; and [ of each column against the ROM's
 * own rows (965115 -2-, read 22 December 2026). The text of the cell stays the letter.
 */
static void check_bytes(const uint8_t *got, const uint8_t *want, int line);

static void test_national(void)
{
    static const char k_positions[] = "#$%&'@[\\]^_`{|}~";
    /* the stored byte of [ for national columns 0 to 11 (U93 2A8C-2A97) and its picture */
    static const uint8_t k_bracket_byte[12] = {0x02u, 0x02u, 0x0Bu, 0x02u, 0x2Du, 0x14u,
                                               0x0Bu, 0x2Du, 0x1Fu, 0x14u, 0x0Bu, 0x3Du};
    // clang-format off
    static const struct
    {
        uint8_t byte;
        uint8_t rows[RT_TDV_HEIGHT];
    } k_rom[] = { /* U63 965115 -2-, pictures 102, 10B, 12D, 114, 11F and 13D, scan lines 1-14 */
        {0x02u, {0x00, 0x7E, 0x90, 0x90, 0x90, 0xFE, 0x90, 0x90, 0x90, 0x9E, 0x00, 0x00, 0x00, 0x00}},
        {0x0Bu, {0x00, 0x44, 0x00, 0x38, 0x44, 0x82, 0xFE, 0x82, 0x82, 0x82, 0x00, 0x00, 0x00, 0x00}},
        {0x2Du, {0x00, 0x3C, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x3C, 0x00, 0x00, 0x00, 0x00}},
        {0x14u, {0x00, 0x30, 0x48, 0x48, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
        {0x1Fu, {0x00, 0x3C, 0x42, 0x80, 0x80, 0x80, 0x80, 0x80, 0x42, 0x3C, 0x10, 0x08, 0x04, 0x18}},
        {0x3Du, {0x00, 0xE0, 0x40, 0x7C, 0x42, 0x42, 0x42, 0x7C, 0x40, 0xE0, 0x00, 0x00, 0x00, 0x00}},
    };
    // clang-format on
    const RtSwitches on = {.extended = true, .grm = RT_GRM_SGR};

    for (int column = 0; column < 12; column++)
    {
        Fixture f = open_fixture(RT_MODEL_TDV2200, &on);
        char text[48];

        (void)snprintf(text, sizeof text, "\x1b[%dU%s", column + 1, k_positions);
        put(&f, text);
        for (int at = 0; at < 16; at++)
        {
            const RtCell *const cell = &rt_term_row(f.t, 0)[at];
            const unsigned picture = 0x100u + g_rt_tdv_national_store[at][column];

            check_true(rt_font_glyph(RT_MODEL_TDV2200, cell) == g_rt_font_tdv2200[picture],
                       __LINE__, text + 4);
            check_int((int)rt_cell_unicode(cell), (unsigned char)k_positions[at], __LINE__,
                      "the text stays the character");
        }
        const uint8_t *const bracket = rt_font_glyph(RT_MODEL_TDV2200, &rt_term_row(f.t, 0)[6]);

        for (size_t i = 0u; i < (sizeof k_rom / sizeof k_rom[0]); i++)
        {
            if (k_rom[i].byte == k_bracket_byte[column])
            {
                check_bytes(bracket, k_rom[i].rows, __LINE__);
            }
        }
        close_fixture(&f);
    }
    /* ESC % N: [ is drawn as the ROM's AE (column 0, stored 02), and its text is AE */
    const RtSwitches norwegian = {.extended = true, .grm = RT_GRM_SGR,
                                  .national = RT_NATIONAL_NORWEGIAN};
    Fixture f = open_fixture(RT_MODEL_TDV2200, &norwegian);

    put(&f, "[A");
    CHECK_TDV(rt_font_glyph(RT_MODEL_TDV2200, &rt_term_row(f.t, 0)[0]), k_ae);
    check_int((int)rt_cell_unicode(&rt_term_row(f.t, 0)[0]), 0xC6, __LINE__, "text AE");
    CHECK_TDV(rt_font_glyph(RT_MODEL_TDV2200, &rt_term_row(f.t, 0)[1]), k_a);
    close_fixture(&f);
    CHECK_TDV(glyph(RT_MODEL_TDV2200, 0, '['), k_bracket);
}

/* Characters that came as UTF-8, and the labels of the keyboard. */
static void test_unicode(void)
{
    CHECK_TDV(glyph(RT_MODEL_TDV2200, 0, 0xC6u), k_ae);
    CHECK_TDV(rt_font_tdv_unicode(0xD6u), k_o_dots);
    CHECK_TDV(rt_font_tdv_unicode(0xDFu), k_sharp_s);
    CHECK_TDV(rt_font_tdv_unicode(0x2514u), k_corner);
    CHECK(rt_font_tdv_unicode(0xA7u) == g_rt_font_tdv2200[128 + 0x75]);
    CHECK(rt_font_tdv_unicode(0x2192u) == g_rt_font_tdv2200[128 + 0x79]);
    CHECK(rt_font_tdv_unicode(0x00C0u) == g_rt_font_tdv2200[256 + 0x40]);
    CHECK(rt_font_tdv_unicode(0x20ACu) == NULL);
    CHECK(rt_font_tdv_unicode(0x1F600u) == NULL);
}

static void test_vt100(void)
{
    CHECK_VT(glyph(RT_MODEL_VT100, 0, 'A'), k_vt_a);
    CHECK_VT(glyph(RT_MODEL_VT100, 0, 0x2514u), k_vt_corner);
    CHECK_VT(glyph(RT_MODEL_VT100, 0, 0x23BAu), k_scan1);
    CHECK(glyph(RT_MODEL_VT100, 0, 0xA3u) == g_rt_font_vt100[0x1E]);
    CHECK(glyph(RT_MODEL_VT100, 0, 0xC6u) == NULL);
}

/* The rows of a glyph, as numbers. */
static void check_bytes(const uint8_t *got, const uint8_t *want, int line)
{
    for (int r = 0; r < RT_TDV_HEIGHT; r++)
    {
        check_int((got != NULL) ? got[r] : -1, want[r], line, "row");
    }
}

/* ESC A to ESC L, drawn as ROM picture page x 100h + the stored byte (the TDV firmware session's
   answer of 18 December 2026). The rows are the ROM's own bytes (965115 -2-, read with
   src/c/tools/gen-tdv-font.py). Code 20h in a page is a picture, never a space. */
static void test_pages(void)
{
    static const uint8_t k_hash[RT_TDV_HEIGHT] = {0x28, 0x28, 0x28, 0xFE, 0x28, 0xFE, 0x28,
                                                  0x28, 0x28, 0x00, 0x00, 0x00, 0x00, 0x00};
    static const uint8_t k_heart[RT_TDV_HEIGHT] = {0x00, 0x00, 0x00, 0x00, 0x6C, 0x92, 0x82,
                                                   0x44, 0x28, 0x10, 0x00, 0x00, 0x00, 0x00};
    static const uint8_t k_grid[RT_TDV_HEIGHT] = {0x00, 0x54, 0x00, 0x00, 0x00, 0x54, 0x00,
                                                  0x00, 0x00, 0x54, 0x00, 0x00, 0x00, 0x00};
    static const struct
    {
        const char *bytes;
        unsigned picture;
    } k_cases[] = {
        {"\x1b" "A ", 0x100u}, {"\x1b" "B ", 0x140u}, {"\x1b" "H ", 0x2C0u},
        {"\x1b" "H$", 0x2C4u}, {"\x1b" "J0", 0x350u}, {"\x1b" "L ", 0x3C0u},
        {"\x1b" "L_", 0x3FFu},
    };
    const RtSwitches on = {.extended = true, .grm = RT_GRM_SGR};

    for (size_t i = 0u; i < (sizeof k_cases / sizeof k_cases[0]); i++)
    {
        Fixture f = open_fixture(RT_MODEL_TDV2200, &on);

        put(&f, k_cases[i].bytes);
        const RtCell *const cell = &rt_term_row(f.t, 0)[0];

        check_int(cell->font, RT_FONT_PAGE, __LINE__, k_cases[i].bytes + 1);
        check_true(rt_font_glyph(RT_MODEL_TDV2200, cell) ==
                       g_rt_font_tdv2200[k_cases[i].picture],
                   __LINE__, k_cases[i].bytes + 1);
        close_fixture(&f);
    }
    check_bytes(g_rt_font_tdv2200[0x100], k_hash, __LINE__);
    check_bytes(g_rt_font_tdv2200[0x2C0], k_heart, __LINE__);
    for (unsigned p = 0x3FAu; p <= 0x3FFu; p++)
    {
        check_bytes(g_rt_font_tdv2200[p], k_grid, __LINE__);
    }
    /* Extended Control off (state A): ESC A is not a page, the letter is drawn as text */
    const RtSwitches off = {.extended = false, .grm = RT_GRM_SGR};
    Fixture f = open_fixture(RT_MODEL_TDV2200, &off);

    put(&f, "\x1b" "Aa");
    check_true(rt_term_row(f.t, 0)[0].font != RT_FONT_PAGE, __LINE__, "state A");
    close_fixture(&f);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"tdv", test_tdv},
        {"national", test_national},
        {"unicode", test_unicode},
        {"vt100", test_vt100},
        {"pages", test_pages},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

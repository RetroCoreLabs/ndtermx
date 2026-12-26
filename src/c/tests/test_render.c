/*
 * test_render.c - pictures drawn by hand from the glyph tables and the rules of rt_render.h.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "retroterm/rt_render.h"

#include <stdio.h>

#include "test_support.h"

#define MAX_W   1100
#define MAX_H   500
#define PADDING 0xDEADBEEFu
#define FG      0xFF00FF88u
#define BG      0xFF001911u
#define SEL     0xFF444488u

typedef struct
{
    Fixture f;
    RtScreen screen;
    RtPainter painter;
    RtLook look;
    RtSelection selection;
    RtSurface surface;
    RtRect rects[RT_MAX_ROWS];
} Picture;

static uint32_t s_pixels[MAX_H][MAX_W];

static void open_picture(Picture *p, RtModel model)
{
    memset(p, 0, sizeof *p);
    p->f = open_fixture(model, NULL);
    p->look = rt_render_look(model);
    p->look.scale_y = 1;
    p->surface = (RtSurface){s_pixels, MAX_W, MAX_H, sizeof s_pixels[0], RT_PIXEL_ARGB32};
    for (int y = 0; y < MAX_H; y++)
    {
        for (int x = 0; x < MAX_W; x++)
        {
            s_pixels[y][x] = PADDING;
        }
    }
}

static int paint(Picture *p, uint32_t now_ms)
{
    (void)rt_term_copy(p->f.t, &p->screen); /* unchanged is no fault here */
    const RtPaint job = {
        .selection = &p->selection, .now_ms = now_ms, .rects = p->rects, .max_rects = RT_MAX_ROWS};

    return rt_render_paint(&p->painter, &p->screen, &p->look, &p->surface, &job);
}

/* Draw the copy of the screen as the test changed it, without a new copy, at time 0. */
static int paint_as_is(Picture *p)
{
    const RtPaint job = {.rects = p->rects, .max_rects = RT_MAX_ROWS};

    return rt_render_paint(&p->painter, &p->screen, &p->look, &p->surface, &job);
}

/* Feed text with the cursor off and draw it. */
static void show(Picture *p, const char *text)
{
    put(&p->f, text);
    put(&p->f, "\x1b[?25l");
    CHECK(paint(p, 0u) >= 0);
}

/* Compare with a picture: # ink, . ground. */
static void check_art(int x0, int y0, const char *const *art, int rows, uint32_t ink,
                      uint32_t ground, int line)
{
    for (int row = 0; row < rows; row++)
    {
        for (int col = 0; art[row][col] != '\0'; col++)
        {
            const uint32_t want = (art[row][col] == '#') ? ink : ground;

            if (s_pixels[y0 + row][x0 + col] != want)
            {
                printf("  pixel %d,%d is %08x, expected %08x\n", x0 + col, y0 + row,
                       (unsigned)s_pixels[y0 + row][x0 + col], (unsigned)want);
                check_true(false, line, "picture");
                return;
            }
        }
    }
    check_true(true, line, "picture");
}

#define ART(x, y, art, ink, ground)                                                                \
    check_art((x), (y), (art), (int)(sizeof(art) / sizeof((art)[0])), (ink), (ground), __LINE__)
#define PIXEL(x, y, want) CHECK_INT(s_pixels[(y)][(x)], (want))

// clang-format off
static const char *const k_a[14] = {
    "........", "..###...", ".#...#..", "#.....#.", "#.....#.", "#.....#.", "#######.",
    "#.....#.", "#.....#.", "#.....#.", "........", "........", "........", "........"};
static const char *const k_underlined[14] = {
    "........", "..###...", ".#...#..", "#.....#.", "#.....#.", "#.....#.", "#######.",
    "#.....#.", "#.....#.", "#.....#.", "........", "........", "########", "........"};
static const char *const k_vt_bold[10] = {
    ".........", "...##....", "..####...", ".##..##..", "##....##.",
    "########.", "##....##.", "##....##.", ".........", "........."};
static const char *const k_wide[14] = {
    "................", "....######......", "..##......##....", "##..........##..",
    "##..........##..", "##..........##..", "##############..", "##..........##..",
    "##..........##..", "##..........##..", "................", "................",
    "................", "................"};
static const char *const k_tall_top[14] = {
    "................", "................", "....######......", "....######......",
    "..##......##....", "..##......##....", "##..........##..", "##..........##..",
    "##..........##..", "##..........##..", "##..........##..", "##..........##..",
    "##############..", "##############.."};
static const char *const k_tall_bottom[14] = {
    "##..........##..", "##..........##..", "##..........##..", "##..........##..",
    "##..........##..", "##..........##..", "................", "................",
    "................", "................", "................", "................",
    "................", "................"};
static const char *const k_box[10] = { /* a missing VT100 character: 8 x 10 cell */
    "........", ".######.", ".#....#.", ".#....#.", ".#....#.", ".#....#.", ".#....#.",
    ".#....#.", ".######.", "........"};
static const char *const k_twice[6] = { /* the first two rows of A at 2 x 3 */
    "................", "................", "................",
    "....######......", "....######......", "....######......"};
static const char *const k_block[2] = {"########", "########"};
// clang-format on

/* A font of the host that draws a solid block for 'A', says it lacks 'B', and counts calls. */
static int s_font_calls;

static int block_font(void *context, const RtSurface *surface, RtRect area, RtRect clip,
                      uint32_t codepoint, bool bold, uint32_t color)
{
    (void)context;
    (void)clip;
    (void)bold;
    s_font_calls++;
    if (codepoint != 'A')
    {
        return -1;
    }
    for (int y = area.y; y < (area.y + area.h); y++)
    {
        for (int x = area.x; x < (area.x + area.w); x++)
        {
            ((uint32_t *)surface->pixels)[(y * MAX_W) + x] = color;
        }
    }
    return 0;
}

/* The host's font draws what it has; the ROM font the rest; underline stays the library's. */
static void test_cell_font(void)
{
    Picture p;
    const RtCellFont font = {block_font, NULL};
    static const char *const k_solid[2] = {"########", "########"};

    open_picture(&p, RT_MODEL_TDV2200);
    put(&p.f, "AB\x1b[?25l");
    (void)rt_term_copy(p.f.t, &p.screen);
    const RtPaint job = {.font = &font};

    s_font_calls = 0;
    CHECK(rt_render_paint(&p.painter, &p.screen, &p.look, &p.surface, &job) > 0);
    CHECK_INT(s_font_calls, 2); /* A and B; blanks are not asked for */
    ART(0, 0, k_solid, FG, BG); /* A: the host's block */
    int ink = 0;

    for (int y = 0; y < 14; y++)
    {
        for (int x = 8; x < 16; x++)
        {
            ink += (s_pixels[y][x] == FG) ? 1 : 0;
        }
    }
    CHECK((ink > 0) && (ink < (8 * 14))); /* B: the ROM glyph, not a block */
    close_fixture(&p.f);
}

static void test_plain(void)
{
    Picture p;
    int width = 0;
    int height = 0;

    open_picture(&p, RT_MODEL_TDV2200);
    show(&p, "A\x1b[3;2HA");
    rt_render_size(&p.screen, &p.look, &width, &height);
    CHECK_INT(width, 640);
    CHECK_INT(height, 350);
    ART(0, 0, k_a, FG, BG);
    ART(8, 28, k_a, FG, BG);
    PIXEL(639, 349, BG);
    PIXEL(640, 0, PADDING);
    PIXEL(0, 350, PADDING);
    close_fixture(&p.f);
}

static void test_bytes(void)
{
    Picture p;
    const uint8_t *bytes = (const uint8_t *)s_pixels;

    open_picture(&p, RT_MODEL_TDV2200);
    p.surface.format = RT_PIXEL_RGBA_BYTES;
    p.look.foreground = 0x80112233u;
    show(&p, "A");
    CHECK_INT(bytes[(sizeof s_pixels[0] * 1u) + 8u], 0x11); /* row 1, pixel 2 */
    CHECK_INT(bytes[(sizeof s_pixels[0] * 1u) + 9u], 0x22);
    CHECK_INT(bytes[(sizeof s_pixels[0] * 1u) + 10u], 0x33);
    CHECK_INT(bytes[(sizeof s_pixels[0] * 1u) + 11u], 0x80);
    close_fixture(&p.f);
}

/* The level a colour gets in a packed format (rt_render.h, RtPixelFormat). */
static unsigned level_of(RtPixelFormat format, uint32_t color)
{
    const unsigned y = ((77u * ((color >> 16u) & 0xFFu)) + (150u * ((color >> 8u) & 0xFFu)) +
                        (29u * (color & 0xFFu))) >>
                       8u;

    return (format == RT_PIXEL_MONO1) ? ((y >= 128u) ? 1u : 0u) : (y >> 6u);
}

/* The packed formats of the RP2350pc build (1 and 2 bits a pixel): the same screen drawn into
 * them gives, pixel for pixel, the level of the 4-byte picture's colour, in plain and in
 * reverse text; a stride too small for the width is refused. Both models: the TDV 2200's cells
 * are 8 pixels at scale 1, which draw.c writes a byte at a time (glyph_bytes). */
static void test_packed_model(RtModel model)
{
    static uint8_t packed[MAX_H][(MAX_W / 4) + 1];
    static const RtPixelFormat k_formats[2] = {RT_PIXEL_MONO1, RT_PIXEL_GREY2};
    Picture p;
    int width = 0;
    int height = 0;

    open_picture(&p, model);
    show(&p, "A\x1b[7mB\x1b[0m.");
    rt_render_size(&p.screen, &p.look, &width, &height);
    for (int f = 0; f < 2; f++)
    {
        const RtPixelFormat format = k_formats[f];
        const unsigned bits = (format == RT_PIXEL_MONO1) ? 1u : 2u;
        const RtSurface surface = {packed, MAX_W, MAX_H, sizeof packed[0], format};
        RtPainter painter;
        int wrong = 0;

        memset(packed, 0, sizeof packed);
        memset(&painter, 0, sizeof painter);
        CHECK(rt_render_paint(&painter, &p.screen, &p.look, &surface, NULL) > 0);
        for (int y = 0; y < height; y++)
        {
            for (int x = 0; x < width; x++)
            {
                const unsigned per_byte = 8u / bits;
                const unsigned shift = (8u - bits) - (((unsigned)x % per_byte) * bits);
                const unsigned got = (packed[y][(unsigned)x / per_byte] >> shift) &
                                     ((1u << bits) - 1u);

                wrong += (got != level_of(format, s_pixels[y][x])) ? 1 : 0;
            }
        }
        CHECK_INT(wrong, 0);
        CHECK_INT(level_of(format, FG), (format == RT_PIXEL_MONO1) ? 1 : 2); /* the test sees ink */
    }
    const RtSurface narrow = {packed, MAX_W, MAX_H, (MAX_W / 8) - 1, RT_PIXEL_MONO1};
    RtPainter painter;

    memset(&painter, 0, sizeof painter);
    CHECK_INT(rt_render_paint(&painter, &p.screen, &p.look, &narrow, NULL), RT_RENDER_E_SURFACE);
    close_fixture(&p.f);
}

static void test_packed(void)
{
    test_packed_model(RT_MODEL_VT100);
    test_packed_model(RT_MODEL_TDV2200);
}

/* Dim + reverse in 1 bit (SINTRAN S3-CONFIG marks its chosen item with ESC [2;7m, D100 trace
 * 22 December 2026): the cell must have both lit and dark pixels, the block and the letter.
 * Dim used to halve the colour under the 1-bit threshold, and the item was dark on dark. */
static void test_packed_dim_reverse(void)
{
    static uint8_t packed[MAX_H][(MAX_W / 4) + 1];
    static const char *const k_text[2] = {"\x1b[2;7mB\x1b[0m", "\x1b[2mB\x1b[0m"};

    for (int i = 0; i < 2; i++)
    {
        const RtSurface surface = {packed, MAX_W, MAX_H, sizeof packed[0], RT_PIXEL_MONO1};
        RtPainter painter;
        Picture p;
        int width = 0;
        int height = 0;
        int lit = 0;
        int dark = 0;

        open_picture(&p, RT_MODEL_TDV2200);
        show(&p, k_text[i]);
        rt_render_size(&p.screen, &p.look, &width, &height);
        memset(packed, 0, sizeof packed);
        memset(&painter, 0, sizeof painter);
        CHECK(rt_render_paint(&painter, &p.screen, &p.look, &surface, NULL) > 0);
        for (int y = 0; y < (height / 25); y++)
        {
            for (int x = 0; x < (width / 80); x++)
            {
                const unsigned bit = (packed[y][(unsigned)x / 8u] >> (7u - ((unsigned)x % 8u))) & 1u;

                lit += (bit != 0u) ? 1 : 0;
                dark += (bit == 0u) ? 1 : 0;
            }
        }
        CHECK(lit > 0);  /* the block (reverse) or the letter (dim) is seen */
        CHECK(dark > 0); /* and the rest of the cell is not lit as well */
        close_fixture(&p.f);
    }
}

/* The real thing: S3-CONFIG's first screen as SINTRAN sent it (host/s3-config-type93.bin, D100,
 * 22 December 2026). Its chosen item, row 2, " BACKGROUND " in ESC [2;7m, must be seen in 1 bit
 * as the RP2350pc draws it: every letter cell has lit and dark dots (it was all dark before). */
static void test_s3_config_recording(void)
{
    static uint8_t packed[MAX_H][(MAX_W / 4) + 1];
    static char bytes[4096];
    const RtSurface surface = {packed, MAX_W, MAX_H, sizeof packed[0], RT_PIXEL_MONO1};
    FILE *file = fopen(RT_HOST_DIR "/s3-config-type93.bin", "rb");
    RtPainter painter;
    Picture p;
    int width = 0;
    int height = 0;

    CHECK(file != NULL);
    if (file == NULL)
    {
        return;
    }
    const size_t length = fread(bytes, 1u, sizeof bytes, file);

    (void)fclose(file);
    CHECK(length == 1023u);
    open_picture(&p, RT_MODEL_TDV2200);
    put_bytes(&p.f, bytes, length);
    (void)rt_term_copy(p.f.t, &p.screen);
    for (int col = 4; col <= 13; col++)
    {
        CHECK(p.screen.cells[2][col].codepoint == (uint32_t)"BACKGROUND"[col - 4]);
        CHECK((p.screen.cells[2][col].attrs & (RT_ATTR_DIM | RT_ATTR_REVERSE)) ==
              (RT_ATTR_DIM | RT_ATTR_REVERSE));
    }
    rt_render_size(&p.screen, &p.look, &width, &height);
    memset(packed, 0, sizeof packed);
    memset(&painter, 0, sizeof painter);
    CHECK(rt_render_paint(&painter, &p.screen, &p.look, &surface, NULL) > 0);
    const int cell_w = width / p.screen.cols;
    const int cell_h = height / p.screen.rows;

    for (int col = 4; col <= 13; col++)
    {
        int lit = 0;
        int dark = 0;

        for (int y = 2 * cell_h; y < 3 * cell_h; y++)
        {
            for (int x = col * cell_w; x < (col + 1) * cell_w; x++)
            {
                const unsigned bit = (packed[y][(unsigned)x / 8u] >> (7u - ((unsigned)x % 8u))) & 1u;

                lit += (bit != 0u) ? 1 : 0;
                dark += (bit == 0u) ? 1 : 0;
            }
        }
        CHECK(lit > 0);  /* the reversed block */
        CHECK(dark > 0); /* and the letter cut out of it */
    }
    close_fixture(&p.f);
}

static void test_scale(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_TDV2200);
    p.look.scale_x = 2;
    p.look.scale_y = 3;
    CHECK_INT(paint(&p, 0u), RT_RENDER_E_SURFACE);
    p.look.scale_x = 1;
    CHECK_INT(paint(&p, 0u), RT_RENDER_E_SURFACE); /* 350 * 3 */
    close_fixture(&p.f);

    open_picture(&p, RT_MODEL_VT100);
    p.look.scale_x = 1;
    p.look.scale_y = 2;
    show(&p, "");
    PIXEL(0, 479, BG);
    PIXEL(0, 480, PADDING);
    close_fixture(&p.f);
}

/* 2 x 3 in a surface large enough. */
static void test_scale_glyph(void)
{
    static uint32_t pixels[1050][1280];
    const RtSurface big = {pixels, 1280, 1050, sizeof pixels[0], RT_PIXEL_ARGB32};
    Picture p;

    open_picture(&p, RT_MODEL_TDV2200);
    p.look.scale_x = 2;
    p.look.scale_y = 3;
    put(&p.f, "A\x1b[?25l");
    CHECK(rt_term_copy(p.f.t, &p.screen));
    CHECK_INT(rt_render_paint(&p.painter, &p.screen, &p.look, &big, NULL), 1);
    for (int y = 0; y < 6; y++)
    {
        for (int x = 0; x < 16; x++)
        {
            CHECK_INT(pixels[y][x], (k_twice[y][x] == '#') ? FG : BG);
        }
    }
    close_fixture(&p.f);
}

static void test_inverse(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_TDV2200);
    show(&p, "\x1b[7mA \x1b[mA");
    ART(0, 0, k_a, BG, FG);
    PIXEL(8, 0, FG);
    ART(16, 0, k_a, FG, BG);
    show(&p, "\x1b[?5h");
    ART(0, 0, k_a, FG, BG);
    ART(16, 0, k_a, BG, FG);
    PIXEL(639, 349, FG);
    close_fixture(&p.f);
}

static void test_underline(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_TDV2200);
    show(&p, "\x1b[4mA ");
    ART(0, 0, k_underlined, FG, BG);
    PIXEL(8, 12, BG); /* TerminalRenderer.cs draws nothing for a space */
    close_fixture(&p.f);
}

static void test_bold(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_VT100);
    show(&p, "\x1b[1mA \x1b[2;1H\x1b(0q \x1b[2;80Hq");
    ART(0, 0, k_vt_bold, 0xFF66FFB7u, BG);
    PIXEL(8, 14, 0xFF66FFB7u); /* the second glyph reaches into the next cell */
    PIXEL(9, 14, BG);
    PIXEL(639, 14, 0xFF66FFB7u);
    PIXEL(640, 14, PADDING);
    close_fixture(&p.f);
}

static void test_low(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_VT100);
    show(&p, "\x1b[2mA\x1b[0;8mA\x1b[0;9mA\x1b[0;2;7m ");
    PIXEL(3, 1, 0xFF007F44u);
    PIXEL(11, 1, BG); /* hidden */
    PIXEL(19, 1, FG); /* strikethrough: the glyph alone */
    PIXEL(16, 5, FG);
    PIXEL(23, 5, BG);
    PIXEL(24, 0, 0xFF007F44u); /* low and inverse: the ground is low */
    close_fixture(&p.f);
}

static void test_colors(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_VT100);
    show(&p, "\x1b[31mA\x1b[0;42mA\x1b[0;38;5;196mA\x1b[38;5;244mA\x1b[38;2;1;2;3mA\x1b[95mA");
    PIXEL(3, 1, 0xFFCD0000u);
    PIXEL(8, 0, 0xFF00CD00u);
    PIXEL(11, 1, FG);
    PIXEL(19, 1, 0xFFFF0000u);
    PIXEL(27, 1, 0xFF808080u);
    PIXEL(35, 1, 0xFF010203u);
    PIXEL(43, 1, 0xFFFF00FFu);
    close_fixture(&p.f);
}

static void test_blink(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_TDV2200);
    show(&p, "\x1b[2;1H\x1b[5mA\x1b[4;1H\x1b[mA");
    CHECK_INT(paint(&p, 999u), 0);
    ART(0, 14, k_a, FG, BG);
    CHECK_INT(paint(&p, 1000u), 1);
    CHECK_INT(p.rects[0].y, 14);
    CHECK_INT(p.rects[0].h, 14);
    PIXEL(3, 15, BG);
    ART(0, 42, k_a, FG, BG);
    CHECK_INT(paint(&p, 2000u), 1);
    ART(0, 14, k_a, FG, BG);
    CHECK_INT(rt_render_next(&p.screen, 999u), 1);
    CHECK_INT(rt_render_next(&p.screen, 1000u), 1000);
    close_fixture(&p.f);
}

static void test_cursor(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_VT100);
    p.look.cursor = 0xFFFFFFFFu;
    put(&p.f, "AB\x1b[1;2H\x1b[2 q");
    CHECK(paint(&p, 500u) > 0);
    ART(8, 0, k_block, 0xFFFFFFFFu, BG);
    PIXEL(15, 9, 0xFFFFFFFFu);
    CHECK(rt_render_next(&p.screen, 0u) == UINT32_MAX);
    put(&p.f, "\x1b[4 q");
    CHECK_INT(paint(&p, 500u), 1);
    PIXEL(15, 7, BG);
    ART(8, 8, k_block, 0xFFFFFFFFu, BG);
    put(&p.f, "\x1b[6 q");
    CHECK_INT(paint(&p, 500u), 1);
    PIXEL(6, 0, BG);
    PIXEL(7, 0, 0xFFFFFFFFu); /* 2 pixels astride the left edge */
    PIXEL(8, 9, 0xFFFFFFFFu);
    PIXEL(9, 0, BG);
    put(&p.f, "\x1b[1 q");
    CHECK_INT(paint(&p, 499u), 1);
    PIXEL(8, 0, 0xFFFFFFFFu);
    CHECK_INT(rt_render_next(&p.screen, 499u), 1);
    CHECK_INT(paint(&p, 500u), 1);
    PIXEL(8, 0, BG);
    CHECK_INT(paint(&p, 1000u), 1);
    PIXEL(8, 0, 0xFFFFFFFFu);
    put(&p.f, "\x1b[5;1H");
    CHECK_INT(paint(&p, 1000u), 2);
    CHECK_INT(p.rects[0].y, 0);
    CHECK_INT(p.rects[1].y, 40);
    close_fixture(&p.f);
}

static void test_wide(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_TDV2200);
    show(&p, "A\x1b#6");
    ART(0, 0, k_wide, FG, BG);
    close_fixture(&p.f);

    open_picture(&p, RT_MODEL_VT100);
    put(&p.f, "\x1b#6AB\x1b[1;2H\x1b[2 q");
    CHECK(paint(&p, 0u) > 0);
    PIXEL(15, 0, BG);
    PIXEL(16, 0, FG);
    PIXEL(31, 9, FG);
    PIXEL(32, 0, BG);
    close_fixture(&p.f);
}

static void test_tall(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_VT100);
    show(&p, "\x1b#3\x1b[4mA\x1b[2;1H\x1b#4A");
    /* rows 0 to 4 of the glyph, each twice; rows 5 to 9 below */
    PIXEL(6, 2, FG);
    PIXEL(7, 3, FG);
    PIXEL(5, 2, BG);
    PIXEL(0, 8, FG);
    PIXEL(1, 9, FG);
    PIXEL(0, 10, FG); /* row 5, the bar */
    PIXEL(13, 11, FG);
    PIXEL(14, 11, BG);
    PIXEL(0, 16, FG); /* row 8: the underline, two high */
    PIXEL(15, 17, FG);
    PIXEL(0, 18, BG);
    close_fixture(&p.f);
}

/* ESC # 3 and 4 are not sequences of the TDV 2200; the pictures are made from a copy. */
static void test_tall_tdv(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_TDV2200);
    show(&p, "A\x1b[2;1HA");
    p.screen.sizes[0] = RT_LINE_TALL_TOP;
    p.screen.sizes[1] = RT_LINE_TALL_BOTTOM;
    p.painter.valid = false;
    CHECK_INT(paint_as_is(&p), 1);
    ART(0, 0, k_tall_top, FG, BG);
    ART(0, 14, k_tall_bottom, FG, BG);
    close_fixture(&p.f);
}

static void test_selection(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_TDV2200);
    show(&p, "\x1b[2;1HAAA");
    p.selection = (RtSelection){true, false, 2, 1, 1, 78};
    CHECK_INT(paint(&p, 0u), 1);
    CHECK_INT(p.rects[0].y, 14);
    CHECK_INT(p.rects[0].h, 28);
    PIXEL(623, 14, BG);
    PIXEL(624, 14, SEL);
    PIXEL(639, 27, SEL);
    PIXEL(0, 28, SEL);
    PIXEL(15, 28, SEL);
    PIXEL(16, 28, BG);
    p.selection = (RtSelection){true, true, 2, 1, 1, 0};
    CHECK_INT(paint(&p, 0u), 1);
    ART(0, 14, k_a, FG, SEL);
    ART(8, 14, k_a, FG, SEL);
    ART(16, 14, k_a, FG, BG);
    PIXEL(624, 14, BG);
    p.selection.on = false;
    CHECK_INT(paint(&p, 0u), 1);
    ART(0, 14, k_a, FG, BG);
    CHECK_INT(paint(&p, 0u), 0);
    close_fixture(&p.f);
}

static void test_dirty(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_TDV2200);
    put(&p.f, "\x1b[?25l");
    CHECK_INT(paint(&p, 0u), 1);
    CHECK_INT(p.rects[0].w, 640);
    CHECK_INT(p.rects[0].h, 350);
    CHECK_INT(paint(&p, 0u), 0);
    put(&p.f, "\x1b[4;1HA\x1b[5;1HA\x1b[9;1HA");
    CHECK_INT(paint(&p, 0u), 2);
    CHECK_INT(p.rects[0].y, 42);
    CHECK_INT(p.rects[0].h, 28);
    CHECK_INT(p.rects[1].y, 112);
    put(&p.f, "\x1b[1;1HA\x1b[9;1HA");
    (void)rt_term_copy(p.f.t, &p.screen); /* changed */
    const RtPaint one = {.rects = p.rects, .max_rects = 1};

    CHECK_INT(rt_render_paint(&p.painter, &p.screen, &p.look, &p.surface, &one), 1);
    CHECK_INT(p.rects[0].h, 126); /* the one rectangle covers both */
    put(&p.f, "\x1b[20;1HA");
    s_pixels[0][0] = PADDING;
    CHECK_INT(paint(&p, 0u), 1);
    PIXEL(0, 0, PADDING); /* a row that did not change is not touched */
    p.look.foreground = 0xFFFFFFFFu;
    CHECK_INT(paint(&p, 0u), 1);
    CHECK_INT(p.rects[0].h, 350);
    close_fixture(&p.f);
}

static void test_columns(void)
{
    Picture p;
    int width = 0;
    int height = 0;

    open_picture(&p, RT_MODEL_VT100);
    show(&p, "\x1b[?3h\x1b[1;132HA");
    rt_render_size(&p.screen, &p.look, &width, &height);
    CHECK_INT(width, (RT_MAX_COLS >= 132) ? 1056 : 640);
    CHECK_INT(height, 240);
    if (RT_MAX_COLS >= 132)
    {
        PIXEL(1048 + 3, 1, FG);
    }
    close_fixture(&p.f);
}

static void test_missing(void)
{
    Picture p;

    /* The VT100, which reads UTF-8; the TDV 2200 drops bit 7 of a byte, as the real one does. */
    open_picture(&p, RT_MODEL_VT100);
    show(&p, "\xe2\x82\xac"); /* the euro; no VT100 glyph for it */
    ART(0, 0, k_box, FG, BG);
    CHECK_INT(p.painter.missing, 1);
    close_fixture(&p.f);
}

static void test_video(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_TDV2200);
    put(&p.f, "A\x1b[7mB");
    (void)rt_term_copy(p.f.t, &p.screen); /* changed */
    p.screen.state.video_on = false;
    CHECK_INT(paint_as_is(&p), 1);
    PIXEL(3, 1, BG);
    PIXEL(8, 0, BG);
    PIXEL(16, 0, BG);
    CHECK(rt_render_next(&p.screen, 0u) == UINT32_MAX);
    close_fixture(&p.f);
}

static void test_errors(void)
{
    Picture p;

    open_picture(&p, RT_MODEL_TDV2200);
    show(&p, "");
    CHECK_INT(rt_render_paint(NULL, &p.screen, &p.look, &p.surface, NULL), RT_RENDER_E_ARGUMENT);
    p.look.scale_x = 0;
    CHECK_INT(paint(&p, 0u), RT_RENDER_E_ARGUMENT);
    p.look.scale_x = RT_SCALE_MAX + 1;
    CHECK_INT(paint(&p, 0u), RT_RENDER_E_ARGUMENT);
    p.look.scale_x = 1;
    p.surface.width = 639;
    CHECK_INT(paint(&p, 0u), RT_RENDER_E_SURFACE);
    p.surface.width = MAX_W;
    p.surface.stride = 640u * 4u;
    CHECK_INT(paint(&p, 0u), RT_RENDER_E_SURFACE);
    p.surface.stride = sizeof s_pixels[0];
    p.surface.pixels = NULL;
    CHECK_INT(paint(&p, 0u), RT_RENDER_E_SURFACE);
    close_fixture(&p.f);
}

static void test_cell_at(void)
{
    Picture p;
    int row = -1;
    int col = -1;

    open_picture(&p, RT_MODEL_TDV2200);
    show(&p, "\x1b[2;1H\x1b#6");
    CHECK(rt_render_cell_at(&p.screen, &p.look, 17, 13, &row, &col));
    CHECK_INT(row, 0);
    CHECK_INT(col, 2);
    CHECK(rt_render_cell_at(&p.screen, &p.look, 17, 14, &row, &col));
    CHECK_INT(row, 1);
    CHECK_INT(col, 1);
    CHECK(!rt_render_cell_at(&p.screen, &p.look, 640, 0, &row, &col));
    CHECK(!rt_render_cell_at(&p.screen, &p.look, 0, 350, &row, &col));
    CHECK(!rt_render_cell_at(&p.screen, &p.look, -1, 0, &row, &col));
    close_fixture(&p.f);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"cell_font", test_cell_font},
        {"plain", test_plain},
        {"bytes", test_bytes},
        {"packed", test_packed},
        {"packed_dim_reverse", test_packed_dim_reverse},
        {"s3_config_recording", test_s3_config_recording},
        {"scale", test_scale},
        {"scale_glyph", test_scale_glyph},
        {"inverse", test_inverse},
        {"underline", test_underline},
        {"bold", test_bold},
        {"low", test_low},
        {"colors", test_colors},
        {"blink", test_blink},
        {"cursor", test_cursor},
        {"wide", test_wide},
        {"tall", test_tall},
        {"tall_tdv", test_tall_tdv},
        {"selection", test_selection},
        {"dirty", test_dirty},
        {"columns", test_columns},
        {"missing", test_missing},
        {"video", test_video},
        {"errors", test_errors},
        {"cell_at", test_cell_at},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

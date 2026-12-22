/*
 * test_tek.c - the Tektronix decoder and the TD720 board picture (rt_tek.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The cases and their answers are those of the C# RetroTerm tests (commit 075d315):
 * TektronixVectorDecoderTests.cs, Td720LinePatternsTests.cs and Td720PictureTests.cs, under
 * src/tests/RetroTerm.Tests/Terminal/Graphics. Each test names its C# test.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "retroterm/rt_tek.h"
#include "retroterm/rt_term.h"
#include "test_support.h"

#define GS  0x1Du
#define FS  0x1Cu
#define RS  0x1Eu
#define US  0x1Fu
#define CAN 0x18u
#define ESC 0x1Bu

#define MAX_POINTS 64

/* What the decoder handed over. */
typedef struct
{
    int count;
    int x[MAX_POINTS];
    int y[MAX_POINTS];
    bool move[MAX_POINTS];
} Points;

static void collect(void *context, const RtTekDecoder *d, int x, int y)
{
    Points *const p = context;

    if (p->count < MAX_POINTS)
    {
        p->x[p->count] = x;
        p->y[p->count] = y;
        p->move[p->count] = d->next_starts_figure;
    }
    p->count++;
}

static void feed(RtTekDecoder *d, Points *p, const uint8_t *bytes, size_t length)
{
    for (size_t i = 0u; i < length; i++)
    {
        (void)rt_tek_feed(d, bytes[i], collect, p);
    }
}

static void feed1(RtTekDecoder *d, Points *p, uint8_t byte)
{
    feed(d, p, &byte, 1u);
}

/* The four bytes of a point: high Y, low Y, high X, low X (Coordinate in the C# tests). */
static void coordinate(RtTekDecoder *d, Points *p, int x, int y)
{
    const uint8_t b[4] = {(uint8_t)(0x20 | (y >> 5)), (uint8_t)(0x60 | (y & 31)),
                          (uint8_t)(0x20 | (x >> 5)), (uint8_t)(0x40 | (x & 31))};

    feed(d, p, b, sizeof b);
}

static void start(RtTekDecoder *d, Points *p)
{
    memset(d, 0, sizeof *d);
    rt_tek_reset(d);
    memset(p, 0, sizeof *p);
}

/* ATerminalStartsInText, GsEntersGraphModeAndUsLeavesIt, FsEntersPointPlot,
   TextIsNotSwallowedWhileInAlphaMode, CancelDropsBackToText */
static void test_modes(void)
{
    RtTekDecoder d;
    Points p;

    start(&d, &p);
    CHECK_INT(d.mode, RT_TEK_ALPHA);
    CHECK(!rt_tek_feed(&d, 'A', collect, &p));
    feed1(&d, &p, GS);
    CHECK_INT(d.mode, RT_TEK_GRAPH);
    feed1(&d, &p, US);
    CHECK_INT(d.mode, RT_TEK_ALPHA);
    CHECK(!rt_tek_feed(&d, 'H', collect, &p));
    CHECK_INT(p.count, 0);
    feed1(&d, &p, FS);
    CHECK_INT(d.mode, RT_TEK_POINT);
    feed1(&d, &p, GS);
    CHECK(rt_tek_feed(&d, CAN, collect, &p));
    CHECK_INT(d.mode, RT_TEK_ALPHA);
}

/* AFullCoordinateDecodesToItsPoint, EveryPointInTheSpaceSurvivesTheRoundTrip,
   OnlyTheLowXEndsACoordinate */
static void test_coordinates(void)
{
    RtTekDecoder d;
    Points p;
    int bad = 0;

    start(&d, &p);
    feed1(&d, &p, GS);
    coordinate(&d, &p, 512, 390);
    CHECK_INT(p.count, 1);
    CHECK_INT(p.x[0], 512);
    CHECK_INT(p.y[0], 390);
    for (int y = 0; y < 1024; y += 7)
    {
        for (int x = 0; x < 1024; x += 13)
        {
            p.count = 0;
            coordinate(&d, &p, x, y);
            bad += ((p.count != 1) || (p.x[0] != x) || (p.y[0] != y)) ? 1 : 0;
        }
    }
    CHECK_INT(bad, 0);
    p.count = 0;
    const uint8_t three[3] = {0x20 | 12, 0x60 | 6, 0x20 | 16};

    feed(&d, &p, three, sizeof three);
    CHECK_INT(p.count, 0);
    feed1(&d, &p, 0x40);
    CHECK_INT(p.count, 1);
}

/* AHostMayLeaveOutBytesThatHaveNotChanged, AHighByteBeforeTheLowYIsTheHighY,
   AHighByteAfterTheLowYIsTheHighX, AFiveByteFourZeroOneFourAddressDecodesToTheRightPoint */
static void test_left_out(void)
{
    RtTekDecoder d;
    Points p;

    start(&d, &p);
    feed1(&d, &p, GS);
    coordinate(&d, &p, 100, 390);
    feed1(&d, &p, 0x40 | 5);
    CHECK_INT(p.count, 2);
    CHECK_INT(p.x[1], (100 & ~0x1F) | 5);
    CHECK_INT(p.y[1], 390);

    start(&d, &p);
    feed1(&d, &p, GS);
    coordinate(&d, &p, 0, 0);
    const uint8_t high_y[3] = {0x20 | 12, 0x60 | 6, 0x40};

    feed(&d, &p, high_y, sizeof high_y);
    CHECK_INT(p.y[1], 390);

    start(&d, &p);
    feed1(&d, &p, GS);
    coordinate(&d, &p, 0, 0);
    const uint8_t high_x[3] = {0x60 | 6, 0x20 | 16, 0x40};

    feed(&d, &p, high_x, sizeof high_x);
    CHECK_INT(p.x[1], 512);
    CHECK_INT(p.y[1], 6);

    /* 4014 Extra byte: read as a low Y and overwritten by the real one, so the 10-bit point
       is right (the C# asserts this degradation) */
    start(&d, &p);
    feed1(&d, &p, GS);
    const uint8_t five[5] = {0x20 | (390 >> 5), 0x60 | 0x03, 0x60 | (390 & 31), 0x20 | (512 >> 5),
                             0x40 | (512 & 31)};

    feed(&d, &p, five, sizeof five);
    CHECK_INT(p.count, 1);
    CHECK_INT(p.x[0], 512);
    CHECK_INT(p.y[0], 390);
}

/* TheFirstPointAfterEnteringGraphModeIsAMove, LeavingAndReenteringGraphModeStartsAFreshFigure,
   AModeChangeDropsAHalfReadCoordinate, PointPlotStillDecodesCoordinates */
static void test_figures(void)
{
    RtTekDecoder d;
    Points p;

    start(&d, &p);
    feed1(&d, &p, GS);
    CHECK(d.next_starts_figure);
    coordinate(&d, &p, 100, 100);
    CHECK(p.move[0]); /* the callback sees the first point as a move */
    CHECK(!d.next_starts_figure);
    feed1(&d, &p, US);
    feed1(&d, &p, GS);
    CHECK(d.next_starts_figure);

    start(&d, &p);
    feed1(&d, &p, GS);
    const uint8_t half[2] = {0x20 | 12, 0x60 | 6};
    const uint8_t rest[2] = {0x20 | 16, 0x40};

    feed(&d, &p, half, sizeof half);
    feed1(&d, &p, US);
    feed1(&d, &p, GS);
    feed(&d, &p, rest, sizeof rest);
    CHECK_INT(p.count, 1);
    CHECK(p.y[0] != 390);

    start(&d, &p);
    feed1(&d, &p, FS);
    coordinate(&d, &p, 300, 200);
    CHECK_INT(p.x[0], 300);
    CHECK_INT(p.y[0], 200);
}

/* EachIncrementalDirectionMovesOneStep, TheBeamSettingIsStickyAcrossSteps,
   APenUpStepMovesWithoutDrawing, APenDownStepDraws, AnUnknownIncrementalByteIsCountedNotActedOn,
   LeavingIncrementalModeResumesNormalDecoding, ResetPutsEverythingBack */
static void test_incremental(void)
{
    static const struct
    {
        char direction;
        int dx;
        int dy;
    } k_steps[8] = {{'D', 0, 1},  {'E', 1, 1},   {'A', 1, 0},  {'I', 1, -1},
                    {'H', 0, -1}, {'J', -1, -1}, {'B', -1, 0}, {'F', -1, 1}};
    RtTekDecoder d;
    Points p;

    for (int i = 0; i < 8; i++)
    {
        start(&d, &p);
        feed1(&d, &p, GS);
        coordinate(&d, &p, 500, 400);
        const uint8_t step[3] = {RS, 'P', (uint8_t)k_steps[i].direction};

        feed(&d, &p, step, sizeof step);
        CHECK_INT(p.x[p.count - 1], 500 + k_steps[i].dx);
        CHECK_INT(p.y[p.count - 1], 400 + k_steps[i].dy);
    }
    start(&d, &p);
    feed1(&d, &p, GS);
    coordinate(&d, &p, 500, 400);
    const uint8_t sticky[5] = {RS, 'P', 'A', 'A', 'A'};

    feed(&d, &p, sticky, sizeof sticky);
    CHECK(d.beam_on);
    CHECK_INT(d.last_x, 503);
    CHECK(!d.next_starts_figure); /* pen down draws */

    const uint8_t up[3] = {RS, ' ', 'A'};

    feed(&d, &p, up, sizeof up);
    CHECK(!d.beam_on);
    CHECK(d.next_starts_figure); /* pen up moves */
    CHECK_INT(d.last_x, 504);

    start(&d, &p);
    const uint8_t unknown[3] = {RS, 'Z', '?'};

    feed(&d, &p, unknown, sizeof unknown);
    CHECK_INT(p.count, 0);
    CHECK_INT(d.incremental_ignored, 2);
    coordinate(&d, &p, 512, 390); /* in incremental mode these are steps or ignored */
    p.count = 0;
    feed1(&d, &p, GS);
    coordinate(&d, &p, 100, 200);
    CHECK_INT(p.count, 1);
    CHECK_INT(p.x[0], 100);
    CHECK_INT(p.y[0], 200);

    rt_tek_reset(&d);
    CHECK_INT(d.mode, RT_TEK_ALPHA);
    CHECK(d.next_starts_figure);
    CHECK_INT(d.last_x, 0);
    CHECK_INT(d.last_y, 0);
}

/* TektronixBellDrawsTests: GS BEL xy draws when bell_draws; the TD720 does not */
static void test_bell(void)
{
    RtTekDecoder d;
    Points p;

    start(&d, &p);
    feed1(&d, &p, GS);
    coordinate(&d, &p, 10, 10);
    feed1(&d, &p, GS);
    CHECK(!rt_tek_feed(&d, 0x07, collect, &p)); /* the caller still rings */
    CHECK(d.next_starts_figure);                /* off: still a move */
    d.bell_draws = true;
    CHECK(!rt_tek_feed(&d, 0x07, collect, &p));
    CHECK(!d.next_starts_figure);
    rt_tek_reset(&d);
    CHECK(d.bell_draws); /* a choice of the terminal, kept over a reset */
}

/* Td720LinePatternsTests: the board's walk, as lit (1) and dark (0) dots of a line */
static void walk_text(RtTd720 *b, int dots, char *out)
{
    rt_td720_clear(b);
    b->writing_mode = 0;
    rt_td720_line(b, 0, 0, dots - 1, 0);
    for (int i = 0; i < dots; i++)
    {
        out[i] = rt_td720_is_lit(b, i, 0) ? '1' : '0';
    }
    out[dots] = '\0';
}

static void test_patterns(void)
{
    static RtTd720 b;
    char text[256];
    const int notis[2] = {1, 4};
    const int two[2] = {2, 2};

    rt_td720_reset(&b);
    CHECK(rt_td720_select_pattern(&b, 'a'));
    walk_text(&b, 20, text);
    CHECK_STR(text, "11110000011111000001"); /* RomPatternOneIsFourOnThenRunsOfFive */

    CHECK(rt_td720_define_pattern(&b, 'a', notis, 2));
    CHECK(rt_td720_select_pattern(&b, 'x'));
    walk_text(&b, 20, text);
    CHECK_STR(text, "10000011000001100000"); /* NotisBgGridPatternIsOneOnThenFiveOffThenTwoOn */

    rt_td720_reset(&b);
    (void)rt_td720_define_pattern(&b, 'c', two, 2);
    (void)rt_td720_select_pattern(&b, 'y');
    walk_text(&b, 11, text);
    CHECK_STR(text, "11000111000"); /* BAndCBothDefineThePatternEscYDraws */
    (void)rt_td720_select_pattern(&b, 'z');
    walk_text(&b, 11, text);
    CHECK_STR(text, "11111111111");

    CHECK(rt_td720_select_pattern(&b, 'i')); /* EscHThroughLAndPThroughTPickTheRomPatternsToo */
    CHECK_INT(b.pattern, 1);
    CHECK(rt_td720_select_pattern(&b, 't'));
    CHECK_INT(b.pattern, 4);
    CHECK(!rt_td720_select_pattern(&b, 'n'));
    CHECK_INT(b.pattern, 4);

    rt_td720_reset(&b); /* UserPatternsStartSolid */
    (void)rt_td720_select_pattern(&b, 'x');
    walk_text(&b, 200, text);
    CHECK_INT((int)strspn(text, "1"), 200);

    (void)rt_td720_select_pattern(&b, 'c'); /* TheFinalsEThroughGAreIgnored */
    CHECK(!rt_td720_select_pattern(&b, 'e'));
    CHECK(!rt_td720_select_pattern(&b, 'g'));
    CHECK_INT(b.pattern, 3);
}

static int count_lit(const RtTd720 *b)
{
    int lit = 0;

    for (int y = 0; y < RT_TD720_HEIGHT; y++)
    {
        for (int x = 0; x < RT_TD720_WIDTH; x++)
        {
            lit += rt_td720_is_lit(b, x, y) ? 1 : 0;
        }
    }
    return lit;
}

/* Exactly these dots lit (AssertExactly). */
static void check_exactly(const RtTd720 *b, const int *xy, int pairs, int line)
{
    for (int i = 0; i < pairs; i++)
    {
        check_true(rt_td720_is_lit(b, xy[2 * i], xy[(2 * i) + 1]), line, "dot lit");
    }
    check_int(count_lit(b), pairs, line, "dots lit");
}

/* A polyline through the decoder into the board (Polyline in Td720PictureTests). */
static void polyline(RtTd720 *b, const int *xy, int pairs)
{
    RtTekDecoder d;

    memset(&d, 0, sizeof d);
    rt_tek_reset(&d);
    (void)rt_tek_feed(&d, GS, rt_td720_point, b);
    for (int i = 0; i < pairs; i++)
    {
        const int x = xy[2 * i];
        const int y = xy[(2 * i) + 1];
        const uint8_t bytes[4] = {(uint8_t)(0x20 | (y >> 5)), (uint8_t)(0x60 | (y & 31)),
                                  (uint8_t)(0x20 | (x >> 5)), (uint8_t)(0x40 | (x & 31))};

        for (size_t k = 0u; k < sizeof bytes; k++)
        {
            (void)rt_tek_feed(&d, bytes[k], rt_td720_point, b);
        }
    }
    (void)rt_tek_feed(&d, US, rt_td720_point, b);
}

static void test_picture(void)
{
    static RtTd720 b;
    static const int k_shallow[10] = {0, 0, 1, 1, 2, 1, 3, 2, 4, 2};
    static const int k_steep[12] = {0, 0, 0, 1, 1, 2, 1, 3, 2, 4, 2, 5};

    rt_td720_reset(&b); /* TheThreeDotWritersDrawEraseAndInvert */
    rt_td720_write_dot(&b, 5, 5);
    CHECK(rt_td720_is_lit(&b, 5, 5));
    (void)rt_td720_set_writing_mode(&b, 1);
    rt_td720_write_dot(&b, 5, 5);
    CHECK(!rt_td720_is_lit(&b, 5, 5));
    rt_td720_write_dot(&b, 5, 5);
    CHECK(!rt_td720_is_lit(&b, 5, 5));
    (void)rt_td720_set_writing_mode(&b, 2);
    rt_td720_write_dot(&b, 5, 5);
    CHECK(rt_td720_is_lit(&b, 5, 5));
    rt_td720_write_dot(&b, 5, 5);
    CHECK(!rt_td720_is_lit(&b, 5, 5));
    CHECK(!rt_td720_set_writing_mode(&b, 3)); /* AWritingModeOfThreeOrMoreIsIgnored */
    CHECK_INT(b.writing_mode, 2);

    /* ALineLightsTheDotsTheBoardsWalkLights, ALineDrawnRightToLeftLightsTheSameDots,
       ASteepLineWalksAlongY: with ESC "5;1h coordinates are board dots */
    const int right[4] = {0, 0, 4, 2};
    const int left[4] = {4, 2, 0, 0};
    const int steep[4] = {0, 0, 2, 5};

    rt_td720_reset(&b);
    b.coordinates_are_dots = true;
    polyline(&b, right, 2);
    check_exactly(&b, k_shallow, 5, __LINE__);
    rt_td720_reset(&b);
    b.coordinates_are_dots = true;
    polyline(&b, left, 2);
    check_exactly(&b, k_shallow, 5, __LINE__);
    rt_td720_reset(&b);
    b.coordinates_are_dots = true;
    polyline(&b, steep, 2);
    check_exactly(&b, k_steep, 6, __LINE__);

    /* InvertTakesALineAwayWhenItIsDrawnAgain */
    const int line[4] = {100, 100, 600, 400};

    rt_td720_reset(&b);
    (void)rt_td720_set_writing_mode(&b, 2);
    polyline(&b, line, 2);
    CHECK(count_lit(&b) > 0);
    polyline(&b, line, 2);
    CHECK_INT(count_lit(&b), 0);
}

/* The picture painted into a surface: lit dots in ink, scaled to the area. */
static void test_paint(void)
{
    static RtTd720 b;
    static uint32_t pixels[RT_TD720_HEIGHT][RT_TD720_WIDTH];
    const RtSurface s = {pixels, RT_TD720_WIDTH, RT_TD720_HEIGHT, sizeof pixels[0],
                         RT_PIXEL_ARGB32};

    rt_td720_reset(&b);
    rt_td720_write_dot(&b, 0, 0);     /* bottom left */
    rt_td720_write_dot(&b, 719, 335); /* top right */
    rt_td720_paint(&b, &s, (RtRect){0, 0, RT_TD720_WIDTH, RT_TD720_HEIGHT}, 0xFF00FF00u,
                   0xFF000000u);
    CHECK(pixels[RT_TD720_HEIGHT - 1][0] == 0xFF00FF00u);
    CHECK(pixels[0][RT_TD720_WIDTH - 1] == 0xFF00FF00u);
    CHECK(pixels[0][0] == 0xFF000000u);
    /* at half size a pixel covers 2 x 2 dots and shows one of them: a 2 x 2 block at the
       bottom left is the bottom left pixel */
    memset(pixels, 0, sizeof pixels);
    rt_td720_reset(&b);
    rt_td720_write_dot(&b, 0, 0);
    rt_td720_write_dot(&b, 1, 0);
    rt_td720_write_dot(&b, 0, 1);
    rt_td720_write_dot(&b, 1, 1);
    rt_td720_paint(&b, &s, (RtRect){0, 0, RT_TD720_WIDTH / 2, RT_TD720_HEIGHT / 2}, 0xFF00FF00u,
                   0xFF000000u);
    CHECK(pixels[(RT_TD720_HEIGHT / 2) - 1][0] == 0xFF00FF00u);
    CHECK(pixels[0][0] == 0xFF000000u);
    CHECK(pixels[RT_TD720_HEIGHT / 2][0] == 0u); /* below the area: not painted */
}

#define CORPUS_MAX 4096

/* A stream of tests/tektronix; its length, or 0 when it can not be read. */
static size_t load_corpus(const char *name, uint8_t *data, size_t cap)
{
    char path[512];

    (void)snprintf(path, sizeof path, "%s/%s", RT_TEK_CORPUS_DIR, name);
    FILE *const file = fopen(path, "rb");

    if (file == NULL)
    {
        return 0u;
    }
    const size_t got = fread(data, 1u, cap, file);

    (void)fclose(file); /* read only: nothing to lose */
    return got;
}

/* TektronixCorpusTests: TheFixtureIsVendoredAndLooksLikeTektronix, ARealPlotDrawsSomething */
static void test_corpus(void)
{
    static const char *const k_names[3] = {"sin.tek40xx", "box.tek40xx", "points.tek40xx"};
    static uint8_t data[CORPUS_MAX];
    static RtTd720 b;
    RtTekDecoder d;

    for (int n = 0; n < 3; n++)
    {
        const size_t length = load_corpus(k_names[n], data, sizeof data);
        int gs = 0;

        check_true(length > 500u, __LINE__, k_names[n]);
        memset(&d, 0, sizeof d);
        rt_tek_reset(&d);
        rt_td720_reset(&b);
        for (size_t i = 0u; i < length; i++)
        {
            gs += (data[i] == GS) ? 1 : 0;
            (void)rt_tek_feed(&d, data[i], rt_td720_point, &b);
        }
        check_true(gs > 10, __LINE__, k_names[n]);
        check_true(count_lit(&b) > 0, __LINE__, k_names[n]);
        check_int(d.incremental_ignored, 0, __LINE__, k_names[n]);
    }
}

/* TheVeryFirstVectorOfARealStreamIsNotLost: ESC FF, GS, then (91, 50), the start of sin. */
static void test_first_vector(void)
{
    static const uint8_t k_start[7] = {ESC, 0x0C, GS, 0x21, 0x72, 0x22, 0x5B};
    RtTekDecoder d;
    Points p;

    start(&d, &p);
    feed(&d, &p, k_start, sizeof k_start);
    CHECK_INT(d.mode, RT_TEK_GRAPH);
    CHECK_INT(d.last_x, 91);
    CHECK_INT(d.last_y, 50);
    CHECK_INT(p.count, 1);
}

static int picture_lit(const RtTerm *t)
{
    const RtTd720 *const b = rt_term_graphics(t);

    return (b != NULL) ? count_lit(b) : -1;
}

/* The TDV 2200 with the board fitted: US sends the host's bytes to the board until CAN (U93
   26FA, U32 97A9 and 97BF); ESC FF there erases the picture and the text screen (U61 02DB,
   U32 9754). Without the board US is ignored. */
static void test_graphics_mode(void)
{
    /* ABC, US, GS, a line from (91, 50) to (1023, 384), CAN, X */
    static const char k_line[] = "ABC\x1f\x1d\x21\x72\x22\x5b\x2c\x60\x3f\x5f\x18X";
    static const char k_erase[] = "\x1f\x1b\x0c\x18";
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    CHECK(rt_term_graphics(f.t) != NULL);
    CHECK_INT(picture_lit(f.t), 0);
    put_bytes(&f, k_line, sizeof k_line - 1u);
    CHECK(picture_lit(f.t) > 300); /* the line is in the picture */
    CHECK_CELL(&f, 0, 2, 'C', 0);
    CHECK_CELL(&f, 0, 3, 'X', 0); /* none of the graphics bytes reached the text screen */
    CHECK(!rt_term_in_graphics(f.t));
    put(&f, "\x1f");
    CHECK(rt_term_in_graphics(f.t));
    put(&f, "\x18");
    put_bytes(&f, k_erase, sizeof k_erase - 1u);
    CHECK_INT(picture_lit(f.t), 0); /* ESC FF in graphics: the picture erased */
    CHECK_CELL(&f, 0, 0, ' ', 0);   /* and the text screen too */
    close_fixture(&f);

    RtSwitches none = rt_term_default_switches(RT_MODEL_TDV2200);

    none.graphics_board = false;
    f = open_fixture(RT_MODEL_TDV2200, &none);
    CHECK(rt_term_graphics(f.t) == NULL);
    put(&f, "A\x1fZ");
    CHECK_CELL(&f, 0, 1, 'Z', 0); /* no board: US ignored, Z shown */
    close_fixture(&f);

    f = open_fixture(RT_MODEL_VT100, NULL);
    CHECK(rt_term_graphics(f.t) == NULL);
    close_fixture(&f);

    /* Measured by emu-tdv2200-9 on the real firmware (answers-from-emu-tdv2200-9.md, test
       Measure_TextSideOfGraphicsMode): CR, LF, BEL and text between US and CAN do not reach the
       text screen, and the cursor stays where it was before US. (The board draws that text in
       its own font: not built, so no dots are checked here.) */
    f = open_fixture(RT_MODEL_TDV2200, NULL);
    put(&f, "AB\x1f"
            "ABC\r\n\x07"
            "DE\x18");
    CHECK_CURSOR(&f, 0, 2);
    CHECK_CELL(&f, 0, 2, ' ', 0);
    CHECK_CELL(&f, 1, 0, ' ', 0);
    put(&f, "XYX");
    CHECK_CELL(&f, 0, 4, 'X', 0);
    close_fixture(&f);

    /* The board draws text after US in ROM font 0: measured on the real firmware, US "ABC" CAN
       lights 53 dots and US "ABC" CR LF BEL "DE" CAN 93 (emu-tdv2200-9,
       Measure_TextSideOfGraphicsMode). */
    f = open_fixture(RT_MODEL_TDV2200, NULL);
    put(&f, "\x1f"
            "ABC\x18");
    CHECK_INT(picture_lit(f.t), 53);
    close_fixture(&f);
    f = open_fixture(RT_MODEL_TDV2200, NULL);
    put(&f, "\x1f"
            "ABC\r\n\x07"
            "DE\x18");
    CHECK_INT(picture_lit(f.t), 93);
    close_fixture(&f);
}

/* Td720LightPenTests of the C#: ESC " 1 q then ESC SUB makes the board wait for one hit (1EB1);
   the host's bytes are held meanwhile; the hit reports '@', X, Y and CR, X first (1EF6-1F19). */
static void test_light_pen(void)
{
    /* US, ESC " 5 ; 1 h (board dots), a dot at (100, 50) */
    static const char k_draw[] = "\x1f\x1b\x22"
                                 "5;1h\x1d\x21\x72\x23\x44\x21\x72\x23\x44\x1f";
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put_bytes(&f, k_draw, sizeof k_draw - 1u);
    CHECK(rt_term_graphics(f.t)->coordinates_are_dots);
    CHECK(rt_td720_is_lit(rt_term_graphics(f.t), 100, 50));
    put(&f, "\x1b\x22"
            "1q\x1b\x1a");
    CHECK(rt_term_light_pen_waiting(f.t));
    put(&f, "\r\nZ"); /* held, not read */
    CHECK_STR(f.sent, "");
    CHECK(rt_term_light_pen(f.t, 100, 50));
    CHECK_INT((int)strlen(f.sent), 6);
    CHECK_INT(f.sent[0], 0x40);
    CHECK_INT(((f.sent[1] - 0x20) << 5) | (f.sent[2] - 0x20), 100);
    CHECK_INT(((f.sent[3] - 0x20) << 5) | (f.sent[4] - 0x20), 50);
    CHECK_INT(f.sent[5], 0x0D);
    CHECK(!rt_term_light_pen_waiting(f.t));
    CHECK(!rt_term_light_pen(f.t, 1, 1)); /* one ESC SUB, one hit */
    close_fixture(&f);

    /* WithoutEscQuoteOneQEscSubIsStillTheKeyboardCrossHair: no pen wait */
    f = open_fixture(RT_MODEL_TDV2200, NULL);
    put(&f, "\x1f\x1b\x1a");
    CHECK(!rt_term_light_pen_waiting(f.t));
    close_fixture(&f);

    /* EscQuoteTwoQIsIgnoredAsTheBoardDoes: 1BC6 stores only 0 or 1 */
    f = open_fixture(RT_MODEL_TDV2200, NULL);
    put(&f, "\x1f\x1b\x22"
            "2q\x1b\x1a");
    CHECK(!rt_term_light_pen_waiting(f.t));
    close_fixture(&f);

    /* In Tektronix units (no ESC " 5 ; 1 h) the dot is scaled: dot 719 is 1023, dot 0 is 0 */
    f = open_fixture(RT_MODEL_TDV2200, NULL);
    put(&f, "\x1f\x1b\x22"
            "1q\x1b\x1a");
    CHECK(rt_term_light_pen(f.t, 719, 0));
    CHECK_INT(((f.sent[1] - 0x20) << 5) | (f.sent[2] - 0x20), 1023);
    CHECK_INT(((f.sent[3] - 0x20) << 5) | (f.sent[4] - 0x20), 0);
    close_fixture(&f);
}

/* A click on the painted picture gives the dot rt_td720_paint showed there. */
static void test_dot_at(void)
{
    const RtRect area = {10, 20, RT_TD720_WIDTH * 2, RT_TD720_HEIGHT * 2};
    int x = -1;
    int y = -1;

    CHECK(rt_td720_dot_at(area, 10, 20, &x, &y));
    CHECK_INT(x, 0);
    CHECK_INT(y, RT_TD720_HEIGHT - 1); /* top left pixel: the top dot row */
    CHECK(rt_td720_dot_at(area, 10 + (2 * 719) + 1, 20 + (2 * 336) - 1, &x, &y));
    CHECK_INT(x, 719);
    CHECK_INT(y, 0);
    CHECK(!rt_td720_dot_at(area, 9, 20, &x, &y)); /* outside */
}

static int tek4014_lit(const RtTek4014 *p)
{
    int n = 0;

    for (int y = 0; y < RT_TEK4014_HEIGHT; y++)
    {
        for (int x = 0; x < RT_TEK4014_ROW_BYTES; x++)
        {
            for (unsigned b = 0u; b < 8u; b++)
            {
                n += ((p->dots[y][x] & (0x80u >> b)) != 0u) ? 1 : 0;
            }
        }
    }
    return n;
}

/* The VT100's Tektronix 4014 mode as vttest 2.7 (tek4014.c) drives it: CSI ? 38 h in, ESC ETX
   out; ESC ENQ answers the status byte and the position X first; GS BEL draws; ESC SUB GIN. */
static void test_tek4014(void)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    CHECK(rt_term_tek4014(f.t) == NULL);
    put(&f, "\x1b[?38h");
    CHECK(rt_term_tek4014(f.t) != NULL);
    /* vttest's screen size: home (ESC FF), BS, ESC ENQ: the right edge */
    put(&f, "\x1b\x0c\x08\x1b\x05");
    CHECK_INT((int)strlen(f.sent), 5);
    CHECK_INT(f.sent[0], 0x35); /* alpha, margin 1 (4014 manual, Status Byte Definition) */
    const int width = ((f.sent[1] & 0x1F) << 5) | (f.sent[2] & 0x1F);

    CHECK(width > 1000); /* 1024 less one cell */
    f.sent[0] = '\0';
    /* GS BEL draws (070-5141-01 p.7-13): a line across, sent as vttest sends 12-bit points */
    put(&f, "\x1d\x20\x60\x60\x20\x40"
            "\x1d\x07\x20\x63\x60\x3f\x5f");
    CHECK(tek4014_lit(rt_term_tek4014(f.t)) > 1000);
    /* GIN: ESC SUB, a left click at (100, 200) */
    put(&f, "\x1b\x1a");
    CHECK(rt_term_gin_waiting(f.t));
    CHECK(rt_term_gin(f.t, (uint8_t)('l' | 0x80), 100, 200));
    CHECK_INT((int)strlen(f.sent), 5);
    CHECK_INT((uint8_t)f.sent[0], 'l' | 0x80);
    CHECK_INT(((f.sent[1] & 0x1F) << 5) | (f.sent[2] & 0x1F), 100);
    CHECK_INT(((f.sent[3] & 0x1F) << 5) | (f.sent[4] & 0x1F), 200);
    CHECK(!rt_term_gin_waiting(f.t)); /* one pick per ESC SUB */
    /* text goes into the picture, not the text screen; ESC ETX goes back */
    put(&f, "\x1fHELLO\x1b\x03X");
    CHECK(rt_term_tek4014(f.t) == NULL);
    CHECK_CELL(&f, 0, 0, 'X', 0);
    close_fixture(&f);

    f = open_fixture(RT_MODEL_TDV2200, NULL); /* only the VT100 has it */
    put(&f, "\x1b[?38h");
    CHECK(rt_term_tek4014(f.t) == NULL);
    close_fixture(&f);
}

/* A VT100 in its 4014 mode after one stream, and how many dots of the picture are lit. */
static int tek4014_dots(const char *stream)
{
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    put(&f, "\x1b[?38h");
    put(&f, stream);
    const int lit = tek4014_lit(rt_term_tek4014(f.t));

    close_fixture(&f);
    return lit;
}

/* A line of 33 dots across: GS, (0, 0), (32, 0). */
#define TEK_LINE "\x1d\x20\x60\x20\x40\x20\x60\x21\x40"

/* CR ends a drawing (4014 user manual, control characters: "resets Terminal from Graph to Alpha
   Mode; cancels crosshair cursor"): the text after it is text, at the margin. Before 14 December
   2026 the letters were taken as points. */
static void test_tek4014_cr(void)
{
    const int line = tek4014_dots(TEK_LINE);
    const int text = tek4014_dots("\x1b\x0cHELLO");

    CHECK_INT(line, 33);
    CHECK(text > 100);
    /* PAGE takes the line away: what is left is the text alone */
    CHECK_INT(tek4014_dots(TEK_LINE "\r\x1b\x0cHELLO"), text);
    CHECK(tek4014_dots(TEK_LINE "\rHELLO") > 100);

    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    put(&f, "\x1b[?38h" TEK_LINE "\r");
    const RtTek4014 *const p = rt_term_tek4014(f.t);

    CHECK_INT(p->decoder.mode, RT_TEK_ALPHA);
    CHECK_INT(p->alpha_x, 0); /* margin 1 after a vector */
    put(&f, "\x1b\x1a");
    CHECK(rt_term_gin_waiting(f.t));
    put(&f, "\r");
    CHECK(!rt_term_gin_waiting(f.t));
    close_fixture(&f);
}

/* The status byte of ESC ENQ (4014 user manual, "Status Byte Definition", REV. C January 1977):
   35h in alpha, 37h at margin 2, 39h in graph mode; never 68h, which breaks "bit 7 always 0". */
static void test_tek4014_status_byte(void)
{
    static const struct
    {
        const char *stream;
        int byte;
    } k_cases[] = {
        {"\x1b\x0c", 0x35},                    /* alpha, margin 1 */
        {"\x1b\x0c" TEK_LINE, 0x39},           /* graph mode */
        {"\x1b\x0c\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n"
         "\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n", 0x37}, /* past the bottom: margin 2 */
    };

    for (size_t i = 0u; i < (sizeof k_cases / sizeof k_cases[0]); i++)
    {
        Fixture f = open_fixture(RT_MODEL_VT100, NULL);

        put(&f, "\x1b[?38h");
        put(&f, k_cases[i].stream);
        f.sent[0] = '\0';
        put(&f, "\x1b\x05");
        CHECK_INT((int)strlen(f.sent), 5);
        CHECK_INT(f.sent[0], k_cases[i].byte);
        close_fixture(&f);
    }
}

/* The bypass condition (4014 user manual, Table 2-1 "Control Characters", pages 2-5 to 2-7, REV. B
   and C of January 1977): ESC CAN, ESC ENQ and ESC SUB set it, "to inhibit Terminal response to
   echoed data"; BEL, CR, LF, US, ESC FF and ESC ETB clear it. ESC SUB also "Clears Graph Mode".
   While it is set, the characters that come are not drawn. */
static void test_tek4014_bypass(void)
{
    static const char *const k_clear[] = {"\x07", "\r", "\n", "\x1f", "\x1b\x0c", "\x1b\x17"};
    char stream[64];
    const int text = tek4014_dots("\x1b\x0cHELLO");

    CHECK(text > 100);
    CHECK_INT(tek4014_dots("\x1b\x0c\x1b\x18HELLO"), 0); /* ESC CAN */
    CHECK_INT(tek4014_dots("\x1b\x0c\x1b\x05HELLO"), 0); /* ESC ENQ: the report's echo */
    for (size_t i = 0u; i < (sizeof k_clear / sizeof k_clear[0]); i++)
    {
        (void)snprintf(stream, sizeof stream, "\x1b\x0c\x1b\x18%sHELLO", k_clear[i]);
        CHECK(tek4014_dots(stream) > 100); /* drawn again */
    }
    /* ESC SUB after a vector: alpha mode, the cross-hair up, and the echoed pick not drawn */
    CHECK_INT(tek4014_dots(TEK_LINE "\x1b\x1aHELLO"), 33);
    Fixture f = open_fixture(RT_MODEL_VT100, NULL);

    put(&f, "\x1b[?38h" TEK_LINE "\x1b\x1a");
    CHECK_INT(rt_term_tek4014(f.t)->decoder.mode, RT_TEK_ALPHA);
    CHECK(rt_term_gin_waiting(f.t));
    CHECK(rt_term_tek4014(f.t)->bypass);
    close_fixture(&f);
}

/* The line styles ESC ` a b c d (4014 user manual, Table F-4): which of 33 dots are lit. Every
   vector starts with the longest dash (Appendix F, "Written Vectors"). */
static void test_tek4014_styles(void)
{
    static const struct
    {
        const char *style;
        const char *dots;
    } k_styles[] = {
        {"\x1b`", "#################################"},
        {"\x1b" "a", "#.#.#.#.#.#.#.#.#.#.#.#.#.#.#.#.#"},
        {"\x1b" "b", "####....#.......####....#.......#"},
        {"\x1b" "c", "##..##..##..##..##..##..##..##..#"},
        {"\x1b" "d", "####....####....####....####....#"},
        {"\x1b" "d\x1b" "e", "#################################"},
    };

    for (size_t i = 0u; i < (sizeof k_styles / sizeof k_styles[0]); i++)
    {
        Fixture f = open_fixture(RT_MODEL_VT100, NULL);
        char got[34];

        put(&f, "\x1b[?38h");
        put(&f, k_styles[i].style);
        put(&f, TEK_LINE);
        const RtTek4014 *const p = rt_term_tek4014(f.t);

        for (int x = 0; x < 33; x++)
        {
            got[x] = ((p->dots[0][x / 8] & (0x80u >> (unsigned)(x % 8))) != 0u) ? '#' : '.';
        }
        got[33] = '\0';
        CHECK_STR(got, k_styles[i].dots);
        close_fixture(&f);
    }
}

/* Is pixel (px, py) of an area lit? Dot by dot, as rt_tek4014_paint did until 14 December 2026:
   the rule the faster routine must keep. */
static bool slow_pixel(const RtTek4014 *p, int w, int h, int px, int py)
{
    const int top = (RT_TEK4014_HEIGHT - 1) - ((py * RT_TEK4014_HEIGHT) / h);
    const int bottom_end =
        (RT_TEK4014_HEIGHT - 1) - ((((py + 1) * RT_TEK4014_HEIGHT) / h) - 1);
    const int y_last = (bottom_end < top) ? bottom_end : top;
    const int x0 = (px * RT_TEK4014_WIDTH) / w;
    int x1 = ((px + 1) * RT_TEK4014_WIDTH) / w;

    x1 = (x1 > x0) ? x1 : (x0 + 1);
    for (int y = y_last; y <= top; y++)
    {
        for (int x = x0; x < x1; x++)
        {
            if ((p->dots[y][x / 8] & (0x80u >> (unsigned)(x % 8))) != 0u)
            {
                return true;
            }
        }
    }
    return false;
}

/* rt_tek4014_paint at sizes smaller and larger than the picture, in both pixel formats, with
   empty, full, sparse and dense pictures: every pixel as slow_pixel says. */
static void test_tek4014_paint(void)
{
    static const int k_sizes[][2] = {{640, 350},  {720, 400}, {1024, 780}, {1, 1},     {7, 1000},
                                     {1600, 900}, {333, 91},  {1025, 781}, {1023, 779}, {2100, 3},
                                     {128, 50},   {256, 50},  {384, 50},   {512, 50},   {768, 50},
                                     {896, 50}};
    static RtTek4014 p;
    static uint32_t pixels[2100 * 1010];
    uint32_t seed = 1u;

    for (int picture = 0; picture < 5; picture++)
    {
        memset(&p, 0, sizeof p);
        for (int y = 0; y < RT_TEK4014_HEIGHT; y++)
        {
            for (int i = 0; i < RT_TEK4014_ROW_BYTES; i++)
            {
                seed = (seed * 1103515245u) + 12345u;
                const unsigned r = (seed >> 16u) & 0x7FFFu;

                p.dots[y][i] = (uint8_t)((picture == 1)   ? 0xFFu
                                         : (picture == 2) ? (((r % 97u) == 0u) ? (r % 251u) : 0u)
                                         : (picture == 3) ? (r & 0xFFu)
                                         : (picture == 4) ? (((y % 50) == 0) ? 0xFFu : 0u)
                                                          : 0u);
            }
        }
        p.dots[0][0] = (picture == 2) ? 0x80u : p.dots[0][0]; /* the corners */
        p.dots[RT_TEK4014_HEIGHT - 1][RT_TEK4014_ROW_BYTES - 1] |= (picture == 2) ? 0x01u : 0u;
        for (size_t n = 0u; n < (2u * (sizeof k_sizes / sizeof k_sizes[0])); n++)
        {
            const int w = k_sizes[n / 2u][0];
            const int h = k_sizes[n / 2u][1];
            const bool mono = (n % 2u) == 1u;
            const size_t stride = mono ? (((size_t)w + 7u) / 8u) : ((size_t)w * 4u);
            const RtPixelFormat format = mono ? RT_PIXEL_MONO1 : RT_PIXEL_ARGB32;
            const RtSurface surface = {pixels, w, h, stride, format};
            int wrong = 0;

            memset(pixels, 0x55, stride * (size_t)h); /* neither ink nor ground */
            rt_tek4014_paint(&p, &surface, (RtRect){0, 0, w, h}, 0xFFFFFFFFu, 0xFF000000u);
            for (int y = 0; y < h; y++)
            {
                const uint8_t *const bytes = (const uint8_t *)pixels + ((size_t)y * stride);

                for (int x = 0; x < w; x++)
                {
                    const bool want = slow_pixel(&p, w, h, x, y);
                    const bool bit = (bytes[x / 8] & (0x80u >> (unsigned)(x % 8))) != 0u;
                    const uint32_t colour = want ? 0xFFFFFFFFu : 0xFF000000u;
                    const bool right =
                        mono ? (bit == want)
                             : (pixels[((size_t)y * (size_t)w) + (size_t)x] == colour);

                    wrong += right ? 0 : 1;
                }
            }
            check_int(wrong, 0, __LINE__, mono ? "wrong pixels, 1 bit" : "wrong pixels, 32 bits");
        }
    }
}

/* The picture in a part of a 1-bit surface, starting on a byte and not, and hanging over the
   edges: the same pixels, dark ink on a lit ground, and nothing outside the area touched. */
static void test_tek4014_paint_area(void)
{
    static const RtRect k_areas[] = {
        {8, 5, 640, 350},     {3, 5, 637, 350},   {16, 0, 101, 60},
        {-9, -4, 300, 200},   {600, 380, 99, 90}, {5, 7, 640, 350},
        {200, 100, 640, 350}, {-8, 0, 640, 350},
    };
    static RtTek4014 p;
    static uint8_t pixels[90 * 400];
    const RtSurface surface = {pixels, 720, 400, 90u, RT_PIXEL_MONO1};

    memset(&p, 0, sizeof p);
    for (size_t i = 0u; i < sizeof p.dots; i += 7u)
    {
        p.dots[i / RT_TEK4014_ROW_BYTES][i % RT_TEK4014_ROW_BYTES] = (uint8_t)(i * 37u);
    }
    for (size_t n = 0u; n < (sizeof k_areas / sizeof k_areas[0]); n++)
    {
        const RtRect a = k_areas[n];
        int wrong = 0;

        memset(pixels, 0xA5, sizeof pixels);
        rt_tek4014_paint(&p, &surface, a, 0xFF000000u, 0xFFFFFFFFu);
        for (int y = 0; y < 400; y++)
        {
            for (int x = 0; x < 720; x++)
            {
                const unsigned mask = 0x80u >> (unsigned)(x % 8);
                const bool inside =
                    (x >= a.x) && (x < (a.x + a.w)) && (y >= a.y) && (y < (a.y + a.h));
                const bool want = inside ? !slow_pixel(&p, a.w, a.h, x - a.x, y - a.y)
                                         : ((0xA5u & mask) != 0u);

                wrong += (((pixels[(y * 90) + (x / 8)] & mask) != 0u) != want) ? 1 : 0;
            }
        }
        check_int(wrong, 0, __LINE__, "wrong pixels in or beside the area");
    }
}

/* 7Fh inside a drawing is a coordinate byte (low Y 31), not DEL. NOTIS-BG chart BG-EX04 sends
   27 7F 39 40, the point (800, 255); with 7Fh dropped it would be (768, 807), off the top
   (answer of the TDV firmware session, 18 December 2026; RetroTerm 9092add3). DEL is dropped in
   text only (host-sequences.json A-c0-top-7F). */
static void test_del_in_drawing(void)
{
    static const char k_points[] = "\x1d\x20\x60\x20\x40\x27\x7f\x39\x40";
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "\x1f\x1b\x0c");
    put(&f, k_points);
    CHECK_INT(rt_term_graphics(f.t)->last_x, 800);
    CHECK_INT(rt_term_graphics(f.t)->last_y, 255);
    close_fixture(&f);

    f = open_fixture(RT_MODEL_VT100, NULL);
    put(&f, "\x1b[?38h");
    put(&f, k_points);
    CHECK_INT(rt_term_tek4014(f.t)->last_x, 800);
    CHECK_INT(rt_term_tek4014(f.t)->last_y, 255);
    close_fixture(&f);
}

/* ---- C# against C: the points of every captured stream in tests/tek ----
   tests/tek/expected-csharp.txt is written by the C# RetroTerm (CTektronixCaseWriterTests): for
   each stream, each point its decoder hands over, as "move|draw|point X Y [dots] [pattern N]".
   Here the same streams go through the C decoder, with the board's ESC sequences read as
   tdv2200.c reads them (ESC " and ESC / with numbers and a final, other ESC with one byte), and
   the lines are compared. Left out of the comparison: " pattern N" (the C# numbers its patterns
   its own way; the patterns' dots are checked against the board ROM in test_patterns). Every
   byte goes to the decoder, so GS starts a drawing anywhere, as the C# takes it; the real 9 S
   sends bytes to the board only after US (U93 26FA), which the terminal tests check. */

#define CS_LINE_MAX 64

typedef struct
{
    char (*lines)[CS_LINE_MAX];
    int count;
    int cap;
    bool dots;
} CsPoints;

static void cs_point(void *context, const RtTekDecoder *d, int x, int y)
{
    CsPoints *const out = context;

    if (out->count < out->cap)
    {
        (void)snprintf(out->lines[out->count], CS_LINE_MAX, "%s %d %d%s",
                       (d->mode == RT_TEK_POINT) ? "point"
                                                 : (d->next_starts_figure ? "move" : "draw"),
                       x, y, out->dots ? " dots" : "");
    }
    out->count++;
}

/* The points of one stream through the C decoder. */
static void cs_decode(const uint8_t *b, size_t n, bool tdv, CsPoints *out)
{
    RtTekDecoder d;

    memset(&d, 0, sizeof d);
    d.bell_draws = !tdv; /* the 4014 draws on GS BEL, the TD720 does not */
    rt_tek_reset(&d);
    for (size_t i = 0u; i < n; i++)
    {
        const uint8_t c = (uint8_t)(b[i] & 0x7Fu);

        if ((c == 0x1Bu) && ((i + 1u) < n))
        {
            const uint8_t k = (uint8_t)(b[i + 1u] & 0x7Fu);

            if (tdv && ((k == '"') || (k == '/')))
            {
                int p[RT_TD720_PARAMS] = {0};
                int np = 0;
                size_t j = i + 2u;

                while ((j < n) && (((b[j] >= '0') && (b[j] <= '9')) || (b[j] == ';')))
                {
                    if (b[j] == ';')
                    {
                        np = (np < (RT_TD720_PARAMS - 1)) ? (np + 1) : np;
                    }
                    else
                    {
                        p[np] = (p[np] * 10) + (b[j] - '0');
                    }
                    j++;
                }
                if ((k == '"') && (j < n) && (b[j] == 'h') && (p[0] == 5))
                {
                    out->dots = (p[1] == 1);
                }
                i = j;
                continue;
            }
            i++; /* ESC and one byte */
            continue;
        }
        (void)rt_tek_feed(&d, c, cs_point, out);
    }
}

static void test_csharp_streams(void)
{
    static char expected[24000][CS_LINE_MAX];
    static char got[24000][CS_LINE_MAX];
    static uint8_t stream[1 << 16];
    char path[512];
    char line[CS_LINE_MAX];
    char name[200] = "";
    bool tdv = true;
    int count = 0;
    int files = 0;

    (void)snprintf(path, sizeof path, "%s/expected-csharp.txt", RT_TEK_STREAMS_DIR);
    FILE *const list = fopen(path, "r");

    CHECK(list != NULL);
    if (list == NULL)
    {
        return;
    }
    for (bool more = true; more;)
    {
        more = fgets(line, sizeof line, list) != NULL;
        const bool next_file = !more || (strncmp(line, "file ", 5u) == 0);

        if (next_file && (name[0] != '\0'))
        {
            /* compare the file just read */
            (void)snprintf(path, sizeof path, "%s/%s", RT_TEK_STREAMS_DIR, name);
            FILE *const f = fopen(path, "rb");
            const size_t n = (f != NULL) ? fread(stream, 1u, sizeof stream, f) : 0u;
            CsPoints out = {got, 0, (int)(sizeof got / sizeof got[0]), false};

            if (f != NULL)
            {
                (void)fclose(f); /* read only */
            }
            cs_decode(stream, n, tdv, &out);
            check_int(out.count, count, __LINE__, name);
            int first = -1;

            for (int i = 0; (i < count) && (i < out.count) && (first < 0); i++)
            {
                first = (strcmp(expected[i], got[i]) != 0) ? i : -1;
            }
            if (first >= 0)
            {
                printf("  %s line %d: C# \"%s\", C \"%s\"\n", name, first + 1, expected[first],
                       got[first]);
            }
            check_true(first < 0, __LINE__, name);
            files++;
        }
        if (!more || (line[0] == '#'))
        {
            continue;
        }
        if (next_file)
        {
            char kind[16] = "";

            (void)sscanf(line, "file %199s %15s", name, kind);
            tdv = strcmp(kind, "tek4014") != 0;
            count = 0;
            continue;
        }
        char *const cut = strstr(line, " pattern ");

        if (cut != NULL)
        {
            *cut = '\0';
        }
        line[strcspn(line, "\r\n")] = '\0';
        if (count < (int)(sizeof expected / sizeof expected[0]))
        {
            (void)snprintf(expected[count], CS_LINE_MAX, "%s", line);
        }
        count++;
    }
    (void)fclose(list);
    CHECK_INT(files, 11);
}

/* Where a report says: X high, X low, Y high, Y low. */
static int report_x(const char *r)
{
    return ((r[0] - 0x20) << 5) | (r[1] - 0x20);
}

static int report_y(const char *r)
{
    return ((r[2] - 0x20) << 5) | (r[3] - 0x20);
}

/* A TDV 2200 in graphics with an empty picture and the cross-hair up, after a set-up text. */
static Fixture cross_fixture(const char *setup)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "\x1f\x1b\x0c");
    put(&f, setup);
    put(&f, "\x1b\x1a");
    return f;
}

static void cross_keys(Fixture *f, uint8_t code, int times)
{
    for (int i = 0; i < times; i++)
    {
        CHECK(rt_term_crosshair_key(f->t, code, true));
    }
}

/* Tdv2200CrosshairTests of the C# RetroTerm: board ROM 1BF7-1EB0. */
static void test_crosshair(void)
{
    Fixture f = cross_fixture("");
    const RtTd720 *b = rt_term_graphics(f.t);

    /* EscSubDrawsTheCrossWithItsMiddleDotUnchanged: 25 + 19 dots less the middle, twice */
    CHECK(rt_term_crosshair(f.t) && !rt_term_light_pen_waiting(f.t));
    CHECK_INT(count_lit(b), 42);
    CHECK(rt_td720_is_lit(b, 348, 168) && rt_td720_is_lit(b, 372, 168));
    CHECK(rt_td720_is_lit(b, 360, 159) && rt_td720_is_lit(b, 360, 177));
    CHECK(!rt_td720_is_lit(b, 360, 168));
    CHECK_STR(f.sent, "");
    /* TheSameArrowAgainStepsFurtherEachTime */
    cross_keys(&f, RT_TD720_KEY_UP, 3);
    CHECK_INT(b->cross_y, 168 + 1 + 3 + 5);
    cross_keys(&f, RT_TD720_KEY_RIGHT, 1);
    CHECK_INT(b->cross_x, 361);
    CHECK(rt_term_crosshair_key(f.t, RT_TD720_KEY_RIGHT, false)); /* later than 100 ms: 1 */
    CHECK_INT(b->cross_x, 362);
    /* AKeyAboveSevenFHidesItAndSendsNothing */
    cross_keys(&f, RT_TD720_KEY_OTHER, 1);
    CHECK_INT(count_lit(b), 0);
    CHECK(rt_term_crosshair(f.t));
    CHECK_STR(f.sent, "");
    close_fixture(&f);

    /* TheStepStopsAtTwentyAndTheCrossStopsAtTheEdge */
    f = cross_fixture("");
    cross_keys(&f, RT_TD720_KEY_DOWN, 13);
    CHECK_INT(rt_term_graphics(f.t)->cross_y, 168 - 100 - 60);
    cross_keys(&f, RT_TD720_KEY_DOWN, 5);
    CHECK_INT(rt_term_graphics(f.t)->cross_y, 0);
    close_fixture(&f);

    /* WithModeFifteenOffTheStepStaysOne */
    f = cross_fixture("\x1b\x22" "15;0h");
    cross_keys(&f, RT_TD720_KEY_UP, 3);
    CHECK_INT(rt_term_graphics(f.t)->cross_y, 171);
    close_fixture(&f);

    /* APickKeyGoesToTheHostWithThePositionAndEndsIt */
    f = cross_fixture("");
    cross_keys(&f, 'A', 1);
    CHECK_INT((int)strlen(f.sent), 6);
    CHECK_INT(f.sent[0], 'A');
    CHECK_INT(report_x(&f.sent[1]), 512);
    CHECK_INT(report_y(&f.sent[1]), 391);
    CHECK_INT(f.sent[5], 0x0D);
    CHECK(!rt_term_crosshair(f.t) && !rt_term_crosshair_key(f.t, 'A', false));
    CHECK_INT(picture_lit(f.t), 0);
    CHECK_INT(rt_term_graphics(f.t)->writing_mode, 0);
    close_fixture(&f);

    /* HostCrEndsItQuietly */
    f = cross_fixture("");
    put(&f, "\r");
    CHECK(!rt_term_crosshair(f.t));
    CHECK_STR(f.sent, "");
    CHECK_INT(picture_lit(f.t), 0);
    close_fixture(&f);

    /* HostEscEnqSendsThePositionAndEndsIt */
    f = cross_fixture("");
    put(&f, "\x1b\x05");
    CHECK_INT((int)strlen(f.sent), 5);
    CHECK_INT(report_x(f.sent), 512);
    CHECK_INT(report_y(f.sent), 391);
    CHECK(!rt_term_crosshair(f.t));
    close_fixture(&f);

    /* HostEscFfSendsTheEndBytesAndErases */
    f = cross_fixture("\x1d\x2c\x60\x20\x40\x2c\x60\x3f\x5f\x1f");
    CHECK(rt_td720_is_lit(rt_term_graphics(f.t), 100, 165));
    put(&f, "\x1b\x0c");
    CHECK_STR(f.sent, "\r");
    CHECK(!rt_term_crosshair(f.t));
    CHECK_INT(picture_lit(f.t), 0);
    close_fixture(&f);

    /* EscSlashFPutsItAtTheTextPoint: Tektronix (0, 384) is dot (0, 165) */
    f = cross_fixture("\x1d\x2c\x60\x20\x40\x1f\x1b/f");
    CHECK_INT(rt_term_graphics(f.t)->cross_x, 0);
    CHECK_INT(rt_term_graphics(f.t)->cross_y, 165);
    close_fixture(&f);

    /* WithModeSixteenTheMovesDrawALine */
    f = cross_fixture("\x1b\x22" "16;1h");
    cross_keys(&f, RT_TD720_KEY_RIGHT, 2);
    put(&f, "\r");
    CHECK_INT(picture_lit(f.t), 5); /* 360 to 364 */
    CHECK(rt_td720_is_lit(rt_term_graphics(f.t), 364, 168));
    close_fixture(&f);

    /* the mouse: to a dot, then SPACE; one end byte as NOTIS-DRAW sets it (ESC " 13;255 l) */
    f = cross_fixture("\x1b\x22" "5;1h\x1b\x22" "13;255l");
    CHECK(rt_term_crosshair_to(f.t, 100, 50));
    cross_keys(&f, ' ', 1);
    CHECK_INT((int)strlen(f.sent), 6);
    CHECK_INT(report_x(&f.sent[1]), 100);
    CHECK_INT(report_y(&f.sent[1]), 50);
    CHECK_INT(picture_lit(f.t), 0);
    CHECK(!rt_term_crosshair_to(f.t, 1, 1));
    close_fixture(&f);
}

/* ESC " 9 h erases the picture and leaves the text screen, as NOTIS-DRAW uses it. */
static void test_clear_picture(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "AB\x1f\x1d\x2c\x60\x20\x40\x2c\x60\x3f\x5f");
    CHECK(picture_lit(f.t) > 0);
    put(&f, "\x1f\x1b\x22" "9h\r\x18");
    CHECK_INT(picture_lit(f.t), 0);
    CHECK_CELL(&f, 0, 1, 'B', 0);
    close_fixture(&f);
}

/* ESC " 17 h in US: the board's name, as the real firmware sends it to the host. */
static void test_identity(void)
{
    Fixture f = open_fixture(RT_MODEL_TDV2200, NULL);

    put(&f, "\x1f\x1b\x22" "17h");
    CHECK_STR(f.sent, "TD720 FW067 V1.4 (C) Copyright Digital Engineering, Inc. 1984\r");
    close_fixture(&f);
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {
        {"modes", test_modes},
        {"coordinates", test_coordinates},
        {"left_out", test_left_out},
        {"figures", test_figures},
        {"incremental", test_incremental},
        {"bell", test_bell},
        {"patterns", test_patterns},
        {"picture", test_picture},
        {"paint", test_paint},
        {"corpus", test_corpus},
        {"first_vector", test_first_vector},
        {"graphics_mode", test_graphics_mode},
        {"light_pen", test_light_pen},
        {"crosshair", test_crosshair},
        {"identity", test_identity},
        {"clear_picture", test_clear_picture},
        {"dot_at", test_dot_at},
        {"tek4014", test_tek4014},
        {"tek4014_cr", test_tek4014_cr},
        {"tek4014_bypass", test_tek4014_bypass},
        {"tek4014_status_byte", test_tek4014_status_byte},
        {"tek4014_styles", test_tek4014_styles},
        {"tek4014_paint", test_tek4014_paint},
        {"tek4014_paint_area", test_tek4014_paint_area},
        {"del_in_drawing", test_del_in_drawing},
        {"csharp_streams", test_csharp_streams},
    };

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}

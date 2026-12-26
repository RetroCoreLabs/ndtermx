/*
 * saver_fx.c - the screen savers that draw a whole picture of their own (saver_fx.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Angles are 256 to a turn, and k_sin holds sin * 1024. Nothing stays in one place for long, so
 * no picture burns into a screen: stars fly, Life starts again when it stops changing, shapes
 * turn, sparks fall, the lights sway, the tape scrolls and drifts, the curves change.
 */
#include "saver_fx.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "saver.h"

#define MAX_STARS     300
#define MAX_SPARKS    400
#define LIFE_CELL     4   /* pixels a Life cell, 3 lit and 1 gap */
#define LIFE_MAX_W    256 /* cells */
#define LIFE_MAX_H    160
#define LIFE_HISTORY  8   /* sums of past generations, to see a field that stopped changing */
#define LIFE_MAX_GEN  1500u
#define TAPE_PITCH    10  /* pixels from hole to hole: a tenth of an inch at 100 dots an inch */
#define SHAPE_STEPS   750u /* a new wire shape every 30 s at 40 ms a step */
#define CURVE_STEPS   600u /* new Lissajous numbers every 24 s */
#define CURVE_POINTS  240

// clang-format off
/* sin(i * 2 pi / 256) * 1024, made with Python's math.sin. */
static const int16_t k_sin[256] = {
        0,    25,    50,    75,   100,   125,   150,   175,   200,   224,   249,   273,   297,   321,   345,   369,
      392,   415,   438,   460,   483,   505,   526,   548,   569,   590,   610,   630,   650,   669,   688,   706,
      724,   742,   759,   775,   792,   807,   822,   837,   851,   865,   878,   891,   903,   915,   926,   936,
      946,   955,   964,   972,   980,   987,   993,   999,  1004,  1009,  1013,  1016,  1019,  1021,  1023,  1024,
     1024,  1024,  1023,  1021,  1019,  1016,  1013,  1009,  1004,   999,   993,   987,   980,   972,   964,   955,
      946,   936,   926,   915,   903,   891,   878,   865,   851,   837,   822,   807,   792,   775,   759,   742,
      724,   706,   688,   669,   650,   630,   610,   590,   569,   548,   526,   505,   483,   460,   438,   415,
      392,   369,   345,   321,   297,   273,   249,   224,   200,   175,   150,   125,   100,    75,    50,    25,
        0,   -25,   -50,   -75,  -100,  -125,  -150,  -175,  -200,  -224,  -249,  -273,  -297,  -321,  -345,  -369,
     -392,  -415,  -438,  -460,  -483,  -505,  -526,  -548,  -569,  -590,  -610,  -630,  -650,  -669,  -688,  -706,
     -724,  -742,  -759,  -775,  -792,  -807,  -822,  -837,  -851,  -865,  -878,  -891,  -903,  -915,  -926,  -936,
     -946,  -955,  -964,  -972,  -980,  -987,  -993,  -999, -1004, -1009, -1013, -1016, -1019, -1021, -1023, -1024,
    -1024, -1024, -1023, -1021, -1019, -1016, -1013, -1009, -1004,  -999,  -993,  -987,  -980,  -972,  -964,  -955,
     -946,  -936,  -926,  -915,  -903,  -891,  -878,  -865,  -851,  -837,  -822,  -807,  -792,  -775,  -759,  -742,
     -724,  -706,  -688,  -669,  -650,  -630,  -610,  -590,  -569,  -548,  -526,  -505,  -483,  -460,  -438,  -415,
     -392,  -369,  -345,  -321,  -297,  -273,  -249,  -224,  -200,  -175,  -150,  -125,  -100,   -75,   -50,   -25
};

/* 4 x 4 ordered dither thresholds 0-15 (as saver.c). */
static const uint8_t k_dither[4][4] = {
    { 0,  8,  2, 10},
    {12,  4, 14,  6},
    { 3, 11,  1,  9},
    {15,  7, 13,  5},
};
// clang-format on

typedef struct
{
    int x;
    int y;
    int z;
} Star;

typedef struct
{
    int x;  /* pixels times 256 */
    int y;
    int vx; /* move per step, pixels times 256 */
    int vy;
    int life;    /* steps left; 0 = free */
    bool rocket; /* still going up: bursts at the top */
} Spark;

/** A wire shape: corners and the lines between them. */
typedef struct
{
    int corners;
    int lines;
    const int8_t (*corner)[3];
    const uint8_t (*line)[2];
} Shape;

struct SaverFx
{
    int kind;
    int width;
    int height;
    int stride;    /* bytes a picture row */
    uint8_t *bits; /* the picture, height * stride, after this struct */
    uint32_t seed;
    uint32_t t;    /* steps made */
    union
    {
        Star stars[MAX_STARS];
        struct
        {
            uint8_t cur[LIFE_MAX_H][LIFE_MAX_W / 8];
            uint8_t next[LIFE_MAX_H][LIFE_MAX_W / 8];
            uint32_t history[LIFE_HISTORY];
            uint32_t gen;
            int w;
            int h;
        } life;
        Spark sparks[MAX_SPARKS];
    } u;
};

/* ---- random numbers and sine ---- */

static uint32_t next_random(uint32_t *seed)
{
    uint32_t x = (*seed != 0u) ? *seed : 0x2545F491u;

    x ^= x << 13u;
    x ^= x >> 17u;
    x ^= x << 5u;
    *seed = x;
    return x;
}

static int random_below(SaverFx *fx, int n)
{
    return (n > 0) ? (int)(next_random(&fx->seed) % (uint32_t)n) : 0;
}

/* Whole square root, rounded down. */
static int isqrt(int v)
{
    int r = 0;

    while (((r + 1) * (r + 1)) <= v)
    {
        r++;
    }
    return r;
}

static int sin_of(int angle)
{
    return k_sin[angle & 255];
}

static int cos_of(int angle)
{
    return k_sin[(angle + 64) & 255];
}

/* ---- drawing into the picture ---- */

static void dot(SaverFx *fx, int x, int y)
{
    if ((x >= 0) && (y >= 0) && (x < fx->width) && (y < fx->height))
    {
        fx->bits[((size_t)y * (size_t)fx->stride) + (size_t)(x >> 3)] |=
            (uint8_t)(0x80u >> (unsigned)(x & 7));
    }
}

static void box(SaverFx *fx, int x, int y, int w, int h)
{
    for (int j = 0; j < h; j++)
    {
        for (int i = 0; i < w; i++)
        {
            dot(fx, x + i, y + j);
        }
    }
}

/* Bresenham; every n-th dot only when n > 1 (a dotted line). */
static void line(SaverFx *fx, int x0, int y0, int x1, int y1, int n)
{
    const int dx = abs(x1 - x0);
    const int dy = -abs(y1 - y0);
    const int sx = (x0 < x1) ? 1 : -1;
    const int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    int count = 0;

    for (;;)
    {
        if ((n <= 1) || ((count % n) == 0))
        {
            dot(fx, x0, y0);
        }
        count++;
        if ((x0 == x1) && (y0 == y1))
        {
            break;
        }
        const int e2 = 2 * err;

        if (e2 >= dy)
        {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx)
        {
            err += dx;
            y0 += sy;
        }
    }
}

/* ---- 3: starfield - dots fly out from the middle, bigger near the edge ---- */

static void star_new(SaverFx *fx, Star *s, bool anywhere)
{
    s->x = random_below(fx, 2000) - 1000;
    s->y = random_below(fx, 2000) - 1000;
    s->z = anywhere ? (16 + random_below(fx, 1008)) : 1024;
}

static void stars_step(SaverFx *fx)
{
    const int cx = fx->width / 2;
    const int cy = fx->height / 2;

    for (int i = 0; i < MAX_STARS; i++)
    {
        Star *const s = &fx->u.stars[i];

        s->z -= 16;
        const int sx = (s->z > 0) ? (cx + ((s->x * 256) / s->z)) : -1;
        const int sy = (s->z > 0) ? (cy + ((s->y * 256) / s->z)) : -1;

        if ((s->z < 16) || (sx < 0) || (sy < 0) || (sx >= fx->width) || (sy >= fx->height))
        {
            star_new(fx, s, false);
            continue;
        }
        const int size = (s->z < 200) ? 3 : ((s->z < 500) ? 2 : 1);

        box(fx, sx, sy, size, size);
    }
}

/* ---- 4: Game of Life (Conway's rules) on cells of 4 x 4 pixels ---- */

static bool life_get(SaverFx *fx, int x, int y)
{
    const int w = fx->u.life.w;
    const int h = fx->u.life.h;

    x = (x + w) % w; /* the field wraps round */
    y = (y + h) % h;
    return (fx->u.life.cur[y][x >> 3] & (0x80u >> (unsigned)(x & 7))) != 0u;
}

static void life_seed(SaverFx *fx)
{
    memset(fx->u.life.cur, 0, sizeof fx->u.life.cur);
    memset(fx->u.life.history, 0, sizeof fx->u.life.history);
    fx->u.life.gen = 0u;
    for (int y = 0; y < fx->u.life.h; y++)
    {
        for (int x = 0; x < fx->u.life.w; x++)
        {
            if (random_below(fx, 4) == 0) /* a quarter of the cells alive */
            {
                fx->u.life.cur[y][x >> 3] |= (uint8_t)(0x80u >> (unsigned)(x & 7));
            }
        }
    }
}

static void life_step(SaverFx *fx)
{
    uint32_t sum = 2166136261u; /* FNV-1a of the new field, to see it repeat */

    memset(fx->u.life.next, 0, sizeof fx->u.life.next);
    for (int y = 0; y < fx->u.life.h; y++)
    {
        for (int x = 0; x < fx->u.life.w; x++)
        {
            int n = 0;

            for (int j = -1; j <= 1; j++)
            {
                for (int i = -1; i <= 1; i++)
                {
                    n += ((i != 0) || (j != 0)) && life_get(fx, x + i, y + j) ? 1 : 0;
                }
            }
            const bool alive = life_get(fx, x, y) ? ((n == 2) || (n == 3)) : (n == 3);

            if (alive)
            {
                fx->u.life.next[y][x >> 3] |= (uint8_t)(0x80u >> (unsigned)(x & 7));
                box(fx, x * LIFE_CELL, y * LIFE_CELL, LIFE_CELL - 1, LIFE_CELL - 1);
                sum = (sum ^ (uint32_t)((y * LIFE_MAX_W) + x)) * 16777619u;
            }
        }
    }
    memcpy(fx->u.life.cur, fx->u.life.next, sizeof fx->u.life.cur);
    fx->u.life.gen++;
    bool stuck = fx->u.life.gen > LIFE_MAX_GEN;

    for (int k = 0; k < LIFE_HISTORY; k++)
    {
        stuck = stuck || (fx->u.life.history[k] == sum);
    }
    fx->u.life.history[fx->u.life.gen % LIFE_HISTORY] = sum;
    if (stuck)
    {
        life_seed(fx); /* still, blinking in place, or old: start again */
    }
}

/* ---- 5: wire shapes turning about two axes, a new shape every 30 s ---- */

// clang-format off
static const int8_t k_cube_c[8][3] = {
    {-60,-60,-60}, {60,-60,-60}, {60,60,-60}, {-60,60,-60},
    {-60,-60, 60}, {60,-60, 60}, {60,60, 60}, {-60,60, 60},
};
static const uint8_t k_cube_l[12][2] = {
    {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7},
};
static const int8_t k_octa_c[6][3] = {
    {90,0,0}, {-90,0,0}, {0,90,0}, {0,-90,0}, {0,0,90}, {0,0,-90},
};
static const uint8_t k_octa_l[12][2] = {
    {0,2},{0,3},{0,4},{0,5},{1,2},{1,3},{1,4},{1,5},{2,4},{4,3},{3,5},{5,2},
};
static const int8_t k_pyra_c[5][3] = {
    {0,-90,0}, {-70,60,-70}, {70,60,-70}, {70,60,70}, {-70,60,70},
};
static const uint8_t k_pyra_l[8][2] = {
    {0,1},{0,2},{0,3},{0,4},{1,2},{2,3},{3,4},{4,1},
};
static const int8_t k_prism_c[12][3] = {
    {80,-50,0}, {40,-50,69}, {-40,-50,69}, {-80,-50,0}, {-40,-50,-69}, {40,-50,-69},
    {80, 50,0}, {40, 50,69}, {-40, 50,69}, {-80, 50,0}, {-40, 50,-69}, {40, 50,-69},
};
static const uint8_t k_prism_l[18][2] = {
    {0,1},{1,2},{2,3},{3,4},{4,5},{5,0},{6,7},{7,8},{8,9},{9,10},{10,11},{11,6},
    {0,6},{1,7},{2,8},{3,9},{4,10},{5,11},
};
// clang-format on

static const Shape k_shapes[] = {
    {8, 12, k_cube_c, k_cube_l},
    {6, 12, k_octa_c, k_octa_l},
    {5, 8, k_pyra_c, k_pyra_l},
    {12, 18, k_prism_c, k_prism_l},
};

static void shape_step(SaverFx *fx)
{
    const Shape *const sh = &k_shapes[(fx->t / SHAPE_STEPS) % (sizeof k_shapes / sizeof k_shapes[0])];
    const int ax = (int)(fx->t * 2u);
    const int ay = (int)(fx->t * 3u);
    /* the middle wanders a little, so no line stays on the same pixels */
    const int cx = (fx->width / 2) + ((sin_of((int)(fx->t / 3u)) * (fx->width / 6)) / 1024);
    const int cy = (fx->height / 2) + ((cos_of((int)(fx->t / 4u)) * (fx->height / 8)) / 1024);
    const int focal = (fx->height * 6) / 5;
    int px[12];
    int py[12];

    for (int i = 0; i < sh->corners; i++)
    {
        const int x0 = sh->corner[i][0];
        const int y0 = sh->corner[i][1];
        const int z0 = sh->corner[i][2];
        /* about the X axis, then about the Y axis */
        const int y1 = ((y0 * cos_of(ax)) - (z0 * sin_of(ax))) / 1024;
        const int z1 = ((y0 * sin_of(ax)) + (z0 * cos_of(ax))) / 1024;
        const int x2 = ((x0 * cos_of(ay)) + (z1 * sin_of(ay))) / 1024;
        const int z2 = ((z1 * cos_of(ay)) - (x0 * sin_of(ay))) / 1024;
        const int z = z2 + 400;

        px[i] = cx + ((x2 * focal) / z);
        py[i] = cy + ((y1 * focal) / z);
    }
    for (int i = 0; i < sh->lines; i++)
    {
        const int a = sh->line[i][0];
        const int b = sh->line[i][1];

        line(fx, px[a], py[a], px[b], py[b], 1);
    }
}

/* ---- 6: fireworks - rockets go up and burst into sparks that fall ---- */

static Spark *spark_free(SaverFx *fx)
{
    for (int i = 0; i < MAX_SPARKS; i++)
    {
        if (fx->u.sparks[i].life == 0)
        {
            return &fx->u.sparks[i];
        }
    }
    return NULL;
}

static void fireworks_step(SaverFx *fx)
{
    const int gravity = 8; /* pixels times 256 per step per step */
    Spark *rocket = (random_below(fx, 12) == 0) ? spark_free(fx) : NULL;

    if (rocket != NULL)
    {
        /* it climbs vy * vy / (2 * gravity * 256) pixels: 0.4 to 0.75 of the height */
        const int climb = ((fx->height * 2) / 5) + random_below(fx, (fx->height * 7) / 20);

        rocket->x = (fx->width / 8 + random_below(fx, (fx->width * 3) / 4)) * 256;
        rocket->y = fx->height * 256;
        rocket->vx = random_below(fx, 129) - 64;
        rocket->vy = -isqrt(2 * gravity * 256 * climb);
        rocket->life = 400;
        rocket->rocket = true;
    }
    for (int i = 0; i < MAX_SPARKS; i++)
    {
        Spark *const s = &fx->u.sparks[i];

        if (s->life == 0)
        {
            continue;
        }
        s->x += s->vx;
        s->y += s->vy;
        s->vy += s->rocket ? gravity : (gravity / 2);
        s->life--;
        if (s->rocket && (s->vy >= 0))
        {
            const int count = 40 + random_below(fx, 40);
            const int speed = 300 + random_below(fx, 300);

            s->life = 0; /* the rocket bursts */
            for (int k = 0; k < count; k++)
            {
                Spark *const p = spark_free(fx);

                if (p == NULL)
                {
                    break;
                }
                const int a = (k * 256) / count;
                const int v = speed - random_below(fx, speed / 3);

                p->x = s->x;
                p->y = s->y;
                p->vx = (cos_of(a) * v) / 1024;
                p->vy = (sin_of(a) * v) / 1024;
                p->life = 50 + random_below(fx, 40);
                p->rocket = false;
            }
            continue;
        }
        const int x = s->x / 256;
        const int y = s->y / 256;

        if ((y >= fx->height) || (x < 0) || (x >= fx->width))
        {
            s->life = 0;
            continue;
        }
        if (s->rocket)
        {
            dot(fx, x, y);
            dot(fx, x, y + 1); /* a short tail */
            dot(fx, x, y + 3);
        }
        else if (s->life > 40)
        {
            box(fx, x, y, 2, 2); /* a young spark is big */
        }
        else if ((s->life > 15) || ((fx->t & 1u) != 0u))
        {
            dot(fx, x, y); /* a dying spark shows every other step only */
        }
    }
}

/* ---- 7: northern lights - curtains bright at their lower edge, fading upwards, swaying over
 * a moving line of hills ---- */

static void lights_step(SaverFx *fx)
{
    const int t = (int)fx->t;
    const int len = fx->height / 3; /* the length of a curtain, lower edge to faded top */

    for (int x = 0; x < fx->width; x++)
    {
        const int a = (x * 256) / fx->width; /* across the screen: one turn */
        const int edge = (fx->height / 2) + ((sin_of((2 * a) + t) * (fx->height / 10)) / 1024) +
                        ((sin_of((5 * a) - (2 * t)) * (fx->height / 24)) / 1024);
        const int strength = 10 + ((sin_of((3 * a) + (3 * t)) * 8) / 1024) +
                             ((sin_of((7 * a) - t) * 4) / 1024); /* 0 to 22 */

        for (int d = 0; d < len; d++)
        {
            const int level = strength - ((d * 16) / len) - ((d < 3) ? 0 : 2);

            if (level > k_dither[(edge - d) & 3][x & 3])
            {
                dot(fx, x, edge - d);
            }
        }
        /* the hills: a line low on the screen that drifts slowly */
        const int hill = fx->height - (fx->height / 8) +
                         ((sin_of((3 * a) + (t / 4)) * (fx->height / 30)) / 1024) +
                         ((sin_of((11 * a) - (t / 6)) * (fx->height / 80)) / 1024);

        dot(fx, x, hill);
    }
}

/* ---- 8: punched tape - eight holes a frame, the bytes are SINTRAN commands ---- */

static const char k_tape_text[] = "  @LIST-FILES  @WHO-IS-ON  @COPY-FILE  @DIRECTORY-STATISTICS  "
                                  "@ENTER SYSTEM  @LOOK-AT  @PLACE-BINARY  @RECOVER  "
                                  "ND-100  SINTRAN III  ";

static void tape_step(SaverFx *fx)
{
    const int band = 11 * TAPE_PITCH; /* 8 holes, the small feed hole, and the edges */
    const int room = fx->height - band;
    const int top = (room / 2) + ((sin_of((int)(fx->t / 2u)) * (room / 2 - 2)) / 1024);
    const int scroll = (int)(fx->t * 2u);
    const int n = (int)sizeof k_tape_text - 1;

    line(fx, 0, top, fx->width - 1, top, 1);
    line(fx, 0, top + band, fx->width - 1, top + band, 1);
    for (int x = -(scroll % TAPE_PITCH); x < fx->width; x += TAPE_PITCH)
    {
        const int frame = (scroll + x) / TAPE_PITCH;
        const unsigned byte = (unsigned)(uint8_t)k_tape_text[frame % n];

        for (int hole = 0; hole < 9; hole++) /* the feed hole sits between bits 2 and 3 */
        {
            const int y = top + TAPE_PITCH + (hole * TAPE_PITCH) + 2;

            if (hole == 3)
            {
                box(fx, x + 3, y + 2, 2, 2);
                continue;
            }
            const int bit = (hole < 3) ? hole : (hole - 1);

            if ((byte & (1u << (unsigned)bit)) != 0u)
            {
                box(fx, x + 2, y, 4, 6); /* a round hole, its corners cut */
                box(fx, x + 1, y + 1, 6, 4);
            }
        }
    }
}

/* ---- 9: Lissajous curves - one solid, three older ones dotted ---- */

static void curve(SaverFx *fx, int a, int b, int phase, int dots)
{
    const int cx = fx->width / 2;
    const int cy = fx->height / 2;
    const int rx = (fx->width * 2) / 5;
    const int ry = (fx->height * 2) / 5;
    int lx = 0;
    int ly = 0;

    for (int i = 0; i <= CURVE_POINTS; i++)
    {
        const int u = (i * 256 * 16) / CURVE_POINTS; /* 1/16 of an angle step */
        const int x = cx + ((sin_of(((a * u) / 16) + phase) * rx) / 1024);
        const int y = cy + ((sin_of((b * u) / 16) * ry) / 1024);

        if (i > 0)
        {
            line(fx, lx, ly, x, y, dots);
        }
        lx = x;
        ly = y;
    }
}

static void lissajous_step(SaverFx *fx)
{
    // clang-format off
    static const int8_t k_pairs[][2] = {{1,2}, {2,3}, {3,4}, {3,5}, {4,5}, {5,6}, {1,3}};
    // clang-format on
    const int8_t *const p = k_pairs[(fx->t / CURVE_STEPS) % (sizeof k_pairs / sizeof k_pairs[0])];

    for (int k = 3; k >= 0; k--)
    {
        curve(fx, p[0], p[1], (int)(fx->t - ((uint32_t)k * 6u)), (k == 0) ? 1 : (k + 1));
    }
}

/* ---- the effect as a whole ---- */

SaverFx *saver_fx_start(int kind, int width, int height, uint32_t seed)
{
    if ((kind < SAVER_STARS) || (kind > SAVER_LISSAJOUS) || (width < 16) || (height < 16) ||
        (width > 4096) || (height > 4096))
    {
        return NULL;
    }
    const int stride = (width + 7) / 8;
    SaverFx *const fx = calloc(1u, sizeof *fx + ((size_t)stride * (size_t)height));

    if (fx == NULL)
    {
        return NULL;
    }
    fx->kind = kind;
    fx->width = width;
    fx->height = height;
    fx->stride = stride;
    fx->bits = (uint8_t *)(fx + 1);
    fx->seed = seed;
    if (kind == SAVER_STARS)
    {
        for (int i = 0; i < MAX_STARS; i++)
        {
            star_new(fx, &fx->u.stars[i], true);
        }
    }
    else if (kind == SAVER_LIFE)
    {
        fx->u.life.w = (width / LIFE_CELL < LIFE_MAX_W) ? (width / LIFE_CELL) : LIFE_MAX_W;
        fx->u.life.h = (height / LIFE_CELL < LIFE_MAX_H) ? (height / LIFE_CELL) : LIFE_MAX_H;
        life_seed(fx);
    }
    saver_fx_step(fx);
    return fx;
}

void saver_fx_step(SaverFx *fx)
{
    if (fx == NULL)
    {
        return;
    }
    memset(fx->bits, 0, (size_t)fx->stride * (size_t)fx->height);
    switch (fx->kind)
    {
    case SAVER_STARS:
        stars_step(fx);
        break;
    case SAVER_LIFE:
        life_step(fx);
        break;
    case SAVER_SHAPES:
        shape_step(fx);
        break;
    case SAVER_FIREWORKS:
        fireworks_step(fx);
        break;
    case SAVER_LIGHTS:
        lights_step(fx);
        break;
    case SAVER_TAPE:
        tape_step(fx);
        break;
    default:
        lissajous_step(fx);
        break;
    }
    fx->t++;
}

uint32_t saver_fx_step_ms(const SaverFx *fx)
{
    if (fx == NULL)
    {
        return 100u;
    }
    switch (fx->kind)
    {
    case SAVER_LIFE:
        return 100u; /* 10 generations a second */
    case SAVER_LIGHTS:
        return 66u; /* the most drawing: 15 pictures a second */
    default:
        return 40u; /* 25 pictures a second */
    }
}

void saver_fx_row(const SaverFx *fx, int y, uint8_t *row, int row_bytes)
{
    if ((fx == NULL) || (row == NULL) || (y < 0) || (y >= fx->height))
    {
        return;
    }
    const uint8_t *const src = &fx->bits[(size_t)y * (size_t)fx->stride];
    const int n = (row_bytes < fx->stride) ? row_bytes : fx->stride;

    for (int i = 0; i < n; i++)
    {
        row[i] |= src[i];
    }
}

void saver_fx_stop(SaverFx *fx)
{
    free(fx);
}

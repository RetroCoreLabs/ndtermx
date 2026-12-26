/*
 * rt_dump.c - write the picture of a terminal that was fed a file, and of the screen keyboard.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 *   rt_dump MODEL INPUT SCREEN.ppm [KEYBOARD.ppm [LANGUAGE]]
 *
 * MODEL is tdv2200 or vt100. The scale is that of rt_render_look and the time 0, so that blinking
 * things are shown. The keyboard shows the lamps of the terminal; LANGUAGE is a number of
 * RtLanguage, 0 (Norwegian) when it is left out.
 * Ends with 0, 1 when a file cannot be read or written or there is no memory, 2 on wrong use.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "retroterm/rt_vk_render.h"

#define PIXEL_BYTES 4u

static int write_ppm(const char *path, const RtSurface *surface)
{
    FILE *f = fopen(path, "wb");
    const uint8_t *pixels = surface->pixels;
    bool ok = false;

    if (f == NULL)
    {
        return -1;
    }
    ok = fprintf(f, "P6\n%d %d\n255\n", surface->width, surface->height) > 0;
    for (size_t i = 0; ok && (i < ((size_t)surface->width * (size_t)surface->height)); i++)
    {
        ok = fwrite(&pixels[i * PIXEL_BYTES], 1, 3, f) == 3;
    }
    ok = (fclose(f) == 0) && ok;
    return ok ? 0 : -1;
}

static RtSurface make_surface(int width, int height)
{
    RtSurface s = {NULL, width, height, (size_t)width * PIXEL_BYTES, RT_PIXEL_RGBA_BYTES};

    s.pixels = calloc((size_t)width * (size_t)height, PIXEL_BYTES);
    return s;
}

static int feed_file(RtTerm *term, const char *path)
{
    uint8_t buffer[4096];
    size_t got = 0;
    FILE *f = fopen(path, "rb");

    if (f == NULL)
    {
        return -1;
    }
    do
    {
        got = fread(buffer, 1, sizeof buffer, f);
        rt_term_feed(term, buffer, got);
    } while (got > 0);
    const bool ok = ferror(f) == 0;

    (void)fclose(f); /* it was only read */
    return ok ? 0 : -1;
}

static int dump_screen(const RtScreen *screen, const char *path)
{
    static RtPainter painter;
    const RtLook look = rt_render_look(screen->model);
    int width = 0;
    int height = 0;

    rt_render_size(screen, &look, &width, &height);
    RtSurface surface = make_surface(width, height);
    const int drawn = rt_render_paint(&painter, screen, &look, &surface, NULL);
    const int result = (drawn > 0) ? write_ppm(path, &surface) : -1;

    free(surface.pixels);
    return result;
}

static int dump_keyboard(const RtScreen *screen, const char *path, long language)
{
    const RtVKeyboard keyboard = {.language = (RtLanguage)language};
    int width = 0;
    int height = 0;

    rt_vk_render_size(100, &width, &height);
    RtSurface surface = make_surface(width, height);
    const int drawn = rt_vk_render(&keyboard, screen->lamps, 100, 0u, &surface);
    const int result = (drawn >= 0) ? write_ppm(path, &surface) : -1;

    free(surface.pixels);
    return result;
}

int main(int argc, char **argv)
{
    static RtScreen screen;
    RtModel model = RT_MODEL_TDV2200;

    if ((argc < 4) || (argc > 6) ||
        ((strcmp(argv[1], "tdv2200") != 0) && (strcmp(argv[1], "vt100") != 0)))
    {
        (void)fprintf(stderr, "usage: rt_dump tdv2200|vt100 INPUT SCREEN.ppm "
                              "[KEYBOARD.ppm [LANGUAGE]]\n");
        return 2;
    }
    if (strcmp(argv[1], "vt100") == 0)
    {
        model = RT_MODEL_VT100;
    }
    RtTerm *term = rt_term_create(model, NULL, NULL);

    if ((term == NULL) || (feed_file(term, argv[2]) != 0))
    {
        (void)fprintf(stderr, "rt_dump: cannot read %s\n", argv[2]);
        rt_term_destroy(term);
        return 1;
    }
    (void)rt_term_copy(term, &screen); /* a terminal that did not change is drawn too */
    int result = dump_screen(&screen, argv[3]);

    if ((result == 0) && (argc >= 5))
    {
        const long language = (argc == 6) ? strtol(argv[5], NULL, 10) : 0L;

        result = dump_keyboard(&screen, argv[4], language); /* refuses a wrong language */
    }
    if (result != 0)
    {
        (void)fprintf(stderr, "rt_dump: cannot write\n");
    }
    rt_term_destroy(term);
    return (result == 0) ? 0 : 1;
}

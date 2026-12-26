/*
 * screen_view.c - the picture of the terminal screen in ndtermx, drawn without SDL.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "screen_view.h"

#include <stdlib.h>
#include <string.h>

#include "text_layer.h"

/* Cells of the largest screen: 132 columns of a VT100 (8 x 20 cells), 25 rows of a TDV. */
#define CELL_W_MAX 8
#define CELL_H_MAX 20
#define ROWS_MAX   25

void screen_view_look(ScreenView *view, const App *app)
{
    view->look = rt_render_look(app->session.settings.model);
    rt_colours_apply(&app->session.settings.colours, &view->look);
    view->colours = app->session.settings.colours;
}

/* Bytes of a row of the picture at scale 1 in a pixel format. */
static size_t row_bytes(RtPixelFormat format)
{
    const size_t width = (size_t)RT_MAX_COLS * CELL_W_MAX;

    switch (format)
    {
    case RT_PIXEL_MONO1:
        return (width + 7u) / 8u;
    case RT_PIXEL_GREY2:
        return (width + 3u) / 4u;
    case RT_PIXEL_ARGB32:
        /* fall through */
    case RT_PIXEL_RGBA_BYTES:
        /* fall through */
    default:
        return width * 4u;
    }
}

size_t screen_view_bytes(RtPixelFormat format)
{
    return row_bytes(format) * (size_t)(ROWS_MAX * CELL_H_MAX);
}

bool screen_view_init_in(ScreenView *view, void *pixels, size_t size, RtPixelFormat format)
{
    if ((view == NULL) || (pixels == NULL) || (size < screen_view_bytes(format)))
    {
        return false;
    }
    memset(pixels, 0, size);
    view->surface = (RtSurface){pixels, RT_MAX_COLS * CELL_W_MAX, ROWS_MAX * CELL_H_MAX,
                                row_bytes(format), format};
    view->k = 1;
    view->owns_pixels = false;
    memset(&view->painter, 0, sizeof view->painter);
    return true;
}

bool screen_view_resize(ScreenView *view, int k)
{
    if (view->owns_pixels)
    {
        free(view->surface.pixels);
    }
    view->surface =
        text_layer_make_surface(RT_MAX_COLS * CELL_W_MAX * k, ROWS_MAX * CELL_H_MAX * k);
    view->owns_pixels = true;
    view->k = k;
    memset(&view->painter, 0, sizeof view->painter);
    return view->surface.pixels != NULL;
}

bool screen_view_is_new(const ScreenView *view, const App *app)
{
    return app->model_changed ||
           (memcmp(&view->colours, &app->session.settings.colours, sizeof view->colours) != 0);
}

int screen_view_paint(ScreenView *view, App *app, const RtSelection *selection,
                      const RtCellFont *font, uint32_t now_ms)
{
    const RtPaint job = {.selection = selection, .now_ms = now_ms, .font = font};
    RtLook look;

    if (screen_view_is_new(view, app))
    {
        /* another terminal or other colours: copy and draw all again */
        memset(&view->screen, 0, sizeof view->screen);
        memset(&view->painter, 0, sizeof view->painter);
        screen_view_look(view, app);
        app->model_changed = false;
    }
    (void)rt_term_copy(app->session.term, &view->screen);
    look = view->look;
    look.scale_x *= view->k;
    look.scale_y *= view->k;
    const int drawn = rt_render_paint(&view->painter, &view->screen, &look, &view->surface, &job);

    return (drawn >= 0) ? drawn : -1;
}

void screen_view_free(ScreenView *view)
{
    if (view != NULL)
    {
        if (view->owns_pixels)
        {
            free(view->surface.pixels);
        }
        view->surface.pixels = NULL;
        view->owns_pixels = false;
    }
}

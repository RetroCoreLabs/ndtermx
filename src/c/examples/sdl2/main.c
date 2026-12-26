/*
 * main.c - a window with a terminal and its keyboard, with SDL 2.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 *   rt_sdl2 [-m tdv2200|vt100] [-c COMMAND] [--shot SCREEN.ppm [KEYBOARD.ppm]]
 *
 * Runs COMMAND, or the shell, on a pseudo terminal; a TDV 2200 unless vt100 is given. With --shot
 * it writes, when the command has ended, what was drawn in the window, read back from SDL; the
 * time is then 0, so that blinking things are shown.
 */
#include <SDL.h>
#include <stdio.h>
#include <string.h>

#include "../common/host.h"
#include "../common/sdl_keys.h"

#define LONGEST_WAIT_MS 10 /* how long what the command writes may lie unread */

typedef struct
{
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *screen;
    SDL_Texture *keyboard;
    Host host;
    const char *shot_screen; /* NULL: not asked for */
    const char *shot_keyboard;
    bool quit;
} App;

static SDL_Texture *make_texture(SDL_Renderer *renderer, const RtSurface *surface)
{
    SDL_Texture *texture =
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                          surface->width, surface->height);

    if (texture != NULL)
    {
        (void)SDL_SetTextureScaleMode(texture, SDL_ScaleModeNearest); /* only looks */
    }
    return texture;
}

static bool open_window(App *app)
{
    const RtSurface *screen = &app->host.screen_surface;
    const RtSurface *keys = &app->host.keyboard_surface;
    const int width = (screen->width > keys->width) ? screen->width : keys->width;
    const int height = screen->height + keys->height;

    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        return false;
    }
    app->window = SDL_CreateWindow("RetroTerm", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                   width, height, SDL_WINDOW_RESIZABLE);
    app->renderer = (app->window != NULL) ? SDL_CreateRenderer(app->window, -1, 0) : NULL;
    if ((app->renderer == NULL) || (SDL_RenderSetLogicalSize(app->renderer, width, height) != 0))
    {
        return false;
    }
    app->screen = make_texture(app->renderer, screen);
    if (keys->pixels != NULL)
    {
        app->keyboard = make_texture(app->renderer, keys);
    }
    SDL_StartTextInput();
    return (app->screen != NULL) && ((keys->pixels == NULL) || (app->keyboard != NULL));
}

static unsigned mods_of(unsigned mod)
{
    return (((mod & KMOD_SHIFT) != 0) ? RT_MOD_SHIFT : 0u) |
           (((mod & KMOD_CTRL) != 0) ? RT_MOD_CTRL : 0u) |
           (((mod & KMOD_LALT) != 0) ? RT_MOD_ALT : 0u) |
           (((mod & KMOD_CAPS) != 0) ? RT_MOD_CAPS : 0u);
}

/* The logical size makes SDL give the mouse in pixels of the picture. */
static void handle(App *app, const SDL_Event *event)
{
    switch (event->type)
    {
    case SDL_QUIT:
        app->quit = true;
        break;
    case SDL_KEYDOWN:
        host_key(&app->host, sdl_host_key((int)event->key.keysym.scancode),
                 mods_of(event->key.keysym.mod));
        break;
    case SDL_TEXTINPUT:
        host_text(&app->host, event->text.text);
        break;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        if (event->button.button == SDL_BUTTON_LEFT)
        {
            host_mouse(&app->host, event->button.x, event->button.y,
                       event->type == SDL_MOUSEBUTTONDOWN, false);
        }
        break;
    case SDL_MOUSEMOTION:
        if ((event->motion.state & SDL_BUTTON_LMASK) != 0)
        {
            host_mouse(&app->host, event->motion.x, event->motion.y, true, true);
        }
        break;
    default:
        break;
    }
}

/* Put the pixels in the window. Returns false on a failure of SDL. */
static bool draw(App *app, uint32_t now_ms)
{
    const RtSurface *screen = &app->host.screen_surface;
    const RtSurface *keys = &app->host.keyboard_surface;
    const SDL_Rect screen_at = {0, 0, screen->width, screen->height};
    const SDL_Rect keys_at = {0, screen->height, keys->width, keys->height};
    bool new_screen = false;
    bool new_keys = false;

    host_draw(&app->host, now_ms, &new_screen, &new_keys);
    return (!new_screen ||
            (SDL_UpdateTexture(app->screen, NULL, screen->pixels, (int)screen->stride) == 0)) &&
           (!new_keys ||
            (SDL_UpdateTexture(app->keyboard, NULL, keys->pixels, (int)keys->stride) == 0)) &&
           (SDL_RenderClear(app->renderer) == 0) &&
           (SDL_RenderCopy(app->renderer, app->screen, NULL, &screen_at) == 0) &&
           ((app->keyboard == NULL) ||
            (SDL_RenderCopy(app->renderer, app->keyboard, NULL, &keys_at) == 0));
}

/* Write a part of the window as it was drawn. */
static bool shoot(App *app, const char *path, SDL_Rect part)
{
    SDL_Surface *argb =
        SDL_CreateRGBSurfaceWithFormat(0, part.w, part.h, 32, SDL_PIXELFORMAT_ARGB8888);
    bool ok = false;

    if ((argb != NULL) && (SDL_RenderReadPixels(app->renderer, &part, SDL_PIXELFORMAT_ARGB8888,
                                                argb->pixels, argb->pitch) == 0))
    {
        const RtSurface surface = {argb->pixels, argb->w, argb->h, (size_t)argb->pitch,
                                   RT_PIXEL_ARGB32};

        ok = host_write_ppm(path, &surface) == 0;
    }
    SDL_FreeSurface(argb);
    return ok;
}

static bool shoot_all(App *app)
{
    const RtSurface *keys = &app->host.keyboard_surface;
    const SDL_Rect keys_at = {0, app->host.screen_surface.height, keys->width, keys->height};
    SDL_Rect screen_at = {0, 0, 0, 0};

    rt_render_size(&app->host.screen, &app->host.look, &screen_at.w, &screen_at.h);
    return draw(app, 0u) && shoot(app, app->shot_screen, screen_at) &&
           ((app->shot_keyboard == NULL) || (keys->pixels == NULL) ||
            shoot(app, app->shot_keyboard, keys_at));
}

static bool run(App *app)
{
    bool ok = true;

    while (ok && !app->quit && !app->host.ended)
    {
        SDL_Event event;
        bool got = SDL_WaitEventTimeout(&event, LONGEST_WAIT_MS) != 0;

        while (got)
        {
            handle(app, &event);
            got = SDL_PollEvent(&event) != 0;
        }
        host_read(&app->host);
        ok = draw(app, SDL_GetTicks());
        SDL_RenderPresent(app->renderer);
    }
    return ok && ((app->shot_screen == NULL) || shoot_all(app));
}

int main(int argc, char **argv)
{
    static App app;
    RtModel model = RT_MODEL_TDV2200;
    const char *command = NULL;

    for (int i = 1; i < argc; i += 2)
    {
        if (((i + 1) < argc) && (strcmp(argv[i], "-m") == 0))
        {
            model = (strcmp(argv[i + 1], "vt100") == 0) ? RT_MODEL_VT100 : RT_MODEL_TDV2200;
        }
        else if (((i + 1) < argc) && (strcmp(argv[i], "-c") == 0))
        {
            command = argv[i + 1];
        }
        else if (((i + 1) < argc) && (strcmp(argv[i], "--shot") == 0))
        {
            app.shot_screen = argv[i + 1];
            app.shot_keyboard = argv[i + 2]; /* NULL after the last one */
            break;
        }
        else
        {
            (void)fprintf(stderr, "usage: rt_sdl2 [-m tdv2200|vt100] [-c COMMAND] "
                                  "[--shot SCREEN.ppm [KEYBOARD.ppm]]\n");
            return 2;
        }
    }
    const bool ok = (host_open(&app.host, model, command) == 0) && open_window(&app) && run(&app);

    if (!ok)
    {
        (void)fprintf(stderr, "rt_sdl2: failed %s\n", SDL_GetError());
    }
    if (app.keyboard != NULL)
    {
        SDL_DestroyTexture(app.keyboard);
    }
    if (app.screen != NULL)
    {
        SDL_DestroyTexture(app.screen);
    }
    if (app.renderer != NULL)
    {
        SDL_DestroyRenderer(app.renderer);
    }
    if (app.window != NULL)
    {
        SDL_DestroyWindow(app.window);
    }
    SDL_Quit();
    host_close(&app.host);
    return ok ? 0 : 1;
}

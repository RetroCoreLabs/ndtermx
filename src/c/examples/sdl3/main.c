/*
 * main.c - a window with a terminal and its keyboard, with SDL 3.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 *   rt_sdl3 [-m tdv2200|vt100] [-c COMMAND] [--shot SCREEN.ppm [KEYBOARD.ppm]]
 *
 * Runs COMMAND, or the shell, on a pseudo terminal; a TDV 2200 unless vt100 is given. With --shot
 * it writes, when the command has ended, what was drawn in the window, read back from SDL; the
 * time is then 0, so that blinking things are shown.
 */
#include <SDL3/SDL.h>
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
        (void)SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST); /* only looks */
    }
    return texture;
}

static bool open_window(App *app)
{
    const RtSurface *screen = &app->host.screen_surface;
    const RtSurface *keys = &app->host.keyboard_surface;
    const int width = (screen->width > keys->width) ? screen->width : keys->width;
    const int height = screen->height + keys->height;

    if (!SDL_Init(SDL_INIT_VIDEO) ||
        !SDL_CreateWindowAndRenderer("RetroTerm", width, height, SDL_WINDOW_RESIZABLE, &app->window,
                                     &app->renderer) ||
        !SDL_SetRenderLogicalPresentation(app->renderer, width, height,
                                          SDL_LOGICAL_PRESENTATION_LETTERBOX))
    {
        return false;
    }
    app->screen = make_texture(app->renderer, screen);
    if (keys->pixels != NULL)
    {
        app->keyboard = make_texture(app->renderer, keys);
    }
    return (app->screen != NULL) && ((keys->pixels == NULL) || (app->keyboard != NULL)) &&
           SDL_StartTextInput(app->window);
}

static unsigned mods_of(SDL_Keymod mod)
{
    return (((mod & SDL_KMOD_SHIFT) != 0) ? RT_MOD_SHIFT : 0u) |
           (((mod & SDL_KMOD_CTRL) != 0) ? RT_MOD_CTRL : 0u) |
           (((mod & SDL_KMOD_LALT) != 0) ? RT_MOD_ALT : 0u) |
           (((mod & SDL_KMOD_CAPS) != 0) ? RT_MOD_CAPS : 0u);
}

static void handle(App *app, SDL_Event *event)
{
    (void)SDL_ConvertEventToRenderCoordinates(app->renderer, event); /* keeps it on failure */
    switch (event->type)
    {
    case SDL_EVENT_QUIT:
        app->quit = true;
        break;
    case SDL_EVENT_KEY_DOWN:
        host_key(&app->host, sdl_host_key((int)event->key.scancode), mods_of(event->key.mod));
        break;
    case SDL_EVENT_TEXT_INPUT:
        host_text(&app->host, event->text.text);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event->button.button == SDL_BUTTON_LEFT)
        {
            host_mouse(&app->host, (int)event->button.x, (int)event->button.y,
                       event->type == SDL_EVENT_MOUSE_BUTTON_DOWN, false);
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if ((event->motion.state & SDL_BUTTON_LMASK) != 0)
        {
            host_mouse(&app->host, (int)event->motion.x, (int)event->motion.y, true, true);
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
    const SDL_FRect screen_at = {0.0f, 0.0f, (float)screen->width, (float)screen->height};
    const SDL_FRect keys_at = {0.0f, (float)screen->height, (float)keys->width,
                               (float)keys->height};
    bool new_screen = false;
    bool new_keys = false;

    host_draw(&app->host, now_ms, &new_screen, &new_keys);
    return (!new_screen ||
            SDL_UpdateTexture(app->screen, NULL, screen->pixels, (int)screen->stride)) &&
           (!new_keys || SDL_UpdateTexture(app->keyboard, NULL, keys->pixels, (int)keys->stride)) &&
           SDL_RenderClear(app->renderer) &&
           SDL_RenderTexture(app->renderer, app->screen, NULL, &screen_at) &&
           ((app->keyboard == NULL) ||
            SDL_RenderTexture(app->renderer, app->keyboard, NULL, &keys_at));
}

/* Write a part of the window as it was drawn. */
static bool shoot(App *app, const char *path, SDL_Rect part)
{
    SDL_Surface *read = SDL_RenderReadPixels(app->renderer, &part);
    SDL_Surface *argb = (read != NULL) ? SDL_ConvertSurface(read, SDL_PIXELFORMAT_ARGB8888) : NULL;
    bool ok = false;

    if (argb != NULL)
    {
        const RtSurface surface = {argb->pixels, argb->w, argb->h, (size_t)argb->pitch,
                                   RT_PIXEL_ARGB32};

        ok = host_write_ppm(path, &surface) == 0;
    }
    SDL_DestroySurface(argb);
    SDL_DestroySurface(read);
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
        bool got = SDL_WaitEventTimeout(&event, LONGEST_WAIT_MS);

        while (got)
        {
            handle(app, &event);
            got = SDL_PollEvent(&event);
        }
        host_read(&app->host);
        ok = draw(app, (uint32_t)SDL_GetTicks()) && SDL_RenderPresent(app->renderer);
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
            (void)fprintf(stderr, "usage: rt_sdl3 [-m tdv2200|vt100] [-c COMMAND] "
                                  "[--shot SCREEN.ppm [KEYBOARD.ppm]]\n");
            return 2;
        }
    }
    const bool ok = (host_open(&app.host, model, command) == 0) && open_window(&app) && run(&app);

    if (!ok)
    {
        (void)fprintf(stderr, "rt_sdl3: failed %s\n", SDL_GetError());
    }
    SDL_DestroyTexture(app.keyboard);
    SDL_DestroyTexture(app.screen);
    SDL_DestroyRenderer(app.renderer);
    SDL_DestroyWindow(app.window);
    SDL_Quit();
    host_close(&app.host);
    return ok ? 0 : 1;
}

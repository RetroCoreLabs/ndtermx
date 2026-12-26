/*
 * main.c - ndtermx: a TDV 2200 or VT100 terminal in a window of its own, with SDL 2, connected
 * by telnet or a serial port. The command line is that of ndterm.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The window, from the top:
 *
 *   the screen     drawn by rt_render_paint with the fonts of the terminal (8 x 14 TDV ROM font)
 *   the status bar two rows: the status line of app.c, and the buttons Menu, Keyboard and
 *                  Quit; left out with "statusbar = off" in the settings, and in fullscreen
 *   the keyboard   the TDV 2200 keyboard of rt_vk_render_font, shown and hidden with
 *                  Shift+F11, the Keyboard button or the menu; in VT100 mode too, where a key
 *                  types the character of
 *                  its label (rt_vkeyboard.h has no VT100 keyboard). It
 *                  is as wide as the screen and drawn at the pixels it has in the window, so it
 *                  stays sharp at any window size; its labels are DejaVu Sans (key_font.c).
 *
 * The window can be made any size; the picture is scaled to it, keeping its shape. A dot of the
 * TDV font is shown 4 high for 3 wide (TALL below). F11 makes it fill the PC screen, without the
 * status bar, and back. F12 opens the menu of app.c, drawn over the screen. The menu box and the
 * status bar are not drawn by code of their own: their ANSI text goes into small VT100 terminals
 * of the library (the menu box is made by menu_draw, the same as in ndterm) and those are drawn
 * by rt_render_paint too. Text marked with the mouse is copied to the clipboard.
 */
#include <SDL.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "key_font.h"
#include "screen_font.h"
#include "screen_view.h"
#include "text_layer.h"
#include "retroterm/rt_colours.h"
#include "png_write.h"
#include "retroterm/rt_render.h"
#include "retroterm/rt_tek.h"
#include "retroterm/rt_term.h"
#include "retroterm/rt_vk_render.h"
#include "sdl_keys.h"
#include "version.h"

#define PROGRAM      "ndtermx"
#define WAIT_MS      10 /* longest wait for an event; the line is read this often */
#define BAR_ROWS     2  /* rows of the status bar */
#define BORDER       8  /* picture pixels round everything (layout_of) */
/* The height a number of TDV dots is shown at, in the unit of a dot's width: a dot is 4 high for
 * 3 wide. Measured in two pictures NOTIS-BG draws on the TDV 2200 (src/c/tests/tek/notis-bg): the
 * chart its form calls 270 wide and 190 high is 616 x 290 dots, and a round pie has a radius of
 * 125 dots across and 84.5 up, on a picture of 720 x 350 for the 640 x 350 of the text. Both
 * give 1.31 to 1.33. The 640 x 350 screen is then near 4:3, as the 640 x 480 of the VT100, whose
 * look (rt_render_look) has the shape in it already. */
#define TALL(dots)   (((dots) * 4) / 3)
#define DOTS_K       3 /* the bar, the menu and the graphics are sent to SDL this much larger */
#define COPY_BYTES   16384u
#define KEY_F11      (RT_HOST_F1 + 10) /* fullscreen; with Shift the keyboard */
/* The smallest keyboard where every label of every language fits whole in DejaVu Sans, measured
 * 4 December 2026 (test_key_font). PC keys held at once that light drawn keys, and the time after
 * which all lit keys go back without a key-up (EnsureMirrorReleaseTimer of the C# RetroTerm). */
#define KEYS_PERCENT_MIN 48
#define LIT_MAX          16
#define LIT_MS           2000u

/* A text layer (text_layer.h) and the SDL texture it is shown with. */
typedef struct
{
    TextLayer text;
    SDL_Texture *texture;
} Layer;

/* The program; one of it, used by its one thread. */
typedef struct
{
    App app;
    SDL_Window *window;
    SDL_Renderer *renderer;
    /* The terminal's screen. */
    ScreenView view; /* the terminal's screen as a picture (screen_view.h) */
    SDL_Texture *texture;
    RtSelection selection;
    bool selecting;
    /* The status bar and the menu box. They share one VT100 (Ronny, 5 December 2026: a whole
       terminal each is about 122 KB on the RP2350pc): every text_layer_paint clears it and writes the
       layer's whole text, so nothing of one layer is left in it for the other. */
    RtTerm *text_term;
    Layer bar;
    Layer overlay;
    /* The drawn keyboard. */
    RtVKeyboard keyboard;
    RtSurface keyboard_surface;
    SDL_Texture *keyboard_texture;
    /* The TD720 graphics board's picture (rt_term_graphics): lit dots in the text colour, the
       rest transparent, drawn over the screen. How the real 9 S mixes the two pictures is not
       known; this is RetroCore's assumption (OR, the same top-left corner; its BUGS.md). */
    SDL_Texture *graphics_texture;
    RtSurface graphics_surface;
    uint8_t graphics_drawn[RT_TD720_HEIGHT][RT_TD720_ROW_BYTES]; /* the dots last painted */
    bool graphics_any;                                             /* some dot is lit */
    /* The mouse pointer is the light pen: a crosshair while the pen waits for its hit (the board
       itself draws no cross-hair then, 1EB1; the real pen was seen on the glass). */
    /* --keylog: every key from the PC and the bytes it sent; the last line also for MCP
       terminal_pckey (Ronny, 12 December 2026: Alt+P did not give SKRIV) */
    FILE *keylog;
    char key_line[256];
    SDL_Texture *tek_texture; /* the VT100's Tektronix 4014 picture (CSI ? 38 h) */
    RtSurface tek_surface;
    /* After ESC ETX the picture stays shown until the next key or click, as xterm keeps its
       Tektronix window beside the text one (vttest draws its grid and leaves at once). */
    bool tek_was_on;
    bool tek_kept;
    SDL_Cursor *pen_cursor;
    bool pen_shown;
    int keyboard_percent;
    bool keyboard_shown;
    bool fullscreen; /* F11: the window fills the PC screen and the status bar is left out */
    bool asking; /* the question box of ask_user is shown in the overlay */
    bool keyboard_dirty;
    bool ttf;          /* SDL_ttf started: labels in DejaVu Sans, else the ROM font */
    char font[SETTINGS_LAST_MAX + 1u]; /* the screen font in use: settings "font" */
    bool screen_ttf;                   /* the screen is drawn in TrueType (screen_font.c) */
    RtLampState keyboard_lamps[RT_LAMPS]; /* the lamps as last drawn on the keyboard */
    /* Keys lit while a key of the PC is down (RetroTerm's MirrorKeyEvent): which PC key lit which
       drawn key, so that its key-up puts back the same ones whatever is held then. */
    struct
    {
        int host;
        int index;
    } lit[LIT_MAX];
    int lit_count;
    uint32_t lit_until; /* SDL_GetTicks when all go back; 0: no timer running */
    bool swallow_text;  /* the key was carried out: the text SDL gives for it is left out */
    int width;          /* logical size of the window as last set */
    int height;
} Window;

/* The icon of the window, 32 x 32: a terminal screen with "ND" in green on dark green, in a
 * grey frame of 2 pixels. Drawn here because the repository has no picture files. Each letter
 * is 5 x 7 cells of 2 x 3 pixels (10 x 21); a row is 5 bits, the leftmost cell in bit 4. */
#define ICON_SIZE   32
#define ICON_FRAME  0xFF606060u
#define ICON_SCREEN 0xFF0A2A0Au
#define ICON_TEXT   0xFF40FF40u

static void set_icon(SDL_Window *window)
{
    static const uint8_t k_letters[2][7] = {
        {0x11u, 0x19u, 0x15u, 0x13u, 0x11u, 0x11u, 0x11u}, /* N */
        {0x1Eu, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x1Eu}, /* D */
    };
    static uint32_t pixels[ICON_SIZE * ICON_SIZE];

    for (int y = 0; y < ICON_SIZE; y++)
    {
        for (int x = 0; x < ICON_SIZE; x++)
        {
            const bool frame =
                (x < 2) || (y < 2) || (x >= (ICON_SIZE - 2)) || (y >= (ICON_SIZE - 2));

            pixels[(y * ICON_SIZE) + x] = frame ? ICON_FRAME : ICON_SCREEN;
        }
    }
    for (int letter = 0; letter < 2; letter++)
    {
        for (int row = 0; row < 7; row++)
        {
            for (int bit = 0; bit < 5; bit++)
            {
                if ((k_letters[letter][row] & (0x10u >> (unsigned)bit)) == 0u)
                {
                    continue;
                }
                /* N in x 5 to 14, D in x 17 to 26, y 5 to 25: inside the frame (2 to 29). */
                const int x0 = 5 + (letter * 12) + (bit * 2);
                const int y0 = 5 + (row * 3);

                for (int dy = 0; dy < 3; dy++)
                {
                    for (int dx = 0; dx < 2; dx++)
                    {
                        pixels[((y0 + dy) * ICON_SIZE) + x0 + dx] = ICON_TEXT;
                    }
                }
            }
        }
    }
    SDL_Surface *icon = SDL_CreateRGBSurfaceWithFormatFrom(pixels, ICON_SIZE, ICON_SIZE, 32,
                                                           ICON_SIZE * 4, SDL_PIXELFORMAT_ARGB8888);

    if (icon != NULL) /* without an icon the window still works */
    {
        SDL_SetWindowIcon(window, icon);
        SDL_FreeSurface(icon);
    }
}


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

/* A texture for a picture whose dots are sent DOTS_K times larger (send_dots). SDL then mixes
 * at most the edge of a dot into the next. Made larger from single dots without mixing, some
 * rows and columns came out a pixel thicker than others at every scale that is not whole. */
static SDL_Texture *make_dots_texture(SDL_Renderer *renderer, const RtSurface *surface)
{
    const RtSurface large = {NULL, surface->width * DOTS_K, surface->height * DOTS_K, 0u,
                             RT_PIXEL_ARGB32};
    SDL_Texture *texture = make_texture(renderer, &large);

    if (texture != NULL)
    {
        (void)SDL_SetTextureScaleMode(texture, SDL_ScaleModeLinear); /* only looks */
    }
    return texture;
}

/* Send the first rows of a picture to its texture of make_dots_texture; false when SDL fails. */
static bool send_dots(SDL_Texture *texture, const RtSurface *surface, int rows)
{
    const SDL_Rect part = {0, 0, surface->width * DOTS_K, rows * DOTS_K};
    const size_t row_bytes = (size_t)part.w * sizeof(uint32_t);
    void *pixels = NULL;
    int pitch = 0;

    if (SDL_LockTexture(texture, &part, &pixels, &pitch) != 0)
    {
        return false;
    }
    for (int y = 0; y < rows; y++)
    {
        const uint8_t *const from =
            (const uint8_t *)surface->pixels + ((size_t)y * surface->stride);
        uint8_t *const to = (uint8_t *)pixels + ((size_t)(y * DOTS_K) * (size_t)pitch);

        for (int x = 0; x < part.w; x++)
        {
            memcpy(to + ((size_t)x * sizeof(uint32_t)),
                   from + ((size_t)(x / DOTS_K) * sizeof(uint32_t)), sizeof(uint32_t));
        }
        for (int i = 1; i < DOTS_K; i++)
        {
            memcpy(to + ((size_t)i * (size_t)pitch), to, row_bytes);
        }
    }
    SDL_UnlockTexture(texture);
    return true;
}

/* A layer drawn from the shared text VT100, and its texture; false without memory or
 * texture. */
static bool make_layer(SDL_Renderer *renderer, Layer *layer, RtTerm *term)
{
    layer->texture = text_layer_init(&layer->text, term)
                         ? make_dots_texture(renderer, &layer->text.surface)
                         : NULL;
    return layer->texture != NULL;
}

static void free_layer(Layer *layer)
{
    if (layer->texture != NULL)
    {
        SDL_DestroyTexture(layer->texture);
    }
    text_layer_free(&layer->text);
}

/* The keyboard drawn at a width in pixels of the window (not of the picture, which SDL scales),
 * so that it is sharp at any size. A new surface and texture only when the scale changes. */
static void size_keyboard(Window *w, int pixels_wide)
{
    int width = 0;
    int height = 0;

    rt_vk_render_size(100, &width, &height);
    int percent = (width > 0) ? ((100 * pixels_wide) / width) : 100;

    /* Smaller than that, SDL scales the keyboard down instead: the labels stay whole. */
    percent = (percent < KEYS_PERCENT_MIN) ? KEYS_PERCENT_MIN : percent;
    percent = (percent > RT_VK_PERCENT_MAX) ? RT_VK_PERCENT_MAX : percent;
    if ((percent == w->keyboard_percent) && (w->keyboard_texture != NULL))
    {
        return;
    }
    if (w->keyboard_texture != NULL)
    {
        SDL_DestroyTexture(w->keyboard_texture);
        w->keyboard_texture = NULL;
    }
    free(w->keyboard_surface.pixels);
    rt_vk_render_size(percent, &width, &height);
    w->keyboard_surface = text_layer_make_surface(width, height);
    w->keyboard_percent = percent;
    w->keyboard_dirty = true;
    if (w->keyboard_surface.pixels != NULL)
    {
        w->keyboard_texture = make_texture(w->renderer, &w->keyboard_surface);
    }
}

/* The look of the screen: that of the model, in the colours of the settings (rt_colours.h). */
/* --shot: the screen as ndtermx draws it (colours and screen font of the settings) at scale 1
 * and time 0, as rt_dump draws it, written as P6 PPM. No window is opened, so it also runs where
 * there is no display. False when the picture can not be made or written. */
static bool shoot(Window *w, const char *path)
{
    const RtCellFont cell_font = {screen_font_draw, NULL};
    RtPainter painter;
    int width = 0;
    int height = 0;
    bool ok = false;

    screen_view_look(&w->view, &w->app);
    const bool ttf =
        (key_font_open() == 0) && (screen_font_choose(w->app.session.settings.font) == 1);
    const RtPaint job = {.font = ttf ? &cell_font : NULL};

    memset(&painter, 0, sizeof painter);
    (void)rt_term_copy(w->app.session.term, &w->view.screen);
    rt_render_size(&w->view.screen, &w->view.look, &width, &height);
    RtSurface surface = text_layer_make_surface(width, height);
    FILE *f = (surface.pixels != NULL) ? fopen(path, "wb") : NULL;

    if ((f != NULL) && (rt_render_paint(&painter, &w->view.screen, &w->view.look, &surface, &job) >= 0))
    {
        ok = fprintf(f, "P6\n%d %d\n255\n", width, height) > 0;
        for (int y = 0; ok && (y < height); y++)
        {
            const uint32_t *row = (const uint32_t *)(const void *)((const uint8_t *)surface.pixels +
                                                                   ((size_t)y * surface.stride));

            for (int x = 0; ok && (x < width); x++)
            {
                const uint8_t rgb[3] = {(uint8_t)((row[x] >> 16u) & 0xFFu),
                                        (uint8_t)((row[x] >> 8u) & 0xFFu),
                                        (uint8_t)(row[x] & 0xFFu)};

                ok = fwrite(rgb, 1, sizeof rgb, f) == sizeof rgb;
            }
        }
    }
    ok = (f != NULL) && (fclose(f) == 0) && ok;
    free(surface.pixels);
    screen_font_close();
    key_font_close();
    return ok;
}

/* Set by SIGTERM and SIGINT: the system, or the shell the program was started from, ends it. It
   then ends at once, without the question that closing the window asks (Ronny, 13 December 2026);
   in a hidden window nobody could answer that. */
static volatile sig_atomic_t s_end;

static void on_end(int signal_number)
{
    (void)signal_number;
    s_end = 1;
}

static bool open_window(Window *w)
{
    int width = 0;
    int height = 0;

    (void)SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1"); /* SDL would make them SDL_QUIT */
    (void)signal(SIGTERM, on_end); /* if this fails the signal ends the program by itself */
    (void)signal(SIGINT, on_end);
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        return false;
    }
    screen_view_look(&w->view, &w->app);
    w->ttf = (key_font_open() == 0); /* without it the labels are in the ROM font */
    (void)screen_view_resize(&w->view, 1); /* no pixels: seen below */
    /* The TDV's 640 x 350 dots at 1.5 pixels wide, so 2 high: every row has the same height. */
    w->window = SDL_CreateWindow(
        PROGRAM, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ((640 + (2 * BORDER)) * 3) / 2,
        ((TALL(350) + TALL(BAR_ROWS * 14) + (2 * BORDER)) * 3) / 2, SDL_WINDOW_RESIZABLE);
    if (w->window != NULL)
    {
        set_icon(w->window);
    }
    w->renderer = (w->window != NULL) ? SDL_CreateRenderer(w->window, -1, 0) : NULL;
    if ((w->renderer == NULL) || (w->view.surface.pixels == NULL))
    {
        return false;
    }
    w->texture = make_texture(w->renderer, &w->view.surface);
    w->text_term = rt_term_create(RT_MODEL_VT100, NULL, NULL);
    if ((w->texture == NULL) || !make_layer(w->renderer, &w->bar, w->text_term) ||
        !make_layer(w->renderer, &w->overlay, w->text_term) ||
        (SDL_SetTextureBlendMode(w->overlay.texture, SDL_BLENDMODE_BLEND) != 0))
    {
        return false;
    }
    rt_render_size(&w->view.screen, &w->view.look, &width, &height);
    size_keyboard(w, width);
    SDL_StartTextInput();
    return w->keyboard_texture != NULL;
}

static void close_window(Window *w)
{
    free_layer(&w->bar);
    free_layer(&w->overlay);
    rt_term_destroy(w->text_term);
    w->text_term = NULL;
    if (w->keyboard_texture != NULL)
    {
        SDL_DestroyTexture(w->keyboard_texture);
    }
    if (w->graphics_texture != NULL)
    {
        SDL_DestroyTexture(w->graphics_texture);
    }
    if (w->pen_cursor != NULL)
    {
        SDL_FreeCursor(w->pen_cursor);
    }
    if (w->tek_texture != NULL)
    {
        SDL_DestroyTexture(w->tek_texture);
    }
    free(w->tek_surface.pixels);
    free(w->graphics_surface.pixels);
    if (w->texture != NULL)
    {
        SDL_DestroyTexture(w->texture);
    }
    if (w->renderer != NULL)
    {
        SDL_DestroyRenderer(w->renderer);
    }
    if (w->window != NULL)
    {
        SDL_DestroyWindow(w->window);
    }
    screen_view_free(&w->view);
    free(w->keyboard_surface.pixels);
    screen_font_close();
    key_font_close();
    SDL_Quit();
}

/* Sizes of the parts of the window, in logical pixels. */
typedef struct
{
    int screen_w;
    int screen_h;
    int dots_h; /* the rows of dots the terminal's screen is drawn in; screen_h is its height */
    int bar_h;
    int keys_h;
    int border; /* room around everything, so the first dots are not on the window's frame */
    int width;
    int height;
} Layout;

/* The status bar is drawn unless the settings say "statusbar = off" or F11 made it fullscreen. */
static bool bar_shown(const Window *w)
{
    return w->app.session.settings.statusbar && !w->fullscreen;
}

static Layout layout_of(const Window *w)
{
    Layout l = {0};
    /* Also in VT100 mode: there it shows where the special characters are (vk_press). */
    const bool keys = w->keyboard_shown;

    rt_render_size(&w->view.screen, &w->view.look, &l.screen_w, &l.dots_h);
    l.screen_h = (w->view.screen.model == RT_MODEL_VT100) ? l.dots_h : TALL(l.dots_h);
    if (w->tek_was_on || w->tek_kept)
    {
        /* the Tektronix 4014 picture is shown: the screen takes its shape, 1024 x 780, as
           xterm gives its Tektronix window its own size (the text screen is covered) */
        l.screen_h = (l.screen_w * RT_TEK4014_HEIGHT) / RT_TEK4014_WIDTH;
    }
    /* the bar is drawn in the TDV font (text_layer.c), whatever the terminal is */
    l.bar_h =
        bar_shown(w) ? TALL((w->bar.text.surface.height / w->bar.text.screen.rows) * BAR_ROWS) : 0;
    /* The keyboard is as wide as the screen in the picture, with its own shape. */
    int kw = 0;
    int kh = 0;

    rt_vk_render_size(100, &kw, &kh);
    l.keys_h = (keys && (kw > 0)) ? ((l.screen_w * kh) / kw) : 0;
    /* 8 picture pixels, one TDV character width, on every side (Ronny, 10 December 2026: the
       first pixels of the text were squeezed into the window frame) */
    l.border = BORDER;
    l.width = l.screen_w + (2 * l.border);
    /* The bar is not counted: it is cut to the width of the screen. */
    l.height = l.screen_h + l.bar_h + l.keys_h + (2 * l.border);
    return l;
}

static unsigned mods_of(unsigned mod)
{
    return (((mod & KMOD_SHIFT) != 0) ? RT_MOD_SHIFT : 0u) |
           (((mod & KMOD_CTRL) != 0) ? RT_MOD_CTRL : 0u) |
           (((mod & KMOD_ALT) != 0) ? RT_MOD_ALT : 0u) |
           (((mod & KMOD_CAPS) != 0) ? RT_MOD_CAPS : 0u);
}

static void toggle_keyboard(Window *w)
{
    w->keyboard_shown = !w->keyboard_shown;
    w->keyboard_dirty = true;
    w->app.menu.keyboard_shown = w->keyboard_shown; /* the menu row says Show or Hide */
}

/* F11: fill the PC screen (SDL's desktop fullscreen, no change of video mode) or go back to
 * the window. The status bar goes with it (bar_shown). */
static void toggle_fullscreen(Window *w)
{
    const bool full = !w->fullscreen;

    if (SDL_SetWindowFullscreen(w->window, full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0u) == 0)
    {
        w->fullscreen = full;
    }
}

static void press_button(Window *w, TextLayerButton button)
{
    const KeyEvent f12 = {.kind = KEY_EVENT_KEY, .host = RT_HOST_F1 + 11};

    switch (button)
    {
    case TEXT_LAYER_BUTTON_MENU:
        (void)app_event(&w->app, &f12);
        break;
    case TEXT_LAYER_BUTTON_KEYBOARD:
        toggle_keyboard(w);
        break;
    case TEXT_LAYER_BUTTON_QUIT:
        app_ask_quit(&w->app);
        break;
    case TEXT_LAYER_BUTTON_NONE:
    default:
        break;
    }
}

/* Copy the marked text to the clipboard, as UTF-8. */
static void copy_selection(Window *w)
{
    static char text[COPY_BYTES];

    if (!w->selection.on)
    {
        return;
    }
    (void)rt_screen_text(&w->view.screen, &w->selection, text, sizeof text);
    (void)SDL_SetClipboardText(text); /* nothing to do when the clipboard does not take it */
}

/* A key of the drawn keyboard pressed with the mouse. On a TDV it sends its TDV code. On a VT100
 * (Ronny, 4 December 2026: the TDV keyboard there for now) it types the character of its label
 * in the keyboard language, a key with a word on it (RETURN, TAB, the arrows) acts as its PC key,
 * and one with no meaning there (HJELP, the PUSH keys) sends nothing. SHIFT, CTRL, CAPS and LOCK
 * keep working on the keyboard itself (rt_vkeyboard_press). */
static void vk_press(Window *w, int index, uint8_t *bytes)
{
    const bool shift = w->keyboard.shift;
    const bool ctrl = w->keyboard.ctrl;
    const bool caps = w->keyboard.caps;
    Session *session = &w->app.session;
    RtState state;
    RtVKey vkey;

    rt_term_state(session->term, &state); /* the key gives the codes of the terminal's mode */
    w->keyboard.extended = rt_keys_modes(&state, session->settings.language).extended;
    const RtKeyPress press = rt_vkeyboard_press(&w->keyboard, index, 0u, bytes, RT_KEYS_MAX);

    w->keyboard.held = index + 1;
    w->keyboard_dirty = true;
    if (session->settings.model == RT_MODEL_TDV2200)
    {
        session_send_press(session, &press, bytes);
        return;
    }
    if ((press.bytes == RT_KEYS_E_LOCAL) || (rt_vkeyboard_key(index, &vkey) < 0))
    {
        return; /* SHIFT, CTRL, CAPS, LOCK and the other keys of the terminal itself */
    }
    const uint32_t c = rt_vkeyboard_char(vkey.key, session->settings.language, shift, caps);
    const RtKeyInfo *info = rt_keys_info(vkey.key);
    const unsigned mods =
        (shift ? (unsigned)RT_MOD_SHIFT : 0u) | (ctrl ? (unsigned)RT_MOD_CTRL : 0u);

    if ((c != 0u) && !ctrl)
    {
        session_text(session, c, 0u);
    }
    else if ((info != NULL) && (info->host != 0u))
    {
        (void)session_key(session, (int)info->host, mods); /* CTRL and a letter: its code */
    }
    else
    {
        /* no VT100 meaning */
    }
}

/* The mouse: mark text on the screen, press a button of the bar or a key of the keyboard. The
   logical size makes SDL give the mouse in pixels of the picture. */
/* The TD720 board dot under a window pixel, as paint_graphics lays the picture over the screen
   area inside the border; false outside it. */
static bool board_dot_at(const Window *w, int x, int y, int *dot_x, int *dot_y)
{
    const Layout l = layout_of(w);

    return rt_td720_dot_at((RtRect){0, 0, l.screen_w, l.screen_h}, x - l.border, y - l.border,
                           dot_x, dot_y);
}

static void mouse(Window *w, int x, int y, bool down, bool move)
{
    const Layout l = layout_of(w);
    /* from the window's picture to the page inside the border */
    x -= l.border;
    y -= l.border;
    int row = 0;
    int col = 0;

    if (!down)
    {
        w->keyboard_dirty = w->keyboard_dirty || (w->keyboard.held != 0);
        w->keyboard.held = 0;
        if (w->selecting)
        {
            copy_selection(w);
        }
        w->selecting = false;
        return;
    }
    int dot_x = 0;
    int dot_y = 0;

    /* A click on the screen while the TD720 waits for a light pen hit is the hit, any button
       (Ronny, 5 December 2026; RetroTerm the same) */
    if (!move && rt_term_light_pen_waiting(w->app.session.term) &&
        rt_td720_dot_at((RtRect){0, 0, l.screen_w, l.screen_h}, x, y, &dot_x, &dot_y))
    {
        (void)rt_term_light_pen(w->app.session.term, dot_x, dot_y);
        return;
    }
    if (!move && (y >= (l.screen_h + (l.bar_h / 2))) && (y < (l.screen_h + l.bar_h)))
    {
        press_button(w, text_layer_button_at(x / (8 * w->bar.text.look.scale_x)));
        return;
    }
    if (!move && (l.keys_h > 0) && (y >= (l.screen_h + l.bar_h)))
    {
        uint8_t bytes[RT_KEYS_MAX];
        /* from the picture to the pixels the keyboard is drawn in */
        const int kx = (x * w->keyboard_surface.width) / l.screen_w;
        const int ky = ((y - l.screen_h - l.bar_h) * w->keyboard_surface.height) / l.keys_h;
        const int index = rt_vk_render_at(w->keyboard_percent, kx, ky);

        if (index >= 0)
        {
            vk_press(w, index, bytes);
        }
        return;
    }
    /* from the height it is shown at to rows of dots; above the screen stays above it */
    const int dots_y = (y < 0) ? y : ((y * l.dots_h) / l.screen_h);

    if (!rt_render_cell_at(&w->view.screen, &w->view.look, x, dots_y, &row, &col))
    {
        return;
    }
    if (!move)
    {
        w->selection = (RtSelection){.row0 = row, .col0 = col, .row1 = row, .col1 = col};
        w->selecting = true;
    }
    else if (w->selecting)
    {
        w->selection.on = true;
        w->selection.row1 = row;
        w->selection.col1 = col;
    }
    else
    {
        /* the mouse moved with the button down from outside the screen */
    }
}

/* The PC key of an SDL key for lighting the drawn keyboard: the table of the examples, and
 * SHIFT and CTRL alone, which that table leaves out because they type nothing. */
static int mirror_host(SDL_Scancode scancode)
{
    switch (scancode)
    {
    case SDL_SCANCODE_LSHIFT:
        return RT_HOST_LSHIFT;
    case SDL_SCANCODE_RSHIFT:
        return RT_HOST_RSHIFT;
    case SDL_SCANCODE_LCTRL:
    case SDL_SCANCODE_RCTRL:
        return RT_HOST_LCTRL;
    default:
        return sdl_host_key((int)scancode);
    }
}

/* A key of the PC went down: light the keys it reaches, and (re)start the timer. */
static void light_keys(Window *w, const SDL_KeyboardEvent *key)
{
    const int host = mirror_host(key->keysym.scancode);
    int found[2] = {0, 0};
    const int count = (host != 0) ? rt_vkeyboard_mirror(&w->app.session.settings.keys, host,
                                                        mods_of(key->keysym.mod), found, 2)
                                  : 0;

    for (int i = 0; (i < count) && (w->lit_count < LIT_MAX); i++)
    {
        rt_vkeyboard_light(&w->keyboard, found[i], true);
        w->lit[w->lit_count].host = host;
        w->lit[w->lit_count].index = found[i];
        w->lit_count++;
        w->keyboard_dirty = true;
    }
    if (count > 0)
    {
        w->lit_until = SDL_GetTicks() + LIT_MS;
        w->lit_until += (w->lit_until == 0u) ? 1u : 0u; /* 0 means no timer */
    }
}

/* A key of the PC came up: put back the keys it lit; a proper key-up stops the timer, as in
 * RetroTerm. A key still held by another PC key stays lit. */
static void unlight_keys(Window *w, const SDL_KeyboardEvent *key)
{
    const int host = mirror_host(key->keysym.scancode);
    int kept = 0;

    w->lit_until = 0u;
    for (int i = 0; i < w->lit_count; i++)
    {
        if (w->lit[i].host != host)
        {
            w->lit[kept] = w->lit[i];
            kept++;
        }
    }
    w->lit_count = kept;
    rt_vkeyboard_light_none(&w->keyboard);
    for (int i = 0; i < w->lit_count; i++)
    {
        rt_vkeyboard_light(&w->keyboard, w->lit[i].index, true);
    }
    w->keyboard_dirty = true;
}

/* One line of the key log: the PC key (or "text" and its characters), the Shift/Ctrl/Alt/GUI
   held, the program's key number and the bytes the key sent to the host. Kept in key_line and
   written to the --keylog file. */
static void note_key(Window *w, const char *name, unsigned sdl_mods, int host)
{
    const Session *const session = &w->app.session;
    int used = snprintf(w->key_line, sizeof w->key_line, "%s%s%s%s%s host %d sent", name,
                        ((sdl_mods & KMOD_SHIFT) != 0u) ? " +shift" : "",
                        ((sdl_mods & KMOD_CTRL) != 0u) ? " +ctrl" : "",
                        ((sdl_mods & KMOD_ALT) != 0u) ? " +alt" : "",
                        ((sdl_mods & KMOD_GUI) != 0u) ? " +gui" : "", host);

    for (size_t i = 0u; (i < session->typed_count) && (used > 0) &&
                        ((size_t)used < (sizeof w->key_line - 4u));
         i++)
    {
        used += snprintf(&w->key_line[used], sizeof w->key_line - (size_t)used, " %02X",
                         session->typed[i]);
    }
    if (session->typed_count == 0u)
    {
        (void)snprintf(&w->key_line[used], sizeof w->key_line - (size_t)used, " nothing");
    }
    if (w->keylog != NULL)
    {
        (void)fprintf(w->keylog, "%s\n", w->key_line);
        (void)fflush(w->keylog); /* read while the program runs */
    }
}

static void key_down(Window *w, const SDL_KeyboardEvent *key)
{
    if (key->repeat == 0)
    {
        light_keys(w, key);
    }
    else if (w->lit_count > 0)
    {
        /* A held key repeats: lit once, but each repeat starts the timer again, as each KeyDown
           does in RetroTerm, so a key held long stays lit. */
        w->lit_until = SDL_GetTicks() + LIT_MS;
        w->lit_until += (w->lit_until == 0u) ? 1u : 0u;
    }
    const int host = sdl_host_key((int)key->keysym.scancode);
    const KeyEvent event = {.kind = KEY_EVENT_KEY, .host = host, .mods = mods_of(key->keysym.mod)};

    w->swallow_text = false;
    if (host == 0)
    {
        return;
    }
    if ((host == KEY_F11) && !w->app.menu.open)
    {
        if ((event.mods & RT_MOD_SHIFT) != 0u)
        {
            toggle_keyboard(w);
        }
        else
        {
            toggle_fullscreen(w);
        }
        w->swallow_text = true;
        return;
    }
    w->app.session.typed_count = 0u;
    w->swallow_text = app_event(&w->app, &event);
    note_key(w, SDL_GetScancodeName(key->keysym.scancode), key->keysym.mod, host);
}

/* The next character of UTF-8 from SDL, which is valid; 0 at the end. */
static uint32_t next_char(const char **text)
{
    const uint8_t *at = (const uint8_t *)*text;
    const int more = (at[0] < 0xC0u) ? 0 : ((at[0] < 0xE0u) ? 1 : ((at[0] < 0xF0u) ? 2 : 3));
    uint32_t c = (more == 0) ? at[0] : (at[0] & (0x3Fu >> (unsigned)more));

    for (int i = 1; (i <= more) && (at[i] != 0u); i++)
    {
        c = (c << 6u) | (at[i] & 0x3Fu);
        (*text)++;
    }
    *text += (c != 0u) ? 1 : 0;
    return c;
}

static void text_input(Window *w, const char *text)
{
    for (uint32_t c = next_char(&text); (c != 0u) && !w->swallow_text; c = next_char(&text))
    {
        const KeyEvent event = {.kind = KEY_EVENT_TEXT, .codepoint = c};

        (void)app_event(&w->app, &event);
    }
}

/* A click while the VT100's Tektronix 4014 waits for a pick (ESC SUB): the button as xterm
   reports it and vttest reads it ('l', 'm' or 'r' with bit 7), then the place in units. */
static bool gin_pick(Window *w, const SDL_Event *event)
{
    const Layout l = layout_of(w);
    const uint8_t button = (event->button.button == SDL_BUTTON_MIDDLE)  ? (uint8_t)'m'
                           : (event->button.button == SDL_BUTTON_RIGHT) ? (uint8_t)'r'
                                                                         : (uint8_t)'l';
    int x = 0;
    int y = 0;

    if (!rt_term_gin_waiting(w->app.session.term) ||
        !rt_tek4014_unit_at((RtRect){l.border, l.border, l.screen_w, l.screen_h},
                            event->button.x, event->button.y, &x, &y))
    {
        return false;
    }
    return rt_term_gin(w->app.session.term, (uint8_t)(button | 0x80u), x, y);
}

static void handle(Window *w, const SDL_Event *event)
{
    switch (event->type)
    {
    case SDL_QUIT:
        app_ask_quit(&w->app);
        break;
    case SDL_KEYDOWN:
        if (w->tek_kept)
        {
            w->tek_kept = false; /* the kept 4014 picture goes (a typed character still goes on) */
            break;
        }
        key_down(w, &event->key);
        break;
    case SDL_KEYUP:
        unlight_keys(w, &event->key);
        break;
    case SDL_TEXTINPUT:
    {
        char name[40];

        w->app.session.typed_count = 0u;
        text_input(w, event->text.text);
        (void)snprintf(name, sizeof name, "text \"%.16s\"", event->text.text);
        note_key(w, name, 0u, 0);
        break;
    }
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        if ((event->type == SDL_MOUSEBUTTONDOWN) && w->tek_kept)
        {
            w->tek_kept = false; /* the kept 4014 picture goes; the text screen is back */
            break;
        }
        if ((event->type == SDL_MOUSEBUTTONDOWN) && gin_pick(w, event))
        {
            break; /* the 4014 took the click as its graphic input pick */
        }
        if (event->type == SDL_MOUSEBUTTONDOWN)
        {
            int dot_x = 0;
            int dot_y = 0;
            const bool on_board = board_dot_at(w, event->button.x, event->button.y, &dot_x, &dot_y);

            if (on_board && w->app.pen.on)
            {
                const Uint8 sdl = event->button.button;

                pen_test_click(&w->app.pen, dot_x, dot_y,
                               (sdl == SDL_BUTTON_LEFT)     ? PEN_TEST_LEFT
                               : (sdl == SDL_BUTTON_MIDDLE) ? PEN_TEST_MIDDLE
                               : (sdl == SDL_BUTTON_RIGHT)  ? PEN_TEST_RIGHT
                                                            : 0); /* the status line of the test */
            }
            /* any button is the light pen hit, as RetroTerm does on the TDV 2200
               (TerminalCanvas.axaml.cs 2173-2197) */
            if (on_board && rt_term_light_pen(w->app.session.term, dot_x, dot_y))
            {
                break;
            }
            /* NOTIS-DRAW: "press the button of the mouse" is the SPACE key on a graphic terminal
               (handbook ND-63.045.1 page 17), so the left button places the cross-hair and picks
               with SPACE. What ND's own Mouse Option sends is not known, nor what its right button
               ("snap to the grid") is here: the others do nothing. */
            if (on_board && (event->button.button == SDL_BUTTON_LEFT) &&
                rt_term_crosshair_to(w->app.session.term, dot_x, dot_y))
            {
                (void)rt_term_crosshair_key(w->app.session.term, (uint8_t)' ', false);
                break;
            }
        }
        if (event->button.button == SDL_BUTTON_LEFT)
        {
            mouse(w, event->button.x, event->button.y, event->type == SDL_MOUSEBUTTONDOWN, false);
        }
        break;
    case SDL_MOUSEMOTION:
        if (rt_term_crosshair(w->app.session.term) && !w->app.menu.open)
        {
            int cross_x = 0;
            int cross_y = 0;

            if (board_dot_at(w, event->motion.x, event->motion.y, &cross_x, &cross_y))
            {
                (void)rt_term_crosshair_to(w->app.session.term, cross_x, cross_y);
            }
            break; /* the mouse is the cross-hair */
        }
        if (w->app.pen.on)
        {
            int dot_x = 0;
            int dot_y = 0;

            if (board_dot_at(w, event->motion.x, event->motion.y, &dot_x, &dot_y))
            {
                pen_test_pointer(&w->app.pen, dot_x, dot_y); /* the status line of the test */
            }
        }
        if ((event->motion.state & SDL_BUTTON_LMASK) != 0)
        {
            mouse(w, event->motion.x, event->motion.y, true, true);
        }
        break;
    default:
        break;
    }
}

static void paint_bar(Window *w, uint32_t now_ms)
{
    text_layer_paint_bar(&w->bar.text, &w->app, w->view.screen.lamps, now_ms);
}

static void paint_menu(Window *w)
{
    text_layer_paint_menu(&w->overlay.text, &w->app);
}

/* Bring the pixels up to date. Returns false on a failure of SDL. */
/* The width in pixels of the window that the screen gets: SDL scales the picture by the
 * smaller of the two ratios of window to picture (SDL_RenderSetLogicalSize). 0 when not known. */
static int pixels_wide(const Window *w)
{
    const Layout l = layout_of(w);
    int out_w = 0;
    int out_h = 0;

    if ((SDL_GetRendererOutputSize(w->renderer, &out_w, &out_h) != 0) || (l.width <= 0) ||
        (l.height <= 0))
    {
        return 0;
    }
    const int all = ((out_w * l.height) <= (out_h * l.width)) ? out_w
                                                                : ((out_h * l.width) / l.height);

    return (all * l.screen_w) / l.width; /* the part the screen gets, without the border */
}

/* The surface and texture of the screen for a scale: room for 132 columns of a VT100 (8 x 20
 * cells) and 25 rows of a TDV (8 x 14), k times larger. False without memory or texture. */
static bool size_screen(Window *w, int k)
{
    if (w->texture != NULL)
    {
        SDL_DestroyTexture(w->texture);
        w->texture = NULL;
    }
    w->texture = screen_view_resize(&w->view, k) ? make_texture(w->renderer, &w->view.surface)
                                                 : NULL;
    if (w->texture != NULL)
    {
        /* Larger than the window by part of a pixel at most: mixed, not dropped. */
        (void)SDL_SetTextureScaleMode(w->texture, SDL_ScaleModeLinear);
    }
    return w->texture != NULL;
}

/* The screen font of the settings (rom, truetype or a file) and the scale it is drawn at: the
 * whole number of pixels, rounded up, that a dot is high in the window. SDL then makes the
 * picture a little smaller, never larger, so the dots of the ROM font stay even and TrueType
 * letters sharp. False when the surface can not be made. */
static bool use_screen_font(Window *w)
{
    const char *font = w->app.session.settings.font;

    if (strcmp(w->font, font) != 0)
    {
        w->screen_ttf = (screen_font_choose(font) == 1); /* a bad file: the ROM font */
        (void)snprintf(w->font, sizeof w->font, "%s", font);
        memset(&w->view.painter, 0, sizeof w->view.painter);
    }
    const Layout l = layout_of(w);
    const int wide = pixels_wide(w);
    const int high = (l.screen_w > 0) ? ((wide * l.screen_h) / l.screen_w) : 0;
    /* 95 hundredths, not 99: a window a few pixels over a whole scale keeps that scale */
    int k = (l.dots_h > 0) ? ((((high * 100) / l.dots_h) + 95) / 100) : 1;

    k = (k < 1) ? 1 : ((k > 4) ? 4 : k); /* 4: a 132 column screen on a window of 4224 pixels */
    return (k == w->view.k) || size_screen(w, k);
}

/* The question box of ask_user: the text wrapped in the box, then the answer (stars for a
 * password) and the keys that end it. Drawn as inverse rows, as the menu box, in the overlay. */
static void paint_question(Window *w, const char *text, const char *answer, bool hidden)
{
    const int width = w->overlay.text.screen.cols - 8; /* 4 columns of margin each side */
    char bytes[2048];
    size_t used = 0u;
    int row = 8;
    const char *at = text;

    while ((at != NULL) && (*at != '\0') && (row < 16))
    {
        int take = (int)strlen(at);

        if (take > (width - 2))
        {
            take = width - 2;
            while ((take > 0) && (at[take] != ' '))
            {
                take--; /* break at a blank */
            }
            take = (take > 0) ? take : (width - 2);
        }
        const int n = snprintf(bytes + used, sizeof bytes - used, "\x1b[%d;5H\x1b[7m %-*.*s ",
                               row++, width - 2, take, at);

        used += ((n > 0) && ((size_t)n < (sizeof bytes - used))) ? (size_t)n : 0u;
        at += take;
        at += (*at == ' ') ? 1 : 0;
    }
    char shown[128];
    size_t length = strlen(answer);

    length = (length < (sizeof shown - 1u)) ? length : (sizeof shown - 1u);
    for (size_t i = 0u; i < length; i++)
    {
        shown[i] = hidden ? '*' : answer[i];
    }
    shown[length] = '\0';
    const int n =
        snprintf(bytes + used, sizeof bytes - used,
                 "\x1b[%d;5H\x1b[7m %-*s \x1b[%d;5H\x1b[7m %-*.*s \x1b[%d;5H\x1b[7m %-*s ", row,
                 width - 2, "", row + 1, width - 2, width - 2, shown, row + 2, width - 2,
                 hidden ? "Return: send   Esc: none" : "Type yes and Return; Esc: no");

    used += ((n > 0) && ((size_t)n < (sizeof bytes - used))) ? (size_t)n : 0u;
    text_layer_paint(&w->overlay.text, bytes, used);
    text_layer_clear_around_box(&w->overlay.text);
}

static bool update(Window *w, uint32_t now_ms);
static bool open_window(Window *w);
static bool present(Window *w);

/* The ask of rt_conn.h: SSH asks about an unknown host key, or for a password, while it
 * connects, and waits for the answer. A box over the screen with its own small event loop:
 * typed text goes into the answer, Backspace takes the last character (all bytes of it), Return
 * ends, Esc or closing the window gives no answer. An address on the command line connects
 * inside app_start, before the window is open: the window is opened here then. */
static int ask_user(void *ctx, RtConnAsk kind, const char *text, char *answer, size_t cap)
{
    Window *w = ctx;
    const bool hidden = (kind == RT_CONN_ASK_PASSWORD);
    size_t used = 0u;
    int result = -2; /* not answered yet */

    if ((answer == NULL) || (cap == 0u) || (text == NULL) ||
        ((w->renderer == NULL) && !open_window(w)))
    {
        return -1;
    }
    answer[0] = '\0';
    w->asking = true;
    while (result == -2)
    {
        SDL_Event e;

        if (s_end != 0)
        {
            result = -1; /* run ends the program */
            break;
        }
        paint_question(w, text, answer, hidden);
        if (!update(w, SDL_GetTicks()) ||
            !send_dots(w->overlay.texture, &w->overlay.text.surface,
                       w->overlay.text.surface.height) ||
            !present(w))
        {
            result = -1;
            break;
        }
        SDL_RenderPresent(w->renderer);
        while ((result == -2) && (SDL_WaitEventTimeout(&e, WAIT_MS) != 0))
        {
            if (e.type == SDL_QUIT)
            {
                result = -1;
            }
            else if ((e.type == SDL_TEXTINPUT) && ((used + strlen(e.text.text)) < cap))
            {
                memcpy(answer + used, e.text.text, strlen(e.text.text) + 1u);
                used += strlen(e.text.text);
            }
            else if (e.type == SDL_KEYDOWN)
            {
                const SDL_Keycode key = e.key.keysym.sym;

                if ((key == SDLK_RETURN) || (key == SDLK_KP_ENTER))
                {
                    result = 0;
                }
                else if (key == SDLK_ESCAPE)
                {
                    result = -1;
                }
                else if ((key == SDLK_BACKSPACE) && (used > 0u))
                {
                    do
                    {
                        used--; /* a UTF-8 character: back to its first byte */
                    } while ((used > 0u) && ((((uint8_t)answer[used]) & 0xC0u) == 0x80u));
                    answer[used] = '\0';
                }
                else
                {
                    /* other keys are not taken */
                }
            }
            else
            {
                /* other events wait until the answer is given */
            }
        }
    }
    w->asking = false;
    if (result != 0)
    {
        answer[0] = '\0';
    }
    return result;
}

/* The board's picture into its texture when its dots have changed; true unless SDL fails. */
/* The pointer: a crosshair while the light pen waits, the normal arrow otherwise. */
static void show_pen(Window *w)
{
    const bool waiting = rt_term_light_pen_waiting(w->app.session.term) ||
                         rt_term_gin_waiting(w->app.session.term);

    if (waiting == w->pen_shown)
    {
        return;
    }
    if (waiting && (w->pen_cursor == NULL))
    {
        w->pen_cursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_CROSSHAIR);
    }
    SDL_SetCursor((waiting && (w->pen_cursor != NULL)) ? w->pen_cursor : SDL_GetDefaultCursor());
    w->pen_shown = waiting;
}

static bool paint_tek4014(Window *w);

static bool paint_graphics(Window *w)
{
    const RtTd720 *const board = rt_term_graphics(w->app.session.term);

    const bool tek_on = rt_term_tek4014(w->app.session.term) != NULL;

    if (w->tek_was_on && !tek_on)
    {
        /* ESC ETX: keep showing it until a key or click, unless the settings say "tekshow =
           live" (a program such as NOTIS-BG waits for its own key and switches off itself) */
        w->tek_kept = !w->app.session.settings.tek_live;
    }
    w->tek_was_on = tek_on;
    if (tek_on || w->tek_kept)
    {
        return paint_tek4014(w);
    }

    if ((board == NULL) || (memcmp(board->dots, w->graphics_drawn, sizeof w->graphics_drawn) == 0))
    {
        return true;
    }
    if (w->graphics_texture == NULL)
    {
        w->graphics_surface = text_layer_make_surface(RT_TD720_WIDTH, RT_TD720_HEIGHT);
        if (w->graphics_surface.pixels == NULL)
        {
            return true; /* no memory: the text screen still works */
        }
        w->graphics_texture = make_dots_texture(w->renderer, &w->graphics_surface);
        if ((w->graphics_texture == NULL) ||
            (SDL_SetTextureBlendMode(w->graphics_texture, SDL_BLENDMODE_BLEND) != 0))
        {
            return false;
        }
    }
    memcpy(w->graphics_drawn, board->dots, sizeof w->graphics_drawn);
    w->graphics_any = false;
    for (size_t i = 0u; (i < sizeof w->graphics_drawn) && !w->graphics_any; i++)
    {
        w->graphics_any = ((const uint8_t *)w->graphics_drawn)[i] != 0u;
    }
    rt_td720_paint(board, &w->graphics_surface, (RtRect){0, 0, RT_TD720_WIDTH, RT_TD720_HEIGHT},
                   0xFF000000u | w->view.look.foreground, 0x00000000u);
    return send_dots(w->graphics_texture, &w->graphics_surface, w->graphics_surface.height);
}

/* The VT100's Tektronix 4014 picture, over the whole screen and opaque: xterm shows its
   Tektronix window in place of the text one (RetroTerm will pop it out). Painted every frame
   while the mode is on; 1024 x 780 into its own texture. */
static bool paint_tek4014(Window *w)
{
    const RtTek4014 *const p = rt_term_tek4014_picture(w->app.session.term);

    if (p == NULL)
    {
        return true;
    }
    /* painted at the pixels the window shows it at, so SDL does not shrink it (thin lines
       would fade or drop) */
    const int wide = pixels_wide(w);
    const int width = (wide > 0) ? wide : RT_TEK4014_WIDTH;
    const int height = (width * RT_TEK4014_HEIGHT) / RT_TEK4014_WIDTH;

    if ((w->tek_texture != NULL) && (w->tek_surface.width != width))
    {
        SDL_DestroyTexture(w->tek_texture);
        w->tek_texture = NULL;
        free(w->tek_surface.pixels);
        w->tek_surface.pixels = NULL;
    }
    if (w->tek_texture == NULL)
    {
        w->tek_surface = text_layer_make_surface(width, height);
        if (w->tek_surface.pixels == NULL)
        {
            return true;
        }
        w->tek_texture = make_texture(w->renderer, &w->tek_surface);
        if (w->tek_texture == NULL)
        {
            return false;
        }
    }
    rt_tek4014_paint(p, &w->tek_surface, (RtRect){0, 0, width, height},
                     0xFF000000u | w->view.look.foreground, 0xFF000000u | w->view.look.background);
    return SDL_UpdateTexture(w->tek_texture, NULL, w->tek_surface.pixels,
                             (int)w->tek_surface.stride) == 0;
}

static bool update(Window *w, uint32_t now_ms)
{
    App *app = &w->app;
    const RtCellFont cell_font = {screen_font_draw, NULL};
    bool ok = use_screen_font(w);

    if (app->toggle_keyboard) /* Show or Hide keyboard in the menu */
    {
        app->toggle_keyboard = false;
        toggle_keyboard(w);
    }
    if (screen_view_is_new(&w->view, app))
    {
        w->selection.on = false; /* the text it marked is gone */
    }
    if (ok && (screen_view_paint(&w->view, app, &w->selection,
                                 w->screen_ttf ? &cell_font : NULL, now_ms) > 0))
    {
        ok = SDL_UpdateTexture(w->texture, NULL, w->view.surface.pixels,
                               (int)w->view.surface.stride) == 0;
    }
    ok = ok && paint_graphics(w);
    show_pen(w);
    paint_bar(w, now_ms);
    ok = ok && send_dots(w->bar.texture, &w->bar.text.surface,
                         (w->bar.text.surface.height / w->bar.text.screen.rows) * BAR_ROWS);
    if (app->menu.open)
    {
        paint_menu(w);
        ok = ok && send_dots(w->overlay.texture, &w->overlay.text.surface,
                             w->overlay.text.surface.height);
    }
    /* The keys show the labels of the language and the lamps of the terminal: a change of
       either, or a blinking lamp, draws the keyboard again. */
    bool blink = false;

    for (int i = 0; i < RT_LAMPS; i++)
    {
        blink = blink || (w->view.screen.lamps[i] == RT_LAMP_BLINK);
    }
    w->keyboard_dirty = w->keyboard_dirty || blink ||
                        (w->keyboard.language != app->session.settings.language) ||
                        (memcmp(w->keyboard_lamps, w->view.screen.lamps, sizeof w->keyboard_lamps) != 0);
    /* No key-up for LIT_MS after the last key went down (Alt+Tab took it): all lit keys back. */
    if ((w->lit_until != 0u) && ((int32_t)(SDL_GetTicks() - w->lit_until) >= 0))
    {
        w->lit_until = 0u;
        w->lit_count = 0;
        rt_vkeyboard_light_none(&w->keyboard);
        w->keyboard_dirty = true;
    }
    if (w->keyboard_shown && (pixels_wide(w) > 0))
    {
        size_keyboard(w, pixels_wide(w));
    }
    if (w->keyboard_shown && w->keyboard_dirty)
    {
        w->keyboard.language = app->session.settings.language;
        memcpy(w->keyboard_lamps, w->view.screen.lamps, sizeof w->keyboard_lamps);
        const RtVkFont font = {w->ttf ? key_font_draw : NULL, NULL};

        ok = ok && (w->keyboard_texture != NULL) &&
             (rt_vk_render_font(&w->keyboard, w->view.screen.lamps, w->keyboard_percent, now_ms,
                                &w->keyboard_surface, &font) >= 0) &&
             (SDL_UpdateTexture(w->keyboard_texture, NULL, w->keyboard_surface.pixels,
                                (int)w->keyboard_surface.stride) == 0);
        w->keyboard_dirty = false;
    }
    app->menu_changed = false;
    return ok;
}

/* Put the parts in the window. Returns false on a failure of SDL. */
static bool present(Window *w)
{
    const Layout l = layout_of(w);
    const SDL_Rect screen_part = {0, 0, l.screen_w * w->view.k, l.dots_h * w->view.k};
    const int b = l.border;
    const SDL_Rect screen_at = {b, b, l.screen_w, l.screen_h};
    const int bar_w =
        (l.screen_w < w->bar.text.surface.width) ? l.screen_w : w->bar.text.surface.width;
    const int bar_dots_h = (w->bar.text.surface.height / w->bar.text.screen.rows) * BAR_ROWS;
    const SDL_Rect bar_part = {0, 0, bar_w * DOTS_K, bar_dots_h * DOTS_K};
    const int menu_h = TALL(w->overlay.text.surface.height); /* drawn in the TDV font, as the bar */
    const SDL_Rect overlay_at = {b + ((l.screen_w - w->overlay.text.surface.width) / 2),
                                 b + ((l.screen_h - menu_h) / 2), w->overlay.text.surface.width,
                                 menu_h};
    const SDL_Rect bar_at = {b, b + l.screen_h, bar_w, l.bar_h};
    const SDL_Rect keys_at = {b, b + l.screen_h + l.bar_h, l.screen_w, l.keys_h};
    const uint32_t ground = w->view.look.background; /* the border is part of the page */

    if ((l.width != w->width) || (l.height != w->height))
    {
        /* The picture keeps its shape in a window of any size, whatever size it is. */
        if (SDL_RenderSetLogicalSize(w->renderer, l.width, l.height) != 0)
        {
            return false;
        }
        if (!w->fullscreen)
        {
            /* the window takes the picture's shape, keeping its height, so no black bars are
               left beside it (Ronny, 10 December 2026: a VT100 in the TDV-shaped window) */
            int win_w = 0;
            int win_h = 0;

            SDL_GetWindowSize(w->window, &win_w, &win_h);
            if ((win_h > 0) && (l.height > 0))
            {
                SDL_SetWindowSize(w->window, (win_h * l.width) / l.height, win_h);
            }
        }
        w->width = l.width;
        w->height = l.height;
    }
    return (SDL_SetRenderDrawColor(w->renderer, (uint8_t)(ground >> 16u), (uint8_t)(ground >> 8u),
                                   (uint8_t)ground, 0xFFu) == 0) &&
           (SDL_RenderClear(w->renderer) == 0) &&
           (SDL_RenderCopy(w->renderer, w->texture, &screen_part, &screen_at) == 0) &&
           (!w->graphics_any || (w->graphics_texture == NULL) ||
            (SDL_RenderCopy(w->renderer, w->graphics_texture, NULL, &screen_at) == 0)) &&
           (!(w->tek_was_on || w->tek_kept) || (w->tek_texture == NULL) ||
            (SDL_RenderCopy(w->renderer, w->tek_texture, NULL, &screen_at) == 0)) &&
           (!(w->app.menu.open || w->asking) ||
            (SDL_RenderCopy(w->renderer, w->overlay.texture, NULL, &overlay_at) == 0)) &&
           ((l.bar_h == 0) ||
            (SDL_RenderCopy(w->renderer, w->bar.texture, &bar_part, &bar_at) == 0)) &&
           ((l.keys_h == 0) ||
            (SDL_RenderCopy(w->renderer, w->keyboard_texture, NULL, &keys_at) == 0));
}

/* MCP terminal_screenshot: the frame as the window shows it, read back from the renderer at
   the window's pixels (SDL_RenderReadPixels), as a PNG. */
static bool screenshot(void *ctx, const char *path, char *error, size_t cap)
{
    Window *const w = ctx;
    int width = 0;
    int height = 0;

    if (!present(w) || (SDL_GetRendererOutputSize(w->renderer, &width, &height) != 0) ||
        (width <= 0) || (height <= 0))
    {
        (void)snprintf(error, cap, "the window could not be drawn: %s", SDL_GetError());
        return false;
    }
    uint32_t *const pixels = malloc((size_t)width * (size_t)height * 4u);
    bool ok = pixels != NULL;

    /* the whole window: with a logical size SDL reads from the corner of the picture, and the
       black bars beside it would shift every place terminal_mouse is told */
    ok = ok && (SDL_RenderSetLogicalSize(w->renderer, 0, 0) == 0) &&
         (SDL_RenderReadPixels(w->renderer, NULL, SDL_PIXELFORMAT_ARGB8888, pixels, width * 4) ==
          0);
    ok = (SDL_RenderSetLogicalSize(w->renderer, w->width, w->height) == 0) && ok;
    ok = ok && png_write_argb(path, pixels, width, height, (size_t)width * 4u);
    free(pixels);
    if (!ok)
    {
        (void)snprintf(error, cap, "the picture could not be read or written to %s", path);
    }
    return ok;
}

/* MCP terminal_pckey: the key goes through the same handler as an SDL key event (handle), key
   down then key up; a key that types a character without Ctrl or Alt also gets its text event,
   as SDL would send it. out gets the key log line of the key down, or of its text. */
static bool pc_key(void *ctx, const char *key, const char *mods, char *out, size_t cap)
{
    Window *const w = ctx;
    const SDL_Scancode code = SDL_GetScancodeFromName(key);
    SDL_Event e;
    unsigned mod = 0u;

    if (code == SDL_SCANCODE_UNKNOWN)
    {
        (void)snprintf(out, cap, "no such SDL key name: %s", key);
        return false;
    }
    mod |= (strstr(mods, "shift") != NULL) ? (unsigned)KMOD_LSHIFT : 0u;
    mod |= (strstr(mods, "ctrl") != NULL) ? (unsigned)KMOD_LCTRL : 0u;
    mod |= (strstr(mods, "alt") != NULL) ? (unsigned)KMOD_LALT : 0u;
    memset(&e, 0, sizeof e);
    e.type = SDL_KEYDOWN;
    e.key.state = SDL_PRESSED;
    e.key.keysym.scancode = code;
    e.key.keysym.sym = SDL_GetKeyFromScancode(code);
    e.key.keysym.mod = (Uint16)mod;
    handle(w, &e);
    (void)snprintf(out, cap, "%s", w->key_line);
    char down[sizeof w->key_line];

    (void)snprintf(down, sizeof down, "%s", w->key_line);
    const SDL_Keycode sym = e.key.keysym.sym;

    if (((mod & (unsigned)(KMOD_CTRL | KMOD_ALT)) == 0u) && (sym >= 0x20) && (sym < 0x7F) &&
        !w->swallow_text)
    {
        SDL_Event t;
        const bool shift = (mod & (unsigned)KMOD_SHIFT) != 0u;

        memset(&t, 0, sizeof t);
        t.type = SDL_TEXTINPUT;
        t.text.text[0] = (char)((shift && (sym >= 'a') && (sym <= 'z')) ? (sym - 32) : sym);
        handle(w, &t);
        (void)snprintf(out, cap, "%s; %s", down, w->key_line);
    }
    e.type = SDL_KEYUP;
    e.key.state = SDL_RELEASED;
    handle(w, &e);
    return true;
}

/* MCP terminal_mouse: a move, then a press and a release, through the handler of SDL's events. */
static void pc_mouse(void *ctx, int x, int y, int button)
{
    static const Uint8 k_sdl[4] = {0u, SDL_BUTTON_LEFT, SDL_BUTTON_MIDDLE, SDL_BUTTON_RIGHT};
    Window *const w = ctx;
    float at_x = 0.0f;
    float at_y = 0.0f;
    SDL_Event e;

    /* SDL gives real events in the renderer's logical size; the caller has window pixels */
    SDL_RenderWindowToLogical(w->renderer, x, y, &at_x, &at_y);
    memset(&e, 0, sizeof e);
    e.type = SDL_MOUSEMOTION;
    e.motion.x = (Sint32)at_x;
    e.motion.y = (Sint32)at_y;
    handle(w, &e);
    for (int i = 0; (i < 2) && (button > 0) && (button < 4); i++)
    {
        memset(&e, 0, sizeof e);
        e.type = (i == 0) ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
        e.button.button = k_sdl[button];
        e.button.x = (Sint32)at_x;
        e.button.y = (Sint32)at_y;
        handle(w, &e);
    }
}

static bool run(Window *w)
{
    bool ok = true;
    char title[RT_CONN_TEXT_MAX + 16u];
    RtConnStatus status;

    while (ok && !w->app.quit && (s_end == 0))
    {
        SDL_Event event;
        bool got = SDL_WaitEventTimeout(&event, WAIT_MS) != 0;

        while (got)
        {
            handle(w, &event);
            got = SDL_PollEvent(&event) != 0;
        }
        app_tick(&w->app, SDL_GetTicks64());
        session_status(&w->app.session, &status);
        (void)snprintf(title, sizeof title, "%s - %s", PROGRAM, status.text);
        SDL_SetWindowTitle(w->window, title);
        ok = update(w, SDL_GetTicks()) && present(w);
        SDL_RenderPresent(w->renderer);
    }
    return ok;
}

int main(int argc, char **argv)
{
    static Window w;
    AppOptions options;
    char error[APP_PATH_MAX + 64u];

    if (options_parse(argc, argv, &options, error, sizeof error) != 0)
    {
        (void)fprintf(stderr, "%s: %s\nusage: %s %s\n", PROGRAM, error, PROGRAM, options_usage());
        return 2;
    }
    if (options.help || options.version)
    {
        (void)printf(options.help ? "usage: %s %s\n" : "%s %s\n", PROGRAM,
                     options.help ? options_usage()
                                  : APP_VERSION " (" APP_COMMIT ", " APP_BUILD_DATE ")");
        return 0;
    }
    w.app.text_from_window = true;     /* SDL gives the typed text, in the layout of the PC */
    app_set_ask(&w.app, ask_user, &w); /* before app_start: it may connect */
    w.app.screenshot = screenshot; /* MCP terminal_screenshot */
    w.app.screenshot_ctx = &w;
    w.app.pc_key = pc_key; /* MCP terminal_pckey */
    w.app.pc_mouse = pc_mouse; /* MCP terminal_mouse */
    if (options.keylog != NULL)
    {
        w.keylog = fopen(options.keylog, "w");
        if (w.keylog == NULL)
        {
            (void)fprintf(stderr, "%s: --keylog: %s can not be written\n", PROGRAM, options.keylog);
            return 1;
        }
    }
    /* The window first, then the connection: opening it takes long under WSLg, and a host
       that asks at once (vttest sends ESC [ 0 c first) gets the answer only when bytes are
       read; late, its terminal echoes it as ^[[?1;2c (Ronny, 10 December 2026). */
    if ((options.shot == NULL) && !options.help && !options.version && !open_window(&w))
    {
        (void)fprintf(stderr, "%s: SDL failed: %s\n", PROGRAM, SDL_GetError());
        return 1;
    }
    if (app_start(&w.app, PROGRAM, &options, error, sizeof error) != 0)
    {
        (void)fprintf(stderr, "%s: %s\n", PROGRAM, error);
        return 1;
    }
    if (w.renderer != NULL)
    {
        /* the window was made before the settings were read: their model and colours now */
        w.app.model_changed = true;
        screen_view_look(&w.view, &w.app);
    }
    w.app.menu.has_colours = true; /* the menu shows its Colours page: this window draws them */
    if (error[0] != '\0')
    {
        (void)fprintf(stderr, "%s: %s; the line is left out\n", PROGRAM, error);
    }
    if (options.shot != NULL)
    {
        const bool shot = shoot(&w, options.shot);

        if (!shot)
        {
            (void)fprintf(stderr, "%s: --shot: %s can not be written\n", PROGRAM, options.shot);
        }
        app_stop(&w.app);
        return shot ? 0 : 1;
    }
    /* ask_user may have opened the window already, while app_start connected */
    const bool ok = ((w.renderer != NULL) || open_window(&w)) && run(&w);

    if (!ok)
    {
        (void)fprintf(stderr, "%s: SDL failed: %s\n", PROGRAM, SDL_GetError());
    }
    close_window(&w);
    if (w.keylog != NULL)
    {
        (void)fclose(w.keylog); /* written line by line already */
    }
    app_stop(&w.app);
    return ok ? 0 : 1;
}

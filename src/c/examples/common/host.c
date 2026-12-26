/*
 * host.c - what a window around a terminal does, without the window; for the examples.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Of the things a TDV does itself (RtKeyLocal) SHIFT, CTRL, CAPS, LOCK and CLEAR are carried out;
 * LOCAL, the printer, the menu and BREAK are not.
 */
#include "host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PIXEL_BYTES 4u
#define BLINK_MS    500u

static void send_bytes(Host *host, const uint8_t *data, size_t length)
{
    if ((length > 0) && (pty_write(&host->pty, data, length) != 0))
    {
        host->ended = true;
    }
}

static void on_send(void *ctx, const uint8_t *data, size_t length)
{
    send_bytes(ctx, data, length);
}

static RtSurface make_surface(int width, int height)
{
    RtSurface s = {NULL, width, height, (size_t)width * PIXEL_BYTES, RT_PIXEL_ARGB32};

    s.pixels = calloc((size_t)width * (size_t)height, PIXEL_BYTES);
    return s;
}

int host_open(Host *host, RtModel model, const char *command)
{
    const RtCallbacks callbacks = {.ctx = host, .send = on_send};
    const bool is_vt = (model == RT_MODEL_VT100);
    int width = 0;
    int height = 0;

    memset(host, 0, sizeof *host);
    host->pty.fd = -1;
    host->model = model;
    host->look = rt_render_look(model);
    host->keyboard.language = RT_LANG_USASCII;
    host->keyboard_dirty = true;
    host->term = rt_term_create(model, NULL, &callbacks);
    if (host->term == NULL)
    {
        return -1;
    }
    (void)rt_term_copy(host->term, &host->screen); /* a new terminal is always a change */
    rt_render_size(&host->screen, &host->look, &width, &height);
    /* Room for 132 columns on a VT100. */
    host->screen_surface =
        make_surface(is_vt ? RT_MAX_COLS * 8 * host->look.scale_x : width, height);
    if (!is_vt)
    {
        rt_vk_render_size(HOST_KEYBOARD_PERCENT, &width, &height);
        host->keyboard_surface = make_surface(width, height);
    }
    if ((host->screen_surface.pixels == NULL) ||
        (!is_vt && (host->keyboard_surface.pixels == NULL)))
    {
        return -1;
    }
    if (pty_open(&host->pty, command, is_vt ? "vt100" : "dumb", rt_term_rows(host->term),
                 rt_term_cols(host->term)) != 0)
    {
        host->pty.fd = -1;
        return -1;
    }
    return 0;
}

void host_close(Host *host)
{
    if (host->pty.fd >= 0)
    {
        pty_close(&host->pty);
    }
    rt_term_destroy(host->term);
    free(host->screen_surface.pixels);
    free(host->keyboard_surface.pixels);
}

void host_read(Host *host)
{
    uint8_t buffer[4096];

    /* Not more than a screen or so at a time, so that the window answers. */
    for (int i = 0; i < 16; i++)
    {
        const int got = pty_read(&host->pty, buffer, sizeof buffer);

        if (got <= 0)
        {
            host->ended = host->ended || (got < 0);
            return;
        }
        rt_term_feed(host->term, buffer, (size_t)got);
    }
}

void host_draw(Host *host, uint32_t now_ms, bool *screen, bool *keys)
{
    const bool blink_on = ((now_ms / BLINK_MS) & 1u) == 0u;
    const bool blinked = host->keyboard_blinks && (blink_on != host->blink_on);
    RtLampState lamps[RT_LAMPS];

    memcpy(lamps, host->screen.lamps, sizeof lamps);
    (void)rt_term_copy(host->term, &host->screen); /* rt_render_paint sees what changed */
    const RtPaint job = {.selection = &host->selection, .now_ms = now_ms};

    *screen = rt_render_paint(&host->painter, &host->screen, &host->look, &host->screen_surface,
                              &job) > 0;
    *keys = false;
    if ((host->keyboard_surface.pixels != NULL) &&
        (host->keyboard_dirty || blinked || (memcmp(lamps, host->screen.lamps, sizeof lamps) != 0)))
    {
        *keys = rt_vk_render(&host->keyboard, host->screen.lamps, HOST_KEYBOARD_PERCENT, now_ms,
                             &host->keyboard_surface) >= 0;
        host->keyboard_dirty = false;
        host->blink_on = blink_on;
        host->keyboard_blinks = false;
        for (int i = 0; i < RT_LAMPS; i++)
        {
            host->keyboard_blinks =
                host->keyboard_blinks || (host->screen.lamps[i] == RT_LAMP_BLINK);
        }
    }
}

/* Carry out the answer to a key. */
static void carry_out(Host *host, const RtKeyPress *press, const uint8_t *bytes)
{
    size_t length = 0;

    if (press->bytes > 0)
    {
        send_bytes(host, bytes, (size_t)press->bytes);
    }
    else if (press->push > 0)
    {
        const uint8_t *text = rt_term_push_key(host->term, press->push, &length);

        if (text != NULL)
        {
            send_bytes(host, text, length);
        }
    }
    else if ((press->bytes == RT_KEYS_E_LOCAL) && (press->local == RT_LOCAL_CLEAR))
    {
        rt_term_clear_key(host->term);
    }
}

void host_key(Host *host, int key, unsigned mods)
{
    RtState state;
    uint8_t bytes[RT_KEYS_MAX];
    RtKeyPress press = {.bytes = RT_KEYS_E_TEXT};

    host->swallow_text = false;
    if (key == 0)
    {
        return;
    }
    rt_term_state(host->term, &state);
    const RtKeyModes modes = rt_keys_modes(&state, host->keyboard.language);

    if (host->model == RT_MODEL_VT100)
    {
        press.bytes = rt_keys_vt100_host(key, mods, &modes, bytes, sizeof bytes);
    }
    else
    {
        press = rt_keys_tdv_host(key, mods, &modes, bytes, sizeof bytes);
    }
    host->swallow_text = press.bytes != RT_KEYS_E_TEXT;
    carry_out(host, &press, bytes);
}

/* The next character of UTF-8 from the window system, which is valid; 0 at the end. */
static uint32_t next_char(const char **text)
{
    const uint8_t *at = (const uint8_t *)*text;
    const int more = (at[0] < 0xC0u) ? 0 : ((at[0] < 0xE0u) ? 1 : ((at[0] < 0xF0u) ? 2 : 3));
    uint32_t c = (more == 0) ? at[0] : at[0] & (0x3Fu >> (unsigned)more);

    for (int i = 1; (i <= more) && (at[i] != 0u); i++)
    {
        c = (c << 6u) | (at[i] & 0x3Fu);
        (*text)++;
    }
    *text += (c != 0u) ? 1 : 0;
    return c;
}

void host_text(Host *host, const char *text)
{
    uint8_t bytes[RT_KEYS_MAX];

    for (uint32_t c = next_char(&text); (c != 0u) && !host->swallow_text; c = next_char(&text))
    {
        const int length = rt_keys_char(c, 0u, host->keyboard.language,
                                        rt_keys_encoding(host->model), bytes, sizeof bytes);

        if (length > 0)
        {
            send_bytes(host, bytes, (size_t)length);
        }
    }
}

static void press_drawn_key(Host *host, int x, int y)
{
    uint8_t bytes[RT_KEYS_MAX];
    const int index = rt_vk_render_at(HOST_KEYBOARD_PERCENT, x, y);

    if (index >= 0)
    {
        RtState state;

        rt_term_state(host->term, &state); /* the key gives the codes of the terminal's mode */
        host->keyboard.extended = rt_keys_modes(&state, host->keyboard.language).extended;
        const RtKeyPress press =
            rt_vkeyboard_press(&host->keyboard, index, 0u, bytes, sizeof bytes);

        host->keyboard.held = index + 1;
        host->keyboard_dirty = true;
        carry_out(host, &press, bytes);
    }
}

void host_mouse(Host *host, int x, int y, bool down, bool move)
{
    int row = 0;
    int col = 0;

    if (!down)
    {
        host->keyboard_dirty = host->keyboard_dirty || (host->keyboard.held != 0);
        host->keyboard.held = 0;
        host->selecting = false;
        return;
    }
    if (!move && (y >= host->screen_surface.height) && (host->keyboard_surface.pixels != NULL))
    {
        press_drawn_key(host, x, y - host->screen_surface.height);
        return;
    }
    if (!rt_render_cell_at(&host->screen, &host->look, x, y, &row, &col))
    {
        return;
    }
    if (!move)
    {
        host->selection = (RtSelection){.row0 = row, .col0 = col, .row1 = row, .col1 = col};
        host->selecting = true;
    }
    else if (host->selecting)
    {
        host->selection.on = true;
        host->selection.row1 = row;
        host->selection.col1 = col;
    }
}

int host_write_ppm(const char *path, const RtSurface *surface)
{
    FILE *f = fopen(path, "wb");
    bool ok = false;

    if (f == NULL)
    {
        return -1;
    }
    ok = fprintf(f, "P6\n%d %d\n255\n", surface->width, surface->height) > 0;
    for (int y = 0; ok && (y < surface->height); y++)
    {
        const uint8_t *row = (const uint8_t *)surface->pixels + ((size_t)y * surface->stride);

        for (int x = 0; ok && (x < surface->width); x++)
        {
            uint32_t pixel = 0;

            memcpy(&pixel, &row[(size_t)x * PIXEL_BYTES], sizeof pixel);
            const uint8_t rgb[3] = {(uint8_t)(pixel >> 16u), (uint8_t)(pixel >> 8u),
                                    (uint8_t)pixel};

            ok = fwrite(rgb, 1, sizeof rgb, f) == sizeof rgb;
        }
    }
    ok = (fclose(f) == 0) && ok;
    return ok ? 0 : -1;
}

/*
 * text_layer.c - the status bar and the menu box of ndtermx, drawn without SDL: ANSI text
 * written into a VT100 of the library and drawn with the TDV ROM font into an RtSurface. The
 * window code (main.c with SDL, later the RP2350pc build) only shows the surfaces.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "text_layer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PIXEL_BYTES  4u
#define OVERLAY_ROWS 24 /* rows of the VT100 that the menu box is drawn on */
#define BAR_BYTES    1024u
#define LED_ON       0xFF40FF40u /* lamp lit: bright green, 0xAARRGGBB as the surfaces */
#define LED_OFF      0xFF1C3C1Cu /* lamp out: dark green */
#define LED_RING     0xFF101010u /* the ring round a lamp: near black */
#define LED_CELL_W   8           /* width of a cell of the TDV font, in pixels at scale 1 */

/* The menu text; large, so kept out of the stack. */
static char s_bytes[TEXT_LAYER_MENU_BYTES];

RtSurface text_layer_make_surface(int width, int height)
{
    RtSurface s = {NULL, width, height, (size_t)width * PIXEL_BYTES, RT_PIXEL_ARGB32};

    s.pixels = calloc((size_t)width * (size_t)height, PIXEL_BYTES);
    return s;
}

/* Draw the copy of a layer's VT100 with the TDV font: the renderer takes the font of the model
 * in the copy, and the TDV font finds a glyph by the Unicode character of each cell. */
static void use_tdv_font(TextLayer *layer)
{
    layer->screen.model = RT_MODEL_TDV2200;
}

/* The layer's terminal, copy and look, and the size of its picture in pixels. */
static void start_layer(TextLayer *layer, RtTerm *term, int *width, int *height)
{
    layer->term = term;
    layer->look = rt_render_look(RT_MODEL_TDV2200);
    (void)rt_term_copy(layer->term, &layer->screen);
    use_tdv_font(layer);
    rt_render_size(&layer->screen, &layer->look, width, height);
}

/* Bytes of one row of a picture width pixels wide. */
static size_t row_bytes(int width, RtPixelFormat format)
{
    switch (format)
    {
    case RT_PIXEL_MONO1:
        return ((size_t)width + 7u) / 8u;
    case RT_PIXEL_GREY2:
        return ((size_t)width + 3u) / 4u;
    case RT_PIXEL_ARGB32:
        /* fall through */
    case RT_PIXEL_RGBA_BYTES:
        /* fall through */
    default:
        return (size_t)width * PIXEL_BYTES;
    }
}

bool text_layer_init(TextLayer *layer, RtTerm *term)
{
    int width = 0;
    int height = 0;

    if ((layer == NULL) || (term == NULL))
    {
        return false;
    }
    start_layer(layer, term, &width, &height);
    layer->surface = text_layer_make_surface(width, height);
    layer->owns_pixels = true;
    return layer->surface.pixels != NULL;
}

size_t text_layer_bytes(RtTerm *term, RtPixelFormat format)
{
    const RtLook look = rt_render_look(RT_MODEL_TDV2200); /* the look of start_layer */
    int width = 0;
    int height = 0;

    if (term == NULL)
    {
        return 0u;
    }
    /* Drawn in the TDV font (use_tdv_font), so a cell has the TDV 2200's height. */
    rt_render_size_of(rt_term_cols(term), rt_term_rows(term), RT_MODEL_TDV2200, &look, &width,
                      &height);
    return row_bytes(width, format) * (size_t)height;
}

bool text_layer_init_in(TextLayer *layer, RtTerm *term, void *pixels, size_t size,
                        RtPixelFormat format)
{
    int width = 0;
    int height = 0;

    if ((layer == NULL) || (term == NULL) || (pixels == NULL))
    {
        return false;
    }
    start_layer(layer, term, &width, &height);
    if (size < (row_bytes(width, format) * (size_t)height))
    {
        return false;
    }
    memset(pixels, 0, size);
    layer->surface = (RtSurface){pixels, width, height, row_bytes(width, format), format};
    layer->owns_pixels = false;
    return true;
}

void text_layer_free(TextLayer *layer)
{
    if (layer != NULL)
    {
        if (layer->owns_pixels)
        {
            free(layer->surface.pixels);
        }
        layer->surface.pixels = NULL;
        layer->owns_pixels = false;
        layer->term = NULL; /* shared, owned by the window */
    }
}

/* Write ANSI text on a clean layer and draw it all. */
void text_layer_paint(TextLayer *layer, const char *text, size_t length)
{
    static const char k_clear[] = "\x1b[0m\x1b[H\x1b[2J\x1b[?25l";

    rt_term_feed(layer->term, (const uint8_t *)k_clear, sizeof k_clear - 1u);
    rt_term_feed(layer->term, (const uint8_t *)text, length);
    (void)rt_term_copy(layer->term, &layer->screen);
    use_tdv_font(layer);
    memset(&layer->painter, 0, sizeof layer->painter); /* small: drawn whole each time */
    (void)rt_render_paint(&layer->painter, &layer->screen, &layer->look, &layer->surface, NULL);
}

/* Is a cell part of the menu box? The box has a background of its own or is in reverse; the
   rest of the layer has the default background. */
static bool is_box_cell(const RtCell *cell)
{
    return (cell->bg != 0u) || ((cell->attrs & RT_ATTR_REVERSE) != 0u);
}

bool text_layer_box(const TextLayer *layer, int *first_row, int *last_row, int *first_col,
                    int *last_col)
{
    bool found = false;

    if ((layer == NULL) || (first_row == NULL) || (last_row == NULL) || (first_col == NULL) ||
        (last_col == NULL))
    {
        return false;
    }
    for (int row = 0; row < layer->screen.rows; row++)
    {
        for (int col = 0; col < layer->screen.cols; col++)
        {
            if (!is_box_cell(&layer->screen.cells[row][col]))
            {
                continue;
            }
            *first_row = found ? ((row < *first_row) ? row : *first_row) : row;
            *last_row = found ? ((row > *last_row) ? row : *last_row) : row;
            *first_col = found ? ((col < *first_col) ? col : *first_col) : col;
            *last_col = found ? ((col > *last_col) ? col : *last_col) : col;
            found = true;
        }
    }
    return found;
}

/* The menu layer shows only the box: every cell with the default background and no inverse is
   made clear, so that the screen of the terminal shows through it. Only a picture of 4-byte
   pixels has a clear (alpha); a packed picture (the RP2350pc's RT_PIXEL_MONO1) is left as it
   is, and its window copies the box alone (text_layer_box). */
void text_layer_clear_around_box(TextLayer *layer)
{
    if (layer->surface.format != RT_PIXEL_ARGB32)
    {
        return;
    }
    const int cell_w = 8 * layer->look.scale_x;
    const int cell_h = layer->surface.height / layer->screen.rows;

    for (int row = 0; row < layer->screen.rows; row++)
    {
        for (int col = 0; col < layer->screen.cols; col++)
        {
            const RtCell *cell = &layer->screen.cells[row][col];

            if (is_box_cell(cell))
            {
                continue;
            }
            for (int y = row * cell_h; y < ((row + 1) * cell_h); y++)
            {
                uint8_t *line =
                    (uint8_t *)layer->surface.pixels + ((size_t)y * layer->surface.stride);
                uint32_t *pixel =
                    (uint32_t *)(void *)&line[(size_t)col * (size_t)cell_w * PIXEL_BYTES];

                for (int x = 0; x < cell_w; x++)
                {
                    pixel[x] &= 0x00FFFFFFu; /* alpha 0 */
                }
            }
        }
    }
}

/* The button at a column of the second row of the status bar. */
TextLayerButton text_layer_button_at(int col)
{
    static const struct
    {
        const char *label;
        TextLayerButton button;
    } k_buttons[] = {{"[ Menu", TEXT_LAYER_BUTTON_MENU},
                     {"[ Keyboard", TEXT_LAYER_BUTTON_KEYBOARD},
                     {"[ Quit", TEXT_LAYER_BUTTON_QUIT}};

    for (size_t i = 0u; i < (sizeof k_buttons / sizeof k_buttons[0]); i++)
    {
        const char *start = strstr(TEXT_LAYER_BUTTONS, k_buttons[i].label);
        const char *end = (start != NULL) ? strchr(start, ']') : NULL;

        if ((end != NULL) && (col >= (int)(start - TEXT_LAYER_BUTTONS)) &&
            (col <= (int)(end - TEXT_LAYER_BUTTONS)))
        {
            return k_buttons[i].button;
        }
    }
    return TEXT_LAYER_BUTTON_NONE;
}

/* Mix two colours 0xAARRGGBB: part of 16 parts of a, the rest of b. */
static uint32_t mix(uint32_t a, uint32_t b, int part)
{
    uint32_t out = 0xFF000000u;

    for (unsigned shift = 0u; shift < 24u; shift += 8u)
    {
        const int ca = (int)((a >> shift) & 0xFFu);
        const int cb = (int)((b >> shift) & 0xFFu);

        out |= (uint32_t)(((ca * part) + (cb * (16 - part))) / 16) << shift;
    }
    return out;
}

/* A round lamp in one cell of the status line: bright green when on, dark when off, with a
 * dark ring round it and smooth edges (each pixel is cut in 4 x 4 points and mixed with what is
 * under it by how many fall inside). A blinking lamp is on in the first half of each second. */
static void draw_led(TextLayer *layer, int col, RtLampState state, uint32_t now_ms)
{
    const bool on =
        (state == RT_LAMP_ON) || ((state == RT_LAMP_BLINK) && ((now_ms % 1000u) < 500u));
    const uint32_t colour = on ? LED_ON : LED_OFF;
    const int cell_w = LED_CELL_W * layer->look.scale_x;
    const int cell_h = layer->surface.height / layer->screen.rows;
    const int size = ((cell_w < cell_h) ? cell_w : cell_h) - 2; /* across, in pixels */
    const int r4 = size * 2;                                    /* radius in quarter pixels */
    const int cx4 = ((col * cell_w) * 4) + (cell_w * 2);
    const int cy4 = cell_h * 2;

    for (int y = (cy4 - r4) / 4; y <= ((cy4 + r4) / 4); y++)
    {
        uint32_t *row =
            (uint32_t *)((uint8_t *)layer->surface.pixels + ((size_t)y * layer->surface.stride));

        for (int x = (cx4 - r4) / 4; (y >= 0) && (y < cell_h) && (x <= ((cx4 + r4) / 4)); x++)
        {
            int inside = 0;
            int core = 0;

            for (int sy = 0; sy < 4; sy++)
            {
                for (int sx = 0; sx < 4; sx++)
                {
                    const int dx = ((x * 4) + sx) - cx4;
                    const int dy = ((y * 4) + sy) - cy4;
                    const int d = (dx * dx) + (dy * dy);

                    inside += (d <= (r4 * r4)) ? 1 : 0;
                    core += (d <= ((r4 - 4) * (r4 - 4))) ? 1 : 0; /* one pixel in from the edge */
                }
            }
            if ((inside > 0) && (x >= 0) && (x < layer->surface.width))
            {
                const uint32_t lamp = mix(colour, LED_RING, core);

                row[x] = mix(lamp, row[x], inside);
            }
        }
    }
}

/* A line down the middle of a cell of the first row of the bar, in place of a "|" of the font:
 * one pixel of the font wide, the full height of the row, in the colour of the text. */
static void draw_bar_line(TextLayer *layer, int col, uint32_t colour)
{
    const int cell_w = LED_CELL_W * layer->look.scale_x;
    const int cell_h = layer->surface.height / layer->screen.rows;
    const int x0 = (col * cell_w) + ((cell_w - layer->look.scale_x) / 2);

    for (int y = 0; y < cell_h; y++)
    {
        uint32_t *row =
            (uint32_t *)((uint8_t *)layer->surface.pixels + ((size_t)y * layer->surface.stride));

        for (int x = x0; (x < (x0 + layer->look.scale_x)) && (x < layer->surface.width); x++)
        {
            row[x] = colour;
        }
    }
}

void text_layer_paint_bar(TextLayer *layer, const App *app, const RtLampState lamps[RT_LAMPS],
                          uint32_t now_ms)
{
    char status[APP_STATUS_MAX + 1u];
    char text[BAR_BYTES];
    AppLeds leds;
    int lines[APP_STATUS_MAX];
    int line_count = 0;

    /* As wide as the bar is: parts that do not fit drop out (app_status). */
    app_status(app, lamps, &leds, layer->screen.cols, status, sizeof status);
    for (int i = 0; status[i] != '\0'; i++)
    {
        if (status[i] == '|')
        {
            status[i] = ' '; /* drawn as a line below */
            lines[line_count] = i;
            line_count++;
        }
    }
    (void)snprintf(text, sizeof text, "\x1b[1;1H\x1b[7m%-*s\x1b[2;1H\x1b[0m%s", layer->screen.cols,
                   status, TEXT_LAYER_BUTTONS);
    text_layer_paint(layer, text, strlen(text));
    for (int i = 0; i < line_count; i++)
    {
        /* the row is in reverse: its text has the colour of the background */
        draw_bar_line(layer, lines[i], layer->look.background);
    }
    for (int i = 0; i < leds.count; i++)
    {
        if (leds.col[i] < layer->screen.cols)
        {
            draw_led(layer, leds.col[i], leds.state[i], now_ms);
        }
    }
}

void text_layer_paint_menu(TextLayer *layer, App *app)
{
    app_prepare_menu(app);
    text_layer_paint(layer, s_bytes,
                     menu_draw(&app->menu, OVERLAY_ROWS, layer->screen.cols, s_bytes,
                               sizeof s_bytes));
    text_layer_clear_around_box(layer);
}

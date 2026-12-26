/*
 * text_layer.h - the status bar and the menu box of ndtermx, drawn without SDL. A text layer is
 * a copy of a VT100 of the library (the one terminal both layers share; each paint clears it and
 * writes the layer's whole text) drawn with the TDV ROM font (8 x 14) into its own RtSurface, so
 * that the menu, the status line and the buttons match the terminal screen (Ronny, 4 December
 * 2026). The VT100 reads the ANSI text of menu.c; the TDV font has every box drawing character
 * that text uses. The window code shows the surfaces: main.c with SDL, later the RP2350pc build.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef TEXT_LAYER_H
#define TEXT_LAYER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "app.h"
#include "retroterm/rt_render.h"
#include "retroterm/rt_screen.h"
#include "retroterm/rt_term.h"

/** The second row of the status bar; text_layer_button_at finds a button in it by column. No
 *  Disconnect button: the line above shows the connection, and the menu disconnects (Ronny,
 *  6 December 2026). */
#define TEXT_LAYER_BUTTONS APP_KEY_MENU "  [ Keyboard Shift+F11 ]" APP_KEY_QUIT

/** The buttons of the second row of the status bar. */
typedef enum
{
    TEXT_LAYER_BUTTON_NONE,
    TEXT_LAYER_BUTTON_MENU,
    TEXT_LAYER_BUTTON_KEYBOARD,
    TEXT_LAYER_BUTTON_QUIT
} TextLayerButton;

/** Room for the menu box's text (menu_draw). The largest page measured 2,722 bytes (test_apps
 *  menu_text_size, every page with a full hosts list and full statistics); three times that,
 *  as the RP2350pc's RAM is short (it was 32,768). */
#define TEXT_LAYER_MENU_BYTES 8192u

/** A layer: the shared VT100, its copy, and the picture drawn from it. */
typedef struct
{
    RtTerm *term;      /**< shared by the layers; owned by the window, not by the layer */
    RtScreen screen;   /**< copy of term at the last paint */
    RtPainter painter; /**< state of the drawing; the layer is drawn whole each time */
    RtLook look;       /**< the TDV 2200 look: its ROM font and colours */
    RtSurface surface; /**< the picture: 4 bytes a pixel (text_layer_init) or the caller's */
    bool owns_pixels;  /**< surface.pixels was allocated here and is freed by text_layer_free */
} TextLayer;

/**
 * @brief A zeroed surface of 4-byte pixels (ARGB32).
 * @param width  Pixels across.
 * @param height Pixels down.
 * @return The surface; its pixels are NULL without memory. Free the pixels with free().
 */
RtSurface text_layer_make_surface(int width, int height);

/**
 * @brief Make a layer drawn from a VT100.
 * @param layer Set.
 * @param term  The shared VT100; kept, not owned.
 * @return true, or false for a NULL pointer or without memory.
 */
bool text_layer_init(TextLayer *layer, RtTerm *term);

/**
 * @brief Bytes of picture a layer needs in a pixel format, for text_layer_init_in.
 * @param term   The shared VT100 the layer will use; its size gives the picture's size.
 * @param format The pixel format.
 * @return The bytes, or 0 for a NULL terminal.
 */
size_t text_layer_bytes(RtTerm *term, RtPixelFormat format);

/**
 * @brief Make a layer whose picture is in the caller's memory: nothing is allocated (the
 *        RP2350pc build, PLAN.md phase 9).
 * @param layer  Set.
 * @param term   The shared VT100; kept, not owned.
 * @param pixels The picture's memory; kept, not owned, until text_layer_free.
 * @param size   Its bytes; text_layer_bytes(format) or more.
 * @param format The pixel format, also a packed one (RT_PIXEL_MONO1, RT_PIXEL_GREY2).
 * @return true, or false for a NULL pointer or memory too small.
 */
bool text_layer_init_in(TextLayer *layer, RtTerm *term, void *pixels, size_t size,
                        RtPixelFormat format);

/**
 * @brief Free the layer's picture; the shared VT100 stays.
 * @param layer The layer, or NULL.
 */
void text_layer_free(TextLayer *layer);

/**
 * @brief Clear the VT100, write ANSI text into it and draw the layer whole.
 * @param layer  The layer.
 * @param text   The text.
 * @param length Bytes of text.
 */
void text_layer_paint(TextLayer *layer, const char *text, size_t length);

/**
 * @brief Make every cell with the default background and no inverse clear (alpha 0), so that
 *        only the menu box shows and the terminal screen shows through around it. Only a
 *        picture of RT_PIXEL_ARGB32 has a clear; any other is left as it is.
 * @param layer The layer.
 */
void text_layer_clear_around_box(TextLayer *layer);

/**
 * @brief The cells of the menu box in the layer's last paint: the rows and columns from the
 *        first to the last cell that has a background of its own or is in reverse.
 * @param layer     The menu's layer, after text_layer_paint_menu.
 * @param first_row Set, from 0.
 * @param last_row  Set.
 * @param first_col Set, from 0.
 * @param last_col  Set.
 * @return true, or false when there is no box (the menu is closed) or for a NULL pointer.
 */
bool text_layer_box(const TextLayer *layer, int *first_row, int *last_row, int *first_col,
                    int *last_col);

/**
 * @brief The button at a column of the second row of the status bar.
 * @param col Column, from 0.
 * @return The button, or TEXT_LAYER_BUTTON_NONE.
 */
TextLayerButton text_layer_button_at(int col);

/**
 * @brief Draw the status bar: the status line of app_status in reverse, with lines in place of
 *        its "|" and round lamps, and the buttons below it.
 * @param layer  The bar's layer.
 * @param app    The program.
 * @param lamps  The terminal's lamps.
 * @param now_ms Clock, for a blinking lamp.
 */
void text_layer_paint_bar(TextLayer *layer, const App *app, const RtLampState lamps[RT_LAMPS],
                          uint32_t now_ms);

/**
 * @brief Draw the menu box of app.c (menu_draw), clear around the box.
 * @param layer The menu's layer.
 * @param app   The program; app_prepare_menu is called first.
 */
void text_layer_paint_menu(TextLayer *layer, App *app);

#endif

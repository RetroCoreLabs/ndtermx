/*
 * rt_render.h - draw a copied screen into pixels in the caller's memory.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No operating system, no memory allocation, no clock and no state but the caller's. One RtPainter
 * belongs to one surface and is used by one thread. What is drawn follows TerminalRenderer.cs and
 * BitmapFontRenderer.cs of the C# emulator, with the fonts of this repository:
 *
 *   cell        8 x 14 on a TDV 2200, 8 x 10 on a VT100, times the scale; no gaps
 *   bold        the glyph twice, one pixel apart, in a colour 40 percent brighter
 *   low         half the colour
 *   underline   one pixel high, in the last but one row of the cell; not under a space
 *   blink       text one second on and one off, cursor half a second
 *   inverse     of a cell and of the screen cancel each other
 *   wide lines  the first half of the cells, twice as wide; tall: the upper or the lower half
 *   cursor      block (covers the character), 2 pixels at the bottom, or 2 pixels astride the left
 *               edge; in the cursor's colour
 *   selection   takes the place of the background
 * Italic, strikethrough and protection are not drawn, as with the C# bitmap fonts. A character that
 * the font has not is drawn as a hollow box and counted.
 *
 * A NULL pointer never crashes a function here: rt_render_paint returns RT_RENDER_E_ARGUMENT,
 * rt_render_size gives 0 by 0, rt_render_next UINT32_MAX and rt_render_cell_at false. The
 * RtPaint of rt_render_paint may be NULL.
 */
#ifndef RT_RENDER_H
#define RT_RENDER_H

#include "retroterm/rt_screen.h"

#define RT_SCALE_MAX 8

/** Error of the rt_render_ functions. */
enum
{
    RT_RENDER_E_ARGUMENT = -1, /**< NULL pointer, or a scale outside 1 to RT_SCALE_MAX */
    RT_RENDER_E_SURFACE = -2   /**< the surface is smaller than the picture */
};

/**
 * What a pixel is in memory. The two packed formats are for a small screen with little memory
 * (the RP2350pc build: a 640 x 480 picture is 38 KB at 1 bit, 77 KB at 2 bits, against 1.2 MB at
 * 4 bytes). Their leftmost pixel is in the highest bits of a byte. A colour becomes a level by
 * its brightness, Y = (77 R + 150 G + 29 B) / 256 (the ITU-R BT.601 weights): 1 bit is lit when
 * Y is 128 or more; 2 bits are Y / 64, 0 to 3. So green on black, in reverse too, stays readable.
 */
typedef enum
{
    RT_PIXEL_ARGB32,     /**< a native uint32_t 0xAARRGGBB, as SDL's ARGB8888 */
    RT_PIXEL_RGBA_BYTES, /**< the bytes R G B A, as a canvas and PNG have them */
    RT_PIXEL_MONO1,      /**< 1 bit a pixel, 8 pixels a byte: 1 lit, 0 dark */
    RT_PIXEL_GREY2       /**< 2 bits a pixel, 4 pixels a byte: level 0 (dark) to 3 */
} RtPixelFormat;

/** The caller's pixels. */
typedef struct
{
    void *pixels; /**< 4 bytes each, or packed (RT_PIXEL_MONO1, RT_PIXEL_GREY2) */
    int width;
    int height;
    size_t stride; /**< bytes from a row to the next: room for width pixels or more */
    RtPixelFormat format;
} RtSurface;

/** Part of a surface, in pixels. */
typedef struct
{
    int x;
    int y;
    int w;
    int h;
} RtRect;

/** Colours, 0xAARRGGBB, and size. */
typedef struct
{
    uint32_t foreground;
    uint32_t background;
    uint32_t cursor;
    uint32_t selection;
    uint32_t palette[16]; /**< colours 0 to 15; 16 to 255 are xterm's */
    int scale_x;
    int scale_y;
} RtLook;

/** What a surface shows. Set it to zero for a full repaint, and whenever the pixels are lost. */
typedef struct
{
    bool valid;
    uint32_t row_version[RT_MAX_ROWS];
    RtSurface surface;
    RtLook look;
    RtSelection selection;
    RtModel model;
    int rows;
    int cols;
    int cursor_row; /**< -1: not shown */
    int cursor_col;
    RtCursorStyle cursor_style;
    bool blink_on;
    bool reverse;
    bool video;
    uint32_t missing; /**< characters drawn as a hollow box since the painter was zeroed */
} RtPainter;

/**
 * @brief The look of the C# emulator: green on dark green, scale 1. A VT100 has scale_y 2, which
 *        makes 640 x 480 of 80 x 24.
 * @param model Terminal model.
 * @return Colours and scale.
 */
RtLook rt_render_look(RtModel model);

/**
 * @brief Pixels a screen needs.
 * @param screen Copy of the screen.
 * @param look   Look.
 * @param width  Set.
 * @param height Set.
 */
void rt_render_size(const RtScreen *screen, const RtLook *look, int *width, int *height);

/**
 * @brief Pixels a screen of a size needs, without a copy of it (a copy is large; a program
 *        with little memory sizes its pictures before it has one). The same as rt_render_size.
 * @param cols   Columns.
 * @param rows   Rows.
 * @param model  Terminal model: it sets the height of a cell.
 * @param look   Look.
 * @param width  Set; 0 when look is NULL.
 * @param height Set; 0 when look is NULL.
 */
void rt_render_size_of(int cols, int rows, RtModel model, const RtLook *look, int *width,
                       int *height);

/**
 * A font of the host for the characters of the screen (ndtermx: TrueType). The library still
 * draws the backgrounds, underline and the cursor, and draws a character in its ROM font when the
 * host's font lacks it, or the cell has no Unicode character (rt_cell_unicode gives 0). A host
 * that changes its font zeroes its RtPainter, so that every row is drawn again.
 */
typedef struct
{
    /**
     * Draw one character centred in the cell area, nothing outside clip; bold when asked. A
     * line of double width or height gives a larger area. Returns 0 when drawn, a negative number
     * when the font lacks the character.
     */
    int (*draw)(void *context, const RtSurface *surface, RtRect area, RtRect clip,
                uint32_t codepoint, bool bold, uint32_t color);
    void *context; /**< given to draw */
} RtCellFont;

/**
 * What changes from one call of rt_render_paint to the next. All zero is a draw without marked
 * text, at time 0, that does not tell which parts it drew.
 */
typedef struct
{
    const RtSelection *selection; /**< marked text, or NULL */
    uint32_t now_ms;              /**< the host's time in milliseconds, for blinking; it may wrap */
    RtRect *rects;                /**< filled with the parts drawn, or NULL */
    int max_rects;                /**< room in rects. With too little room the last one covers
                                       the rest; RT_MAX_ROWS is always enough */
    const RtCellFont *font;       /**< the host's font for the characters, or NULL for ROM */
} RtPaint;

/**
 * @brief Draw what changed since the last call.
 * @param painter What the surface shows; changed.
 * @param screen  Copy of the screen.
 * @param look    Look.
 * @param surface Pixels; nothing outside rt_render_size is touched.
 * @param paint   Marked text, time and where to report the parts drawn; NULL is as all zero.
 * @return Number of parts drawn, 0 for none, RT_RENDER_E_ARGUMENT or RT_RENDER_E_SURFACE.
 */
int rt_render_paint(RtPainter *painter, const RtScreen *screen, const RtLook *look,
                    const RtSurface *surface, const RtPaint *paint);

/**
 * @brief Time until something blinks.
 * @param screen Copy of the screen.
 * @param now_ms The host's time.
 * @return Milliseconds, 1 or more; UINT32_MAX when nothing blinks.
 */
uint32_t rt_render_next(const RtScreen *screen, uint32_t now_ms);

/**
 * @brief The character position at a pixel; wide lines are counted.
 * @param screen Copy of the screen.
 * @param look   Look.
 * @param x      Pixels from the left.
 * @param y      Pixels from the top.
 * @param row    Set.
 * @param col    Set.
 * @return false outside the screen.
 */
bool rt_render_cell_at(const RtScreen *screen, const RtLook *look, int x, int y, int *row,
                       int *col);

/** Rows of a glyph of rt_render_tdv_glyph; a glyph is 8 pixels wide. */
#define RT_RENDER_TDV_GLYPH_ROWS 14

/**
 * @brief The TDV 2200 ROM glyph of a Unicode character, for text outside a terminal (a status
 *        line drawn straight into a picture).
 * @param codepoint The character.
 * @return RT_RENDER_TDV_GLYPH_ROWS bytes, one a row from the top, bit 7 the left pixel; NULL when
 *         the ROM has none.
 */
const uint8_t *rt_render_tdv_glyph(uint32_t codepoint);

#endif

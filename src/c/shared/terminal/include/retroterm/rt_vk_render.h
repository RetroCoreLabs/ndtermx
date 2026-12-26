/*
 * rt_vk_render.h - draw the keyboard of rt_vkeyboard.h into pixels in the caller's memory.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No operating system, no memory allocation, no clock and no state but the caller's. The colours
 * are those of VirtualKeyboardPanel.axaml.cs of the C# emulator; the key tops are rectangles, not
 * circles. Labels are in the font of the TDV 2200, 8 x 14 pixels times the whole part of the scale.
 * Fourteen label characters that its ROM has not are drawn in the same style, in vk_render.c.
 * rt_vk_render_font lets the host draw the labels in a font of its own (ndtermx: TrueType through
 * SDL_ttf), so that they scale with the keyboard; the library keeps no font file itself.
 *
 * A NULL keyboard or surface gives RT_RENDER_E_ARGUMENT; NULL lamps are drawn as all off;
 * rt_vk_render_size leaves out the size that has no place to go.
 */
#ifndef RT_VK_RENDER_H
#define RT_VK_RENDER_H

#include "retroterm/rt_render.h"
#include "retroterm/rt_vkeyboard.h"

#define RT_VK_PERCENT_MIN 25
#define RT_VK_PERCENT_MAX 400

/**
 * @brief Pixels the keyboard needs.
 * @param percent Scale; 100 is one pixel for a unit of rt_vkeyboard.h.
 * @param width   Set.
 * @param height  Set.
 */
void rt_vk_render_size(int percent, int *width, int *height);

/**
 * @brief Draw the whole keyboard: the keys, those that are on or held as pressed, the lamps of
 *        CAPS and LOCK, and the four lamps of the terminal. A host calls it when one of them
 *        changed, and each half second while a lamp blinks.
 * @param keyboard State.
 * @param lamps    RT_LAMPS lamps, as in RtScreen; NULL for all off.
 * @param percent  Scale, RT_VK_PERCENT_MIN to RT_VK_PERCENT_MAX.
 * @param now_ms   The host's time, for blinking lamps.
 * @param surface  Pixels; nothing outside rt_vk_render_size is touched.
 * @return Number of labels that are not shown whole because the key is too narrow at this scale or
 *         the font lacks a character, RT_RENDER_E_ARGUMENT or RT_RENDER_E_SURFACE.
 */
int rt_vk_render(const RtVKeyboard *keyboard, const RtLampState *lamps, int percent,
                 uint32_t now_ms, const RtSurface *surface);

/** A font of the host for the labels of rt_vk_render_font. */
typedef struct
{
    /**
     * Draw one label of UTF-8 text centred in area, as large as area.h allows and smaller where
     * that is needed to fit area.w, nothing outside clip. Returns 0 when it is drawn whole, 1
     * when it had to be cut, and a negative number when the font lacks a character of it: then
     * the label is drawn in the ROM font.
     */
    int (*draw)(void *context, const RtSurface *surface, RtRect area, RtRect clip, const char *utf8,
                uint32_t color);
    void *context; /**< given to draw */
} RtVkFont;

/**
 * @brief rt_vk_render with the labels in a font of the host. A line of label is
 *        14 * percent / 100 pixels high at any scale, not only at whole steps, as the ROM font is.
 * @param keyboard State.
 * @param lamps    RT_LAMPS lamps, as in RtScreen; NULL for all off.
 * @param percent  Scale, RT_VK_PERCENT_MIN to RT_VK_PERCENT_MAX.
 * @param now_ms   The host's time, for blinking lamps.
 * @param surface  Pixels; nothing outside rt_vk_render_size is touched.
 * @param font     The font; NULL, or a NULL draw, for the ROM font, which is rt_vk_render.
 * @return As rt_vk_render.
 */
int rt_vk_render_font(const RtVKeyboard *keyboard, const RtLampState *lamps, int percent,
                      uint32_t now_ms, const RtSurface *surface, const RtVkFont *font);

/**
 * @brief Find the key at a pixel.
 * @param percent Scale.
 * @param x       Pixels from the left.
 * @param y       Pixels from the top.
 * @return The index of the key, for rt_vkeyboard_press, or RT_KEYS_E_UNKNOWN.
 */
int rt_vk_render_at(int percent, int x, int y);

#endif

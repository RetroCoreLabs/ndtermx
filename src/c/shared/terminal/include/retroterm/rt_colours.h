/*
 * rt_colours.h - the colour sets a user picks for the screen: text colour and background.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The sets are those of TerminalColourPresets.BuiltIn in
 * RetroTerm.Core/Configuration/TerminalColours.cs of the C# RetroTerm (read 4 December 2026),
 * after "RetroTerm", the look of rt_render_look. A user can also give own colours as hex.
 * No files are read or written: the program keeps the text form below in its settings.
 *
 *   colours = Amber            a set by name (case does not matter)
 *   colours = #FFBF00 #0A0800  own colours: text, then background
 */
#ifndef RT_COLOURS_H
#define RT_COLOURS_H

#include <stddef.h>
#include <stdint.h>

#include "retroterm/rt_render.h"

#define RT_COLOURS_OWN (-1) /**< set: own colours, not one of the list */

/** One set of the list. Colours are 0xAARRGGBB. */
typedef struct
{
    const char *name;
    uint32_t foreground;
    uint32_t background;
} RtColourSet;

/** What a user chose. */
typedef struct
{
    int set;             /**< index into rt_colours_sets, or RT_COLOURS_OWN */
    uint32_t foreground; /**< used when set is RT_COLOURS_OWN */
    uint32_t background;
} RtColours;

/**
 * @brief The list of sets.
 * @param count Gets the number of sets; may be NULL.
 * @return The first set; the list does not change.
 */
const RtColourSet *rt_colours_sets(int *count);

/**
 * @brief The choice of a first start: set 0, "RetroTerm".
 * @param colours Set.
 */
void rt_colours_defaults(RtColours *colours);

/**
 * @brief Put the chosen colours into a look: text, background and cursor.
 * @param colours The choice; NULL leaves the look as it is.
 * @param look    Changed.
 */
void rt_colours_apply(const RtColours *colours, RtLook *look);

/**
 * @brief Read "#RRGGBB" (the # may be left out).
 * @param text  The text.
 * @param color Gets 0xFFRRGGBB.
 * @return 0, or -1 when the text is not six hex digits.
 */
int rt_colours_hex(const char *text, uint32_t *color);

/**
 * @brief Read the value of a "colours" line: a set name, or two hex colours.
 * @param colours Changed only when the value can be read.
 * @param value   "Amber" or "#FFBF00 #0A0800".
 * @return 0, or -1 when the value can not be read.
 */
int rt_colours_take(RtColours *colours, const char *value);

/**
 * @brief Write the value of a "colours" line, as rt_colours_take reads it.
 * @param colours The choice.
 * @param out     Gets the text.
 * @param cap     Room in out.
 * @return Length of the text, or 0 when it does not fit or a pointer is NULL.
 */
size_t rt_colours_text(const RtColours *colours, char *out, size_t cap);

#endif

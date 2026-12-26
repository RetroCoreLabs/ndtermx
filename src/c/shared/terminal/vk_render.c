/*
 * vk_render.c - the screen keyboard into pixels; the rules are in rt_vk_render.h.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "retroterm/rt_vk_render.h"

#include <string.h>

#include "draw_internal.h"

#define ROWS(table)   (sizeof(table) / sizeof((table)[0]))
#define INSET         6 /* from the key to its top */
#define LAMP_RADIUS   8
#define LAMP_TEXT     14 /* from the centre of a lamp to its label */
#define LABEL_MAX     16 /* characters; the longest label has 7 */
#define LAMP_MS       500u
#define NEW_PARAGRAPH 0xE000u /* the drawing of E13, KeySymbols/E13.svg of the C# emulator */

#define COLOR_PANEL  0xFF2D2D30u
#define COLOR_TEXT   0xFFD8D8D8u
#define COLOR_BORDER 0xFF808080u
#define COLOR_HELD   0xFF00008Bu
#define COLOR_ON     0xFF00DC00u
#define COLOR_OFF    0xFF505050u

typedef struct
{
    const RtSurface *surface;
    RtRect clip;
    int percent;
    int text_scale;
    int line;             /* pixels of one line of label */
    const RtVkFont *font; /* the host's font, or NULL for the ROM font */
    int cut;              /* labels not shown whole */
} Panel;

/* GetKeyBackgroundBrush, InnerCircleBrushSet and the text colours. */
typedef struct
{
    uint32_t key;
    uint32_t top;
    uint32_t pressed;
    uint32_t text;
    uint32_t alternative;
} KeyColors;

static const KeyColors k_colors[3] = {
    {0xFFEBEBE1u, 0xFFF5F5F0u, 0xFFC8C8C3u, 0xFF000000u, 0xFF2F4F4Fu},
    {0xFFD2A046u, 0xFFE6C378u, 0xFFBE9B50u, 0xFF000000u, 0xFF2F4F4Fu},
    {0xFF8C5F37u, 0xFFAA8255u, 0xFF825A32u, 0xFFFFFFFFu, 0xFFC8C8B4u}};

typedef struct
{
    uint32_t codepoint;
    uint8_t rows[RT_TDV_HEIGHT];
} Drawn;

// clang-format off
/* Characters of the labels that the ROM has not. */
static const Drawn k_drawn[] =
{
    {0x00A4u, {0x00, 0x00, 0x82, 0x44, 0x38, 0x44, 0x44, 0x44, 0x38, 0x44, 0x82, 0x00, 0x00, 0x00}},
    {0x00ABu, {0x00, 0x00, 0x00, 0x12, 0x24, 0x48, 0x90, 0x48, 0x24, 0x12, 0x00, 0x00, 0x00, 0x00}},
    {0x00BBu, {0x00, 0x00, 0x00, 0x90, 0x48, 0x24, 0x12, 0x24, 0x48, 0x90, 0x00, 0x00, 0x00, 0x00}},
    {0x00D0u, {0x00, 0x78, 0x44, 0x42, 0x42, 0xF2, 0x42, 0x42, 0x44, 0x78, 0x00, 0x00, 0x00, 0x00}},
    {0x00DEu, {0x00, 0x80, 0x80, 0xF8, 0x84, 0x84, 0x84, 0xF8, 0x80, 0x80, 0x00, 0x00, 0x00, 0x00}},
    {0x00F0u, {0x00, 0x48, 0x30, 0x50, 0x08, 0x7C, 0x84, 0x84, 0x84, 0x78, 0x00, 0x00, 0x00, 0x00}},
    {0x00FEu, {0x00, 0x80, 0x80, 0xB8, 0xC4, 0x84, 0x84, 0xC4, 0xB8, 0x80, 0x80, 0x00, 0x00, 0x00}},
    {0x2039u, {0x00, 0x00, 0x00, 0x08, 0x10, 0x20, 0x40, 0x20, 0x10, 0x08, 0x00, 0x00, 0x00, 0x00}},
    {0x203Au, {0x00, 0x00, 0x00, 0x20, 0x10, 0x08, 0x04, 0x08, 0x10, 0x20, 0x00, 0x00, 0x00, 0x00}},
    {0x21D0u, {0x00, 0x00, 0x10, 0x20, 0x40, 0xFE, 0x00, 0xFE, 0x40, 0x20, 0x10, 0x00, 0x00, 0x00}},
    {0x21D1u, {0x00, 0x10, 0x28, 0x44, 0xC6, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x00, 0x00, 0x00}},
    {0x21D2u, {0x00, 0x00, 0x10, 0x08, 0x04, 0xFE, 0x00, 0xFE, 0x04, 0x08, 0x10, 0x00, 0x00, 0x00}},
    {0x21D3u, {0x00, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0xC6, 0x44, 0x28, 0x10, 0x00, 0x00, 0x00}},
    {0x2334u, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x82, 0x82, 0x82, 0xFE, 0x00, 0x00, 0x00, 0x00}},
    {NEW_PARAGRAPH,
              {0x00, 0xFE, 0x80, 0xBE, 0xA0, 0xA0, 0xA8, 0xAC, 0xBE, 0x8C, 0xF8, 0x08, 0x00, 0x00}},
};
// clang-format on

static int to_pixels(const Panel *p, int units)
{
    return (units * p->percent) / 100;
}

static RtRect key_rect(const Panel *p, const RtVKey *key, int inset)
{
    const int x = to_pixels(p, key->x + inset);
    const int y = to_pixels(p, key->y + inset);
    const RtRect r = {x, y, to_pixels(p, key->x + key->width - inset) - x,
                      to_pixels(p, key->y + key->height - inset) - y};

    return r;
}

static void draw_disc(const Panel *p, int x, int y, int radius, uint32_t color)
{
    for (int dy = -radius; dy <= radius; dy++)
    {
        int half = 0;

        while ((((half + 1) * (half + 1)) + (dy * dy)) <= (radius * radius))
        {
            half++;
        }
        rt_draw_fill(p->surface, (RtRect){x - half, y + dy, (2 * half) + 1, 1}, p->clip, color);
    }
}

/* The next character of a label of this library, which is UTF-8 of at most three bytes. */
static uint32_t next_char(const char **text)
{
    const uint8_t *at = (const uint8_t *)*text;
    const int length = (at[0] < 0x80u) ? 1 : ((at[0] < 0xE0u) ? 2 : 3);
    uint32_t c = (length == 1) ? at[0] : (at[0] & ((length == 2) ? 0x1Fu : 0x0Fu));

    for (int i = 1; i < length; i++)
    {
        c = (c << 6u) | (at[i] & 0x3Fu);
    }
    *text += length;
    return c;
}

static const uint8_t *label_glyph(uint32_t codepoint)
{
    for (size_t i = 0; i < ROWS(k_drawn); i++)
    {
        if (k_drawn[i].codepoint == codepoint)
        {
            return k_drawn[i].rows;
        }
    }
    return rt_font_tdv_unicode(codepoint);
}

/* Draw a label in an area; it is centred in it, or cut when it is too wide. The host's font is
 * tried first; a label it can not draw whole for want of a character is drawn in the ROM font. */
static void draw_label(Panel *p, const char *text, RtRect area, uint32_t color)
{
    if (p->font != NULL)
    {
        const RtRect line = {area.x, area.y, area.w, p->line};
        const int drawn = p->font->draw(p->font->context, p->surface, line, p->clip, text, color);

        if (drawn >= 0)
        {
            p->cut += drawn;
            return;
        }
    }
    const uint8_t *glyphs[LABEL_MAX];
    const int advance = RT_FONT_WIDTH * p->text_scale;
    int count = 0;
    bool whole = true;

    while ((*text != '\0') && (count < LABEL_MAX))
    {
        glyphs[count] = label_glyph(next_char(&text));
        whole = whole && (glyphs[count] != NULL);
        count++;
    }
    if ((count * advance) > area.w)
    {
        whole = false;
        count = area.w / advance;
    }
    const int left = area.x + ((area.w - (count * advance)) / 2);

    p->cut += whole ? 0 : 1;
    for (int i = 0; i < count; i++)
    {
        const RtGlyphDraw glyph = {glyphs[i], RT_TDV_HEIGHT, p->text_scale, p->text_scale, 0};

        if (glyphs[i] != NULL)
        {
            rt_draw_glyph(p->surface, &glyph, left + (i * advance), area.y, p->clip, color);
        }
    }
}

/* The text of a drawing; KeySymbols of the C# emulator. */
static const char *glyph_text(RtKeyGlyph glyph)
{
    switch (glyph)
    {
    case RT_GLYPH_UP:
        return "\xE2\x86\x91";
    case RT_GLYPH_DOWN:
        return "\xE2\x86\x93";
    case RT_GLYPH_LEFT:
        return "\xE2\x86\x90";
    case RT_GLYPH_RIGHT:
        return "\xE2\x86\x92";
    case RT_GLYPH_DOUBLE_LEFT:
        return "\xE2\x87\x90";
    case RT_GLYPH_DOUBLE_RIGHT:
        return "\xE2\x87\x92";
    case RT_GLYPH_TAB_LEFT:
        return "\xE2\x86\x90|";
    case RT_GLYPH_TAB_RIGHT:
        return "\xE2\x86\x92|";
    case RT_GLYPH_RETURN:
        return "\xE2\x86\xB2";
    case RT_GLYPH_NEW_PARAGRAPH:
        return "\xEE\x80\x80";
    case RT_GLYPH_NONE:
    default:
        return NULL;
    }
}

/* Capital and small letter of a key: the capital alone is shown (RenderStandardTextKey). */
static bool is_case_pair(const char *primary, const char *shifted)
{
    const uint32_t a = next_char(&primary);
    const uint32_t b = next_char(&shifted);

    return (*primary == '\0') && (*shifted == '\0') && (b == (a + 0x20u)) &&
           (((a >= 'A') && (a <= 'Z')) || ((a >= 0xC0u) && (a <= 0xDEu)));
}

static bool has_text(const char *text)
{
    return (text != NULL) && (text[0] != '\0') && (strcmp(text, " ") != 0);
}

/* The lines of a key top: shifted over primary in the middle, the alternative at the bottom. */
static void draw_labels(Panel *p, const RtVKey *vkey, RtRect area, RtLanguage language,
                        const KeyColors *colors)
{
    const int line = p->line;
    RtKeyLabel label = {NULL, NULL, NULL};

    if (rt_keys_label(vkey->key, language, &label) < 0)
    {
        return;
    }
    const char *primary = glyph_text(vkey->glyph);
    const char *shifted = NULL;

    if (primary == NULL)
    {
        primary = label.primary;
        shifted = label.shifted;
    }
    if (has_text(primary) && has_text(shifted) && is_case_pair(primary, shifted))
    {
        shifted = NULL;
    }
    RtRect at = area;

    if (has_text(label.alternative))
    {
        at.y = area.y + area.h - line;
        draw_label(p, label.alternative, at, colors->alternative);
        area.h -= line;
    }
    at.y = area.y + ((area.h - (has_text(shifted) ? 2 * line : line)) / 2);
    if (has_text(shifted))
    {
        draw_label(p, shifted, at, colors->text);
        at.y += line;
    }
    if (has_text(primary))
    {
        draw_label(p, primary, at, colors->text);
    }
}

static void draw_key(Panel *p, const RtVKeyboard *keyboard, int index, const RtVKey *vkey)
{
    const KeyColors *colors = &k_colors[rt_keys_info(vkey->key)->color];
    const bool on = rt_vkeyboard_is_on(keyboard, index);
    const RtRect outside = key_rect(p, vkey, 0);
    const RtRect border = key_rect(p, vkey, 1);
    RtRect area = outside;

    rt_draw_fill(p->surface, outside, p->clip, on ? COLOR_HELD : COLOR_BORDER);
    rt_draw_fill(p->surface, border, p->clip, colors->key);
    rt_draw_fill(p->surface, key_rect(p, vkey, INSET), p->clip, on ? colors->pressed : colors->top);
    area.x += 1;
    area.w -= 2;
    area.y += to_pixels(p, INSET);
    area.h -= 2 * to_pixels(p, INSET);
    if (rt_vkeyboard_has_lamp(index))
    {
        const int radius = to_pixels(p, 5);
        const int lamp = to_pixels(p, vkey->width / 12) + (2 * radius);

        draw_disc(p, outside.x + lamp - radius, outside.y + (outside.h / 2), radius,
                  on ? COLOR_ON : COLOR_OFF);
        area.x += lamp;
        area.w -= lamp;
    }
    draw_labels(p, vkey, area, keyboard->language, colors);
}

static void draw_lamps(Panel *p, const RtLampState *lamps, uint32_t now_ms)
{
    const char *label = NULL;
    int x = 0;
    int y = 0;

    for (int i = 0; rt_vkeyboard_lamp(i, &x, &y, &label) > 0; i++)
    {
        const RtLampState state = (lamps != NULL) ? lamps[i] : RT_LAMP_OFF;
        const bool lit = (state == RT_LAMP_ON) ||
                         ((state == RT_LAMP_BLINK) && (((now_ms / LAMP_MS) & 1u) == 0u));
        const int width = (int)strlen(label) * RT_FONT_WIDTH * p->text_scale;
        const RtRect text = {to_pixels(p, x + LAMP_TEXT), to_pixels(p, y) - (p->line / 2),
                             (p->font != NULL) ? (p->line * 3) : width, p->line};

        draw_disc(p, to_pixels(p, x), to_pixels(p, y), to_pixels(p, LAMP_RADIUS),
                  lit ? COLOR_ON : COLOR_OFF);
        draw_label(p, label, text, COLOR_TEXT);
    }
}

void rt_vk_render_size(int percent, int *width, int *height)
{
    int full_width = 0;
    int full_height = 0;

    rt_vkeyboard_size(&full_width, &full_height);
    if (width != NULL)
    {
        *width = (full_width * percent) / 100;
    }
    if (height != NULL)
    {
        *height = (full_height * percent) / 100;
    }
}

int rt_vk_render(const RtVKeyboard *keyboard, const RtLampState *lamps, int percent,
                 uint32_t now_ms, const RtSurface *surface)
{
    return rt_vk_render_font(keyboard, lamps, percent, now_ms, surface, NULL);
}

int rt_vk_render_font(const RtVKeyboard *keyboard, const RtLampState *lamps, int percent,
                      uint32_t now_ms, const RtSurface *surface, const RtVkFont *font)
{
    Panel p = {.surface = surface, .percent = percent, .text_scale = percent / 100};
    RtVKey vkey;

    if ((keyboard == NULL) || (surface == NULL) || (percent < RT_VK_PERCENT_MIN) ||
        (percent > RT_VK_PERCENT_MAX) || ((unsigned)keyboard->language >= RT_LANG_COUNT))
    {
        return RT_RENDER_E_ARGUMENT;
    }
    if (p.text_scale < 1)
    {
        p.text_scale = 1;
    }
    /* The ROM font only at whole steps; a font of the host at any scale. */
    p.font = ((font != NULL) && (font->draw != NULL)) ? font : NULL;
    p.line = (p.font != NULL) ? ((RT_TDV_HEIGHT * percent) / 100) : (RT_TDV_HEIGHT * p.text_scale);
    rt_vk_render_size(percent, &p.clip.w, &p.clip.h);
    if (!rt_draw_fits(surface, p.clip.w, p.clip.h))
    {
        return RT_RENDER_E_SURFACE;
    }
    rt_draw_fill(surface, p.clip, p.clip, COLOR_PANEL);
    for (int i = 0; rt_vkeyboard_key(i, &vkey) > 0; i++)
    {
        draw_key(&p, keyboard, i, &vkey);
    }
    draw_lamps(&p, lamps, now_ms);
    return p.cut;
}

int rt_vk_render_at(int percent, int x, int y)
{
    if ((percent < RT_VK_PERCENT_MIN) || (percent > RT_VK_PERCENT_MAX) || (x < 0) || (y < 0))
    {
        return RT_KEYS_E_UNKNOWN;
    }
    return rt_vkeyboard_at((x * 100) / percent, (y * 100) / percent);
}

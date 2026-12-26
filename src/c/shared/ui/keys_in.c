/*
 * keys_in.c - the bytes of a terminal window as key events.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "keys_in.h"

#include <string.h>

#include "retroterm/rt_keys.h"

#define ESC        0x1Bu
#define DEL        0x7Fu
#define PARAMS_MAX 4
#define NEED_MORE  0u /* what decode returns while a sequence is not complete */

/* A host key of the codes of CSI n ~. */
static int tilde_key(int code)
{
    // clang-format off
    static const struct
    {
        int code;
        int host;
    } k_keys[] = {
        {1, RT_HOST_HOME},  {2, RT_HOST_INSERT}, {3, RT_HOST_DELETE}, {4, RT_HOST_END},
        {5, RT_HOST_PAGEUP}, {6, RT_HOST_PAGEDOWN}, {7, RT_HOST_HOME}, {8, RT_HOST_END},
        {11, RT_HOST_F1},  {12, RT_HOST_F1 + 1},  {13, RT_HOST_F1 + 2},  {14, RT_HOST_F1 + 3},
        {15, RT_HOST_F1 + 4},  {17, RT_HOST_F1 + 5},  {18, RT_HOST_F1 + 6},
        {19, RT_HOST_F1 + 7},  {20, RT_HOST_F1 + 8},  {21, RT_HOST_F1 + 9},
        {23, RT_HOST_F1 + 10}, {24, RT_HOST_F1 + 11}, {25, RT_HOST_F1 + 12},
        {26, RT_HOST_F1 + 13}, {28, RT_HOST_F1 + 14}, {29, RT_HOST_F1 + 15},
        {31, RT_HOST_F1 + 16}, {32, RT_HOST_F1 + 17}, {33, RT_HOST_F1 + 18},
        {34, RT_HOST_F1 + 19},
    };
    // clang-format on

    for (size_t i = 0u; i < (sizeof k_keys / sizeof k_keys[0]); i++)
    {
        if (k_keys[i].code == code)
        {
            return k_keys[i].host;
        }
    }
    return 0;
}

/* A host key of the final letter of CSI or SS3: arrows, Home, End, F1 to F4. */
static int letter_key(uint8_t final)
{
    static const char k_finals[] = "ABCDHFPQRS";
    static const int k_hosts[] = {RT_HOST_UP,     RT_HOST_DOWN,  RT_HOST_RIGHT, RT_HOST_LEFT,
                                  RT_HOST_HOME,   RT_HOST_END,   RT_HOST_F1,    RT_HOST_F1 + 1,
                                  RT_HOST_F1 + 2, RT_HOST_F1 + 3};
    const char *at = (final != 0u) ? strchr(k_finals, (int) final) : NULL;

    return (at != NULL) ? k_hosts[at - k_finals] : 0;
}

/* RT_MOD_ bits of the M of ;M: M - 1 has 1 SHIFT, 2 ALT, 4 CTRL, 8 META. */
static unsigned mods_of(int m)
{
    const unsigned bits = (m > 1) ? (unsigned)(m - 1) : 0u;

    return (((bits & 1u) != 0u) ? (unsigned)RT_MOD_SHIFT : 0u) |
           (((bits & 2u) != 0u) ? (unsigned)RT_MOD_ALT : 0u) |
           (((bits & 4u) != 0u) ? (unsigned)RT_MOD_CTRL : 0u) |
           (((bits & 8u) != 0u) ? (unsigned)RT_MOD_META : 0u);
}

static KeyEvent key_event(int host, unsigned mods)
{
    const KeyEvent event = {.kind = KEY_EVENT_KEY, .host = host, .mods = mods};

    return event;
}

static KeyEvent text_event(uint32_t codepoint, unsigned mods)
{
    const KeyEvent event = {.kind = KEY_EVENT_TEXT, .mods = mods, .codepoint = codepoint};

    return event;
}

/* CSI P ; P ... F after ESC [. Returns bytes used, NEED_MORE, or the length of a sequence that
 * is not a key with event->host 0. */
static size_t decode_csi(const uint8_t *p, size_t n, KeyEvent *event)
{
    int params[PARAMS_MAX] = {0};
    int count = 1;
    size_t i = 2u;

    for (; (i < n) && (((p[i] >= '0') && (p[i] <= '9')) || (p[i] == ';')); i++)
    {
        if (p[i] == ';')
        {
            count += (count < PARAMS_MAX) ? 1 : 0;
        }
        else if (params[count - 1] < 1000)
        {
            params[count - 1] = (params[count - 1] * 10) + (p[i] - '0');
        }
        else
        {
            /* a number this long is no key; the sequence is read to its end and dropped */
        }
    }
    if (i >= n)
    {
        return NEED_MORE;
    }
    const uint8_t final = p[i];
    const unsigned mods = mods_of((count > 1) ? params[1] : 0);

    if (final == '~')
    {
        *event = key_event(tilde_key(params[0]), mods);
    }
    else if (final == 'Z')
    {
        *event = key_event(RT_HOST_TAB, RT_MOD_SHIFT);
    }
    else
    {
        *event = key_event(letter_key(final), mods);
    }
    return i + 1u;
}

/* The length of a UTF-8 character from its first byte; 0 for a byte that can not start one. */
static size_t utf8_length(uint8_t first)
{
    return (first < 0x80u)   ? 1u
           : (first < 0xC2u) ? 0u
           : (first < 0xE0u) ? 2u
           : (first < 0xF0u) ? 3u
           : (first < 0xF5u) ? 4u
                             : 0u;
}

static size_t decode_utf8(const uint8_t *p, size_t n, KeyEvent *event)
{
    const size_t length = utf8_length(p[0]);
    uint32_t c = 0u;

    if (length == 0u)
    {
        *event = text_event(0xFFFDu, 0u);
        return 1u;
    }
    if (n < length)
    {
        return NEED_MORE;
    }
    c = p[0] & (0xFFu >> (length + 1u));
    for (size_t i = 1u; i < length; i++)
    {
        if ((p[i] & 0xC0u) != 0x80u)
        {
            *event = text_event(0xFFFDu, 0u);
            return i;
        }
        c = (c << 6u) | (p[i] & 0x3Fu);
    }
    *event = text_event(c, 0u);
    return length;
}

/* One byte that is not part of a sequence. */
static KeyEvent single(uint8_t byte)
{
    if (byte == '\r')
    {
        return key_event(RT_HOST_RETURN, 0u);
    }
    if (byte == '\t')
    {
        return key_event(RT_HOST_TAB, 0u);
    }
    if ((byte == DEL) || (byte == '\b'))
    {
        return key_event(RT_HOST_BACKSPACE, 0u);
    }
    if (byte == 0u)
    {
        return key_event(RT_HOST_SPACE, RT_MOD_CTRL);
    }
    if (byte <= 0x1Au)
    {
        return key_event('@' + byte, RT_MOD_CTRL); /* 01 is CTRL and A */
    }
    return text_event(byte, 0u); /* 1C, 1E, 1F and printable ASCII */
}

/* ALT with one key: ESC and the key's own bytes. */
static KeyEvent with_alt(KeyEvent event)
{
    if ((event.kind == KEY_EVENT_TEXT) && (event.codepoint >= 'a') && (event.codepoint <= 'z'))
    {
        return key_event((int)event.codepoint - 0x20, RT_MOD_ALT);
    }
    if ((event.kind == KEY_EVENT_TEXT) && (event.codepoint >= 'A') && (event.codepoint <= 'Z'))
    {
        return key_event((int)event.codepoint, RT_MOD_ALT | RT_MOD_SHIFT);
    }
    if ((event.kind == KEY_EVENT_TEXT) && (event.codepoint >= '0') && (event.codepoint <= '9'))
    {
        return key_event((int)event.codepoint, RT_MOD_ALT);
    }
    event.mods |= RT_MOD_ALT;
    return event;
}

/*
 * Decode one item at the start of p. Returns the bytes used, or NEED_MORE when the item is not
 * complete and final is false. An item that is no key gives an event with kind KEY and host 0.
 */
static size_t decode(const uint8_t *p, size_t n, bool final, KeyEvent *event)
{
    if (p[0] != ESC)
    {
        if (p[0] < 0x80u)
        {
            *event = single(p[0]);
            return 1u;
        }
        const size_t used = decode_utf8(p, n, event);

        if ((used == NEED_MORE) && final)
        {
            *event = text_event(0xFFFDu, 0u); /* a character cut off at the end */
            return n;
        }
        return used;
    }
    if (n == 1u)
    {
        *event = key_event(RT_HOST_ESCAPE, 0u);
        return final ? 1u : NEED_MORE;
    }
    if ((p[1] == '[') || (p[1] == 'O'))
    {
        size_t used = NEED_MORE;

        if (p[1] == '[')
        {
            used = decode_csi(p, n, event);
        }
        else if (n >= 3u)
        {
            *event = key_event(letter_key(p[2]), 0u); /* SS3 and one letter */
            used = 3u;
        }
        else
        {
            /* ESC O and nothing yet */
        }
        if (used != NEED_MORE)
        {
            return used;
        }
        if (!final)
        {
            return NEED_MORE;
        }
        /* A sequence that never ended: ESC [ or ESC O was ALT and [ or O, as below. */
    }
    /* ESC and a key: ALT and that key, also ESC ESC [ A for ALT and an arrow. */
    const size_t used = decode(&p[1], n - 1u, final, event);

    if (used == NEED_MORE)
    {
        return NEED_MORE;
    }
    *event = with_alt(*event);
    return used + 1u;
}

/* Decode what is kept; final: no more bytes will complete a sequence at its end. */
static int decode_pending(KeysIn *in, bool final, KeyEvent *events, int cap)
{
    int count = 0;
    size_t at = 0u;

    while ((at < in->length) && (count < cap))
    {
        KeyEvent event = {.kind = KEY_EVENT_KEY};
        const size_t used = decode(&in->pending[at], in->length - at, final, &event);

        if (used == NEED_MORE)
        {
            break;
        }
        at += used;
        if ((event.kind != KEY_EVENT_KEY) || (event.host != 0))
        {
            events[count] = event;
            count++;
        }
    }
    memmove(in->pending, &in->pending[at], in->length - at);
    in->length -= at;
    return count;
}

int keys_in_feed(KeysIn *in, const uint8_t *bytes, size_t length, KeyEvent *events, int cap)
{
    int count = 0;
    size_t taken = 0u;

    if ((in == NULL) || (bytes == NULL) || (events == NULL))
    {
        return 0;
    }
    while ((taken < length) && (count < cap))
    {
        const size_t room = KEYS_IN_PENDING_MAX - in->length;
        const size_t part = ((length - taken) < room) ? (length - taken) : room;

        memcpy(&in->pending[in->length], &bytes[taken], part);
        in->length += part;
        taken += part;
        count += decode_pending(in, false, &events[count], cap - count);
        if (in->length == KEYS_IN_PENDING_MAX)
        {
            in->length = 0u; /* a sequence this long is no key */
        }
    }
    return count;
}

bool keys_in_waiting(const KeysIn *in)
{
    return (in != NULL) && (in->length > 0u);
}

int keys_in_flush(KeysIn *in, KeyEvent *events, int cap)
{
    if ((in == NULL) || (events == NULL))
    {
        return 0;
    }
    return decode_pending(in, true, events, cap);
}

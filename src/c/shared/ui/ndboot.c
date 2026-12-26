/*
 * ndboot.c - NDBoot frames and replies (ndboot.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * "nb:Name" is the method of RetroTerm.Core/Opcom/NdBootProtocol.cs the code is ported from.
 */
#include "ndboot.h"

#include <string.h>

#define ALPHA0 0x30u /* the first character of the alphabet (nb: Alpha0) */

/* One byte into the CRC: polynomial 0x1021, no reflection (nb: Crc16Byte). */
static uint16_t crc_byte(uint16_t crc, uint8_t byte)
{
    uint32_t c = (uint32_t)crc ^ ((uint32_t)byte << 8u);

    for (int k = 0; k < 8; k++)
    {
        c = ((c & 0x8000u) != 0u) ? (((c << 1u) ^ 0x1021u) & 0xFFFFu) : ((c << 1u) & 0xFFFFu);
    }
    return (uint16_t)c;
}

uint16_t ndboot_crc16(const uint16_t *words, int count)
{
    uint16_t crc = 0u;

    for (int i = 0; (words != NULL) && (i < count); i++)
    {
        crc = crc_byte(crc, (uint8_t)(words[i] >> 8u));
        crc = crc_byte(crc, (uint8_t)(words[i] & 0xFFu));
    }
    return crc;
}

void ndboot_encode(uint16_t word, uint8_t out[3])
{
    /* nb: EncodeWord */
    out[0] = (uint8_t)(ALPHA0 + ((word >> 12u) & 0x0Fu));
    out[1] = (uint8_t)(ALPHA0 + ((word >> 6u) & 0x3Fu));
    out[2] = (uint8_t)(ALPHA0 + (word & 0x3Fu));
}

int ndboot_decode(const uint8_t in[3], uint16_t *word)
{
    uint32_t w = 0u;

    for (int i = 0; i < 3; i++)
    {
        if ((in[i] < 0x30u) || (in[i] > 0x6Fu))
        {
            return -1; /* outside the alphabet (nb: DecodeWord throws) */
        }
        w = ((w << 6u) + (uint32_t)(in[i] - ALPHA0)) & 0xFFFFu;
    }
    *word = (uint16_t)w;
    return 0;
}

size_t ndboot_frame(char command, const uint16_t *words, int count, uint8_t *out, size_t cap)
{
    const size_t length = 2u + (((size_t)count + 1u) * 3u);
    size_t at = 2u;

    if ((out == NULL) || (count < 0) || (count > (NDBOOT_BLOCK + 3)) || (length > cap) ||
        ((count > 0) && (words == NULL)))
    {
        return 0u;
    }
    out[0] = NDBOOT_SOH;
    out[1] = (uint8_t)command;
    for (int i = 0; i < count; i++)
    {
        ndboot_encode(words[i], &out[at]);
        at += 3u;
    }
    ndboot_encode(ndboot_crc16(words, count), &out[at]); /* nb: BuildFrame */
    return length;
}

void ndboot_rx_feed(NdbootRx *rx, const uint8_t *data, size_t length)
{
    if ((rx == NULL) || (data == NULL))
    {
        return;
    }
    for (size_t i = 0u; i < length; i++)
    {
        if (rx->length >= sizeof rx->pending)
        {
            /* full: the oldest half goes; a reply is never that long (NDBOOT_FRAME_MAX) */
            const size_t keep = sizeof rx->pending / 2u;

            memmove(rx->pending, &rx->pending[rx->length - keep], keep);
            rx->length = keep;
        }
        rx->pending[rx->length] = (uint8_t)(data[i] & 0x7Fu); /* nb: OnDataReceived */
        rx->length++;
    }
}

void ndboot_rx_clear(NdbootRx *rx)
{
    if (rx != NULL)
    {
        rx->length = 0u;
    }
}

static void drop(NdbootRx *rx, size_t count)
{
    memmove(rx->pending, &rx->pending[count], rx->length - count);
    rx->length -= count;
}

bool ndboot_rx_text(NdbootRx *rx, const char *text)
{
    const size_t n = (text != NULL) ? strlen(text) : 0u;

    if ((rx == NULL) || (n == 0u))
    {
        return false;
    }
    for (size_t i = 0u; (i + n) <= rx->length; i++)
    {
        if (memcmp(&rx->pending[i], text, n) == 0)
        {
            drop(rx, i + n);
            return true;
        }
    }
    return false;
}

/* Words a reply to command has in all, from those read so far (the countFn of each command
   in nb: PingAsync, WriteBlockAsync, ReadAsync, GoAsync). */
static int reply_words(char command, const uint16_t *words, int have)
{
    switch (command)
    {
    case 'P':
        return 3; /* version, base, top; version 1 adds nothing (nb: PingExtraWords) */
    case 'R':
        return (have >= 2) ? (2 + (int)words[1] + 1) : 2; /* address, n, the words, CRC */
    case 'W':
    case 'G':
    default:
        return 1;
    }
}

/* Where the first ACK or NAK followed by the command letter is; the bytes before it are text
   (the banner, OPCOM's echo) that the host ignores (PROTOCOL.md 5). */
static bool find_reply(const NdbootRx *rx, char command, size_t *start)
{
    for (size_t at = 0u; (at + 1u) < rx->length; at++)
    {
        const uint8_t b = rx->pending[at];

        if (((b == NDBOOT_ACK) || (b == NDBOOT_NAK)) && (rx->pending[at + 1u] == (uint8_t)command))
        {
            *start = at;
            return true;
        }
    }
    return false;
}

int ndboot_rx_peek(const NdbootRx *rx, char command, uint16_t *words, int cap)
{
    size_t start = 0u;
    int have = 0;

    if ((rx == NULL) || (words == NULL) || !find_reply(rx, command, &start) ||
        (rx->pending[start] != NDBOOT_ACK))
    {
        return -1;
    }
    for (size_t at = start + 2u; ((at + 3u) <= rx->length) && (have < cap); at += 3u)
    {
        if (ndboot_decode(&rx->pending[at], &words[have]) != 0)
        {
            break;
        }
        have++;
    }
    return have;
}

int ndboot_rx_reply(NdbootRx *rx, char command, uint16_t *words, int cap, bool *nak)
{
    size_t start = 0u;

    if ((rx == NULL) || (words == NULL) || (nak == NULL) || !find_reply(rx, command, &start))
    {
        return -1;
    }
    *nak = rx->pending[start] == NDBOOT_NAK;
    size_t at = start + 2u;
    int have = 0;

    for (;;)
    {
        const int need = *nak ? 1 : reply_words(command, words, have);

        if (have >= need)
        {
            break;
        }
        if (need > cap)
        {
            drop(rx, at);
            return -2; /* longer than the caller can take */
        }
        if ((at + 3u) > rx->length)
        {
            return -1; /* not all here yet */
        }
        if (ndboot_decode(&rx->pending[at], &words[have]) != 0)
        {
            drop(rx, at + 3u); /* a bad character: the reply is dropped */
            return -2;
        }
        have++;
        at += 3u;
    }
    drop(rx, at);
    return have;
}

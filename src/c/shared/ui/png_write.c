/*
 * png_write.c - a PNG file from pixels, with no library (png_write.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Layout (PNG specification, W3C 2003): the 8-byte signature, IHDR (width, height, bit depth 8,
 * colour type 2 = RGB), one IDAT holding a zlib stream (RFC 1950: header 78 01, the data, Adler-32)
 * whose deflate data (RFC 1951) is stored blocks of at most 65535 bytes, each row starting with
 * filter byte 0; then IEND. Every chunk ends with the CRC-32 of its type and data.
 */
#include "png_write.h"

#include <stdio.h>
#include <stdlib.h>

/* CRC-32 of PNG (polynomial EDB88320, the PNG specification annex D). */
static uint32_t crc_update(uint32_t crc, const uint8_t *data, size_t length)
{
    for (size_t i = 0u; i < length; i++)
    {
        crc ^= data[i];
        for (int k = 0; k < 8; k++)
        {
            crc = ((crc & 1u) != 0u) ? (0xEDB88320u ^ (crc >> 1u)) : (crc >> 1u);
        }
    }
    return crc;
}

static void put32(uint8_t *at, uint32_t value)
{
    at[0] = (uint8_t)(value >> 24u);
    at[1] = (uint8_t)(value >> 16u);
    at[2] = (uint8_t)(value >> 8u);
    at[3] = (uint8_t)value;
}

/* One chunk: length, type, data, CRC of type and data. */
static bool chunk(FILE *f, const char type[4], const uint8_t *data, size_t length)
{
    uint8_t head[8];
    uint8_t tail[4];

    put32(head, (uint32_t)length);
    head[4] = (uint8_t)type[0];
    head[5] = (uint8_t)type[1];
    head[6] = (uint8_t)type[2];
    head[7] = (uint8_t)type[3];
    put32(tail, ~crc_update(crc_update(0xFFFFFFFFu, &head[4], 4u), data, length));
    return (fwrite(head, 1u, sizeof head, f) == sizeof head) &&
           ((length == 0u) || (fwrite(data, 1u, length, f) == length)) &&
           (fwrite(tail, 1u, sizeof tail, f) == sizeof tail);
}

/* The rows as filter byte 0 and RGB, then the zlib stream of stored blocks around them. */
static uint8_t *make_idat(const uint32_t *pixels, int width, int height, size_t stride,
                          size_t *length)
{
    const size_t row_bytes = 1u + ((size_t)width * 3u);
    const size_t raw_length = row_bytes * (size_t)height;
    const size_t blocks = (raw_length + 65534u) / 65535u;
    uint8_t *const out = malloc(2u + raw_length + (blocks * 5u) + 4u);
    uint32_t a = 1u;
    uint32_t b = 0u;
    size_t at = 0u;
    size_t done = 0u;

    if (out == NULL)
    {
        return NULL;
    }
    out[at++] = 0x78u; /* deflate, 32 KB window */
    out[at++] = 0x01u; /* no dictionary, fastest; 7801 is a multiple of 31 */
    while (done < raw_length)
    {
        const size_t n = ((raw_length - done) > 65535u) ? 65535u : (raw_length - done);

        out[at++] = ((done + n) == raw_length) ? 1u : 0u; /* BFINAL, BTYPE 00 stored */
        out[at++] = (uint8_t)n;
        out[at++] = (uint8_t)(n >> 8u);
        out[at++] = (uint8_t)~n;
        out[at++] = (uint8_t)(~n >> 8u);
        for (size_t i = 0u; i < n; i++)
        {
            const size_t pos = done + i;
            const size_t y = pos / row_bytes;
            const size_t x = pos % row_bytes;
            uint8_t v = 0u; /* filter byte 0: none */

            if (x != 0u)
            {
                const uint32_t *row =
                    (const uint32_t *)(const void *)((const uint8_t *)pixels + (y * stride));
                const uint32_t p = row[(x - 1u) / 3u];
                const unsigned shift = 16u - (8u * (unsigned)((x - 1u) % 3u));

                v = (uint8_t)(p >> shift);
            }
            out[at++] = v;
            a = (a + v) % 65521u; /* Adler-32, RFC 1950 */
            b = (b + a) % 65521u;
        }
        done += n;
    }
    put32(&out[at], (b << 16u) | a);
    at += 4u;
    *length = at;
    return out;
}

bool png_write_argb(const char *path, const uint32_t *pixels, int width, int height, size_t stride)
{
    static const uint8_t k_signature[8] = {0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au};
    uint8_t ihdr[13];
    size_t idat_length = 0u;

    if ((path == NULL) || (pixels == NULL) || (width <= 0) || (height <= 0))
    {
        return false;
    }
    uint8_t *const idat = make_idat(pixels, width, height, stride, &idat_length);
    FILE *const f = (idat != NULL) ? fopen(path, "wb") : NULL;
    bool ok = f != NULL;

    put32(ihdr, (uint32_t)width);
    put32(&ihdr[4], (uint32_t)height);
    ihdr[8] = 8u;  /* bits a sample */
    ihdr[9] = 2u;  /* RGB */
    ihdr[10] = 0u; /* deflate */
    ihdr[11] = 0u; /* filter method 0 */
    ihdr[12] = 0u; /* no interlace */
    ok = ok && (fwrite(k_signature, 1u, sizeof k_signature, f) == sizeof k_signature) &&
         chunk(f, "IHDR", ihdr, sizeof ihdr) && chunk(f, "IDAT", idat, idat_length) &&
         chunk(f, "IEND", NULL, 0u);
    if (f != NULL)
    {
        ok = (fclose(f) == 0) && ok;
    }
    free(idat);
    return ok;
}

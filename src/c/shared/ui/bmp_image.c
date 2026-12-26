/*
 * bmp_image.c - a BMP picture file shown on a 1-bit screen: shrunk to fit, dithered
 * (bmp_image.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The file layout is Microsoft's BITMAPFILEHEADER (14 bytes) and BITMAPINFOHEADER (40 bytes, or
 * a longer V4/V5 header that starts the same way), little-endian; rows padded to 4 bytes and
 * stored from the bottom unless the height is negative.
 */
#include "bmp_image.h"

#include <string.h>

#define FILE_HEADER 14u
#define BI_RGB       0u
#define BI_BITFIELDS 3u

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8u) | ((uint32_t)p[2] << 16u) |
           ((uint32_t)p[3] << 24u);
}

static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8u));
}

/* Grey of a colour, 0..255, with the weights of ITU-R BT.601 (0.299, 0.587, 0.114) scaled to
   1024: 306, 601, 117. */
static uint8_t grey_of(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint8_t)(((306u * r) + (601u * g) + (117u * b)) >> 10u);
}

static bool read_all(const BmpImage *image, uint32_t offset, uint8_t *out, size_t length)
{
    return image->read(image->context, offset, out, length) == (long)length;
}

int bmp_image_open(BmpImage *image, BmpImageRead read, void *context)
{
    uint8_t head[FILE_HEADER + 40u];
    uint8_t colours[256u * 4u];

    if ((image == NULL) || (read == NULL))
    {
        return -1;
    }
    memset(image, 0, sizeof *image);
    image->read = read;
    image->context = context;
    if (!read_all(image, 0u, head, sizeof head) || (head[0] != 'B') || (head[1] != 'M'))
    {
        return -1;
    }
    const uint8_t *const info = &head[FILE_HEADER];
    const uint32_t info_size = get32(&info[0]);
    const int32_t width = (int32_t)get32(&info[4]);
    const int32_t height = (int32_t)get32(&info[8]);
    const uint32_t compression = get32(&info[16]);
    uint32_t used = get32(&info[32]);

    image->bits = get16(&info[14]);
    image->data_offset = get32(&head[10]);
    if ((info_size < 40u) || (width <= 0) || (width > BMP_IMAGE_MAX_WIDTH) || (height == 0) ||
        (height < -100000) || (get16(&info[12]) != 1u))
    {
        return -1;
    }
    /* BI_BITFIELDS with 32 bits: the usual masks (X8R8G8B8) are taken as they are. */
    if ((compression != BI_RGB) && !((compression == BI_BITFIELDS) && (image->bits == 32)))
    {
        return -1; /* RLE, JPEG or PNG inside: not read */
    }
    if ((image->bits != 1) && (image->bits != 4) && (image->bits != 8) && (image->bits != 24) &&
        (image->bits != 32))
    {
        return -1;
    }
    image->width = (int)width;
    image->top_down = height < 0;
    image->height = image->top_down ? (int)-height : (int)height;
    image->row_bytes = ((((uint32_t)image->width * (uint32_t)image->bits) + 31u) / 32u) * 4u;
    if (image->bits <= 8)
    {
        const uint32_t most = 1u << (uint32_t)image->bits;

        used = ((used == 0u) || (used > most)) ? most : used;
        if (!read_all(image, FILE_HEADER + info_size, colours, (size_t)used * 4u))
        {
            return -1;
        }
        for (uint32_t i = 0u; i < used; i++)
        {
            /* stored blue, green, red, 0 */
            image->grey[i] = grey_of(colours[(4u * i) + 2u], colours[(4u * i) + 1u],
                                     colours[4u * i]);
        }
        image->lit_index = (image->grey[1] > image->grey[0]) ? 1 : 0;
    }
    return 0;
}

/* Grey of source pixel x of a stored row. */
static uint8_t pixel_grey(const BmpImage *image, const uint8_t *row, int x)
{
    const uint32_t ux = (uint32_t)x;

    switch (image->bits)
    {
    case 1:
        return image->grey[(row[ux >> 3u] >> (7u - (ux & 7u))) & 1u];
    case 4:
        return image->grey[(row[ux >> 1u] >> (((ux & 1u) != 0u) ? 0u : 4u)) & 0x0Fu];
    case 8:
        return image->grey[row[ux]];
    case 24:
        return grey_of(row[(3u * ux) + 2u], row[(3u * ux) + 1u], row[3u * ux]);
    default:
        return grey_of(row[(4u * ux) + 2u], row[(4u * ux) + 1u], row[4u * ux]);
    }
}

/* One output row from source rows y0 .. y1 - 1 and columns mapped onto out_w: the grey of each
   output pixel is the mean of the source pixels it covers (a box shrink). */
static int sum_rows(const BmpImage *image, BmpImageWork *work, int y0, int y1, int out_w)
{
    memset(work->sum, 0, (size_t)out_w * sizeof work->sum[0]);
    memset(work->count, 0, (size_t)out_w * sizeof work->count[0]);
    for (int y = y0; y < y1; y++)
    {
        const int stored = image->top_down ? y : (image->height - 1 - y);

        if (!read_all(image, image->data_offset + ((uint32_t)stored * image->row_bytes),
                      work->row, image->row_bytes))
        {
            return -1;
        }
        for (int x = 0; x < image->width; x++)
        {
            const int ox = (int)(((int64_t)x * out_w) / image->width);

            work->sum[ox] += pixel_grey(image, work->row, x);
            work->count[ox]++;
        }
    }
    return 0;
}

/* Shrunk row y (0 .. out_h - 1) of the grey picture into dst: the mean of the source pixels
   each output pixel covers. */
static int shrunk_row(const BmpImage *image, BmpImageWork *work, int y, int out_w, int out_h,
                      uint8_t *dst)
{
    const int y0 = (int)(((int64_t)y * image->height) / out_h);
    int y1 = (int)(((int64_t)(y + 1) * image->height) / out_h);

    y1 = (y1 <= y0) ? (y0 + 1) : y1;
    if (sum_rows(image, work, y0, y1, out_w) != 0)
    {
        return -1;
    }
    for (int x = 0; x < out_w; x++)
    {
        dst[x] = (work->count[x] > 0u) ? (uint8_t)(work->sum[x] / work->count[x]) : 0u;
    }
    return 0;
}

/* Sharpened grey of pixel x of the middle row: the pixel plus its difference from the mean of
   its four neighbours (an unsharp mask of strength 1; the PC test of 11 December 2026 kept
   small text readable with it, and not without). */
static int sharpened(uint8_t rows[3][BMP_IMAGE_MAX_OUT], int x, int out_w)
{
    const int left = (x > 0) ? rows[1][x - 1] : rows[1][x];
    const int right = (x < (out_w - 1)) ? rows[1][x + 1] : rows[1][x];
    const int around = (left + right + rows[0][x] + rows[2][x]) / 4;
    const int v = rows[1][x] + (rows[1][x] - around);

    return (v < 0) ? 0 : ((v > 255) ? 255 : v);
}

int bmp_image_draw(const BmpImage *image, BmpImageWork *work, uint8_t *out, int width,
                   int height, size_t stride)
{
    if ((image == NULL) || (work == NULL) || (out == NULL) || (width <= 0) ||
        (width > BMP_IMAGE_MAX_OUT) || (height <= 0) || (image->width <= 0))
    {
        return -1;
    }
    /* The size drawn: the picture's own when it fits, else shrunk keeping its shape. */
    int out_w = image->width;
    int out_h = image->height;

    if ((out_w > width) || (out_h > height))
    {
        if (((int64_t)image->width * height) > ((int64_t)image->height * width))
        {
            out_w = width;
            out_h = (int)(((int64_t)image->height * width) / image->width);
        }
        else
        {
            out_h = height;
            out_w = (int)(((int64_t)image->width * height) / image->height);
        }
        out_w = (out_w < 1) ? 1 : out_w;
        out_h = (out_h < 1) ? 1 : out_h;
    }
    const int left = (width - out_w) / 2;
    const int top = (height - out_h) / 2;
    const bool dither = image->bits != 1;

    memset(work->error, 0, sizeof work->error);
    /* rows[0] above, rows[1] the one drawn, rows[2] below; the edge rows stand in for the
       missing ones at the top and bottom */
    if (shrunk_row(image, work, 0, out_w, out_h, work->grey[1]) != 0)
    {
        return -1;
    }
    memcpy(work->grey[0], work->grey[1], (size_t)out_w);
    for (int oy = 0; oy < out_h; oy++)
    {
        if (oy + 1 < out_h)
        {
            if (shrunk_row(image, work, oy + 1, out_w, out_h, work->grey[2]) != 0)
            {
                return -1;
            }
        }
        else
        {
            memcpy(work->grey[2], work->grey[1], (size_t)out_w);
        }
        int16_t *const now = work->error[oy & 1];
        int16_t *const next = work->error[(oy + 1) & 1];
        uint8_t *const line = &out[(size_t)(top + oy) * stride];
        /* every other row right to left (serpentine), so the errors do not all run one way */
        const bool back = dither && ((oy & 1) != 0);

        memset(next, 0, sizeof work->error[0]);
        for (int i = 0; i < out_w; i++)
        {
            const int ox = back ? (out_w - 1 - i) : i;
            const int d = back ? -1 : 1; /* "ahead" in the direction of this row */
            bool lit = false;

            if (dither)
            {
                /* Floyd-Steinberg: 7/16 ahead, 3/16 down behind, 5/16 down, 1/16 down ahead
                   (index + 1: error[] has room on both sides) */
                const int want = sharpened(work->grey, ox, out_w) + now[ox + 1];

                lit = want >= 128;
                const int err = want - (lit ? 255 : 0);

                now[ox + 1 + d] = (int16_t)(now[ox + 1 + d] + ((err * 7) / 16));
                next[ox + 1 - d] = (int16_t)(next[ox + 1 - d] + ((err * 3) / 16));
                next[ox + 1] = (int16_t)(next[ox + 1] + ((err * 5) / 16));
                next[ox + 1 + d] = (int16_t)(next[ox + 1 + d] + (err / 16));
            }
            else
            {
                /* 1 bit: lit where most of the covered pixels are the lit colour */
                const int lit_grey = image->grey[image->lit_index];
                const int dark_grey = image->grey[1 - image->lit_index];

                lit = ((int)work->grey[1][ox] * 2) > (lit_grey + dark_grey);
            }
            const uint32_t px = (uint32_t)(left + ox);

            if (lit)
            {
                line[px >> 3u] = (uint8_t)(line[px >> 3u] | (0x80u >> (px & 7u)));
            }
        }
        memcpy(work->grey[0], work->grey[1], (size_t)out_w);
        memcpy(work->grey[1], work->grey[2], (size_t)out_w);
    }
    return 0;
}

/*
 * writer.c - text and ANSI codes into a buffer of fixed size.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "writer.h"

#include <stdio.h>
#include <string.h>

void writer_bytes(Writer *w, const char *bytes, size_t length)
{
    if ((w == NULL) || (bytes == NULL))
    {
        return;
    }
    if (w->full || (length > (w->cap - w->used)))
    {
        w->full = true;
        return;
    }
    memcpy(&w->buf[w->used], bytes, length);
    w->used += length;
}

void writer_text(Writer *w, const char *text)
{
    if (text != NULL)
    {
        writer_bytes(w, text, strlen(text));
    }
}

void writer_number(Writer *w, int value)
{
    char text[16];
    const int length = snprintf(text, sizeof text, "%d", value);

    writer_bytes(w, text, (size_t)length);
}

void writer_utf8(Writer *w, uint32_t c)
{
    char bytes[4];
    size_t length = 1u;

    if (c < 0x80u)
    {
        bytes[0] = (char)c;
    }
    else if (c < 0x800u)
    {
        bytes[0] = (char)(0xC0u | (c >> 6u));
        bytes[1] = (char)(0x80u | (c & 0x3Fu));
        length = 2u;
    }
    else if (c < 0x10000u)
    {
        bytes[0] = (char)(0xE0u | (c >> 12u));
        bytes[1] = (char)(0x80u | ((c >> 6u) & 0x3Fu));
        bytes[2] = (char)(0x80u | (c & 0x3Fu));
        length = 3u;
    }
    else
    {
        bytes[0] = (char)(0xF0u | (c >> 18u));
        bytes[1] = (char)(0x80u | ((c >> 12u) & 0x3Fu));
        bytes[2] = (char)(0x80u | ((c >> 6u) & 0x3Fu));
        bytes[3] = (char)(0x80u | (c & 0x3Fu));
        length = 4u;
    }
    writer_bytes(w, bytes, length);
}

/* CUP; row and col from 0. */
void writer_cursor(Writer *w, int row, int col)
{
    writer_text(w, "\x1b[");
    writer_number(w, row + 1);
    writer_text(w, ";");
    writer_number(w, col + 1);
    writer_text(w, "H");
}

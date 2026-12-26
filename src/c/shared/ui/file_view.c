/*
 * file_view.c - one file shown as lines (file_view.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "file_view.h"

#include <stdio.h>
#include <string.h>

#define PROBE_BYTES 1024u /* bytes looked at to tell text from binary */

/* Text is printable ASCII, tab, CR, LF and FF; any other byte makes a file binary (a plot file
   holds GS and US, so it is shown in hex). */
static bool is_text_byte(uint8_t b)
{
    return ((b >= 0x20u) && (b < 0x7Fu)) || (b == '\t') || (b == '\r') || (b == '\n') ||
           (b == '\f');
}

int file_view_open(FileView *view, FileViewRead read, void *context, uint32_t size,
                   uint32_t *starts, int starts_cap)
{
    uint8_t data[256];
    uint32_t at = 0u;

    if ((view == NULL) || (read == NULL) || (starts == NULL) || (starts_cap < 1))
    {
        return -1;
    }
    memset(view, 0, sizeof *view);
    view->read = read;
    view->context = context;
    view->size = size;
    view->starts = starts;
    view->starts_cap = starts_cap;
    while ((at < size) && (at < PROBE_BYTES) && !view->binary)
    {
        const long n = read(context, at, data, sizeof data);

        if (n <= 0)
        {
            return (n < 0) ? -1 : 0;
        }
        for (long i = 0; i < n; i++)
        {
            view->binary = view->binary || !is_text_byte(data[i]);
        }
        at += (uint32_t)n;
    }
    if (view->binary)
    {
        view->lines = (int)((size + FILE_VIEW_HEX_BYTES - 1u) / FILE_VIEW_HEX_BYTES);
        return 0;
    }
    /* text: a line starts at 0 and after each LF */
    starts[0] = 0u;
    view->lines = (size > 0u) ? 1 : 0;
    for (at = 0u; at < size;)
    {
        const long n = read(context, at, data, sizeof data);

        if (n <= 0)
        {
            break;
        }
        for (long i = 0; i < n; i++)
        {
            const uint32_t next = at + (uint32_t)i + 1u;

            if ((data[i] == '\n') && (next < size))
            {
                if (view->lines >= starts_cap)
                {
                    view->cut = true;
                    return 0;
                }
                starts[view->lines] = next;
                view->lines++;
            }
        }
        at += (uint32_t)n;
    }
    return 0;
}

static void hex_line(const FileView *view, int line, char *out, size_t cap)
{
    uint8_t data[FILE_VIEW_HEX_BYTES];
    const uint32_t at = (uint32_t)line * FILE_VIEW_HEX_BYTES;
    const long n = view->read(view->context, at, data, sizeof data);
    char text[80];
    size_t used = (size_t)snprintf(text, sizeof text, "%06lX", (unsigned long)at);

    for (int i = 0; i < FILE_VIEW_HEX_BYTES; i++)
    {
        used += (size_t)snprintf(&text[used], sizeof text - used, (i < n) ? " %02X" : "   ",
                                 (i < n) ? data[i] : 0u);
    }
    text[used++] = ' ';
    text[used++] = ' ';
    for (long i = 0; i < n; i++)
    {
        text[used++] = ((data[i] >= 0x20u) && (data[i] < 0x7Fu)) ? (char)data[i] : '.';
    }
    text[used] = '\0';
    (void)snprintf(out, cap, "%s", text);
}

bool file_view_line(const FileView *view, int line, char *out, size_t cap)
{
    if ((view == NULL) || (out == NULL) || (cap == 0u) || (line < 0) || (line >= view->lines))
    {
        if ((out != NULL) && (cap > 0u))
        {
            out[0] = '\0';
        }
        return false;
    }
    if (view->binary)
    {
        hex_line(view, line, out, cap);
        return true;
    }
    uint8_t data[160];
    const uint32_t start = view->starts[line];
    const long n = view->read(view->context, start, data, sizeof data);
    size_t used = 0u;

    for (long i = 0; (i < n) && (used + 1u < cap); i++)
    {
        const uint8_t b = data[i];

        if ((b == '\n') || (b == '\r'))
        {
            break;
        }
        if (b == '\t')
        {
            do
            {
                out[used++] = ' ';
            } while (((used % 8u) != 0u) && (used + 1u < cap));
            continue;
        }
        out[used++] = ((b >= 0x20u) && (b < 0x7Fu)) ? (char)b : '.';
    }
    out[used] = '\0';
    return true;
}

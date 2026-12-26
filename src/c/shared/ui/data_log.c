/*
 * data_log.c - the log of a connection as readable lines; see data_log.h.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "data_log.h"

#include <stdio.h>
#include <string.h>

/* Text into the log; false when it does not fit (the caller counts the byte as dropped). */
static bool put(DataLog *log, const char *text)
{
    const size_t length = strlen(text);

    if ((log->used + length) >= sizeof log->text)
    {
        return false;
    }
    memcpy(&log->text[log->used], text, length + 1u);
    log->used += length;
    return true;
}

/* End the open line and start one with the time and the mark. */
static bool start_line(DataLog *log, const char *mark)
{
    char head[40];
    const unsigned long long ms = (unsigned long long)log->now_ms;

    (void)snprintf(head, sizeof head, "%s[%7llu.%03llu] %s ", (log->dir != 0) ? "\n" : "",
                   ms / 1000ull, ms % 1000ull, mark);
    log->on_line = 0;
    return put(log, head);
}

void data_log_add(DataLog *log, DataLogDir dir, const uint8_t *bytes, size_t length)
{
    if ((log == NULL) || (bytes == NULL))
    {
        return;
    }
    for (size_t i = 0u; i < length; i++)
    {
        char cell[8];
        const uint8_t b = bytes[i];

        if ((log->dir != dir) || (log->on_line >= DATA_LOG_LINE))
        {
            if (!start_line(log, (dir == DATA_LOG_SENT) ? ">>" : "<<"))
            {
                log->dropped += (uint32_t)(length - i);
                return;
            }
            log->dir = dir;
        }
        if ((b >= 0x20u) && (b < 0x7Fu) && (b != '<'))
        {
            (void)snprintf(cell, sizeof cell, "%c", b);
        }
        else
        {
            (void)snprintf(cell, sizeof cell, "<%02X>", (unsigned)b);
        }
        if (!put(log, cell))
        {
            log->dropped += (uint32_t)(length - i);
            return;
        }
        log->on_line++;
        if ((b == 0x0Au) && (dir == DATA_LOG_RECEIVED))
        {
            log->on_line = DATA_LOG_LINE; /* the next byte starts a line */
        }
    }
}

void data_log_note(DataLog *log, const char *text)
{
    if ((log == NULL) || (text == NULL))
    {
        return;
    }
    if (start_line(log, "--"))
    {
        (void)put(log, text);
    }
    log->dir = (DataLogDir)3; /* not a direction: the next bytes start their own line */
    log->on_line = 0;
}

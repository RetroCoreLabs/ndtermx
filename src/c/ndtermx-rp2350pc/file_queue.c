/*
 * file_queue.c - text for files, held in PSRAM until the board has nothing to do; see
 * file_queue.h.
 *
 * The queue is a ring of records: a 4-byte head (file number, length of the text) and the text.
 * A record is never split across the end of the ring: when it does not fit before the end, a
 * filler head (length FILLER) marks the rest as unused and the record starts at the beginning.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "file_queue.h"

#include <string.h>

#include "usb_storage.h"

#define FILES_MAX   4        /* LOG.TXT, DATA.LOG and room for two more */
#define HEAD_BYTES  4u       /* file number (1 byte), spare (1), length of the text (2) */
#define RECORD_MAX  4096u    /* most text in one record; longer text is split */
#define FILLER      0xFFFFu  /* a head with this length: the rest of the ring is unused */
#define WRITE_MAX   16384u   /* most bytes written in one poll, so one poll is short */
#define GATHER      4096u    /* records of one file are gathered here into one write */

typedef struct
{
    const char *name;
    const char *old;
    uint32_t most;
} QueueFile;

static uint8_t *s_ring;
static size_t s_size;
static size_t s_head;  /* where the next record goes */
static size_t s_tail;  /* the oldest record */
static size_t s_used;  /* bytes from tail to head, fillers included */
static uint32_t s_dropped;
static QueueFile s_files[FILES_MAX];
static int s_file_count;

void file_queue_init(void *memory, size_t size)
{
    s_ring = (uint8_t *)memory;
    s_size = (memory != NULL) ? size : 0u;
    s_head = 0u;
    s_tail = 0u;
    s_used = 0u;
}

size_t file_queue_used(void)
{
    return s_used;
}

uint32_t file_queue_dropped(void)
{
    return s_dropped;
}

/* The number of a file name, kept by pointer; -1 when the table is full. */
static int file_number(const char *name, const char *old, uint32_t most)
{
    for (int i = 0; i < s_file_count; i++)
    {
        if (strcmp(s_files[i].name, name) == 0)
        {
            return i;
        }
    }
    if (s_file_count >= FILES_MAX)
    {
        return -1;
    }
    s_files[s_file_count] = (QueueFile){.name = name, .old = old, .most = most};
    return s_file_count++;
}

/* Put one record of at most RECORD_MAX bytes; false when it does not fit. */
static bool put_record(int file, const uint8_t *data, size_t length)
{
    const size_t need = HEAD_BYTES + length;
    size_t filler = 0u;

    if ((s_head + need) > s_size)
    {
        filler = s_size - s_head; /* the rest of the ring before the end is left unused */
    }
    if ((s_used + filler + need) > s_size)
    {
        return false;
    }
    if (filler > 0u)
    {
        if (filler >= HEAD_BYTES)
        {
            s_ring[s_head + 2u] = (uint8_t)(FILLER >> 8u);
            s_ring[s_head + 3u] = (uint8_t)(FILLER & 0xFFu);
        }
        s_used += filler;
        s_head = 0u;
    }
    s_ring[s_head] = (uint8_t)file;
    s_ring[s_head + 1u] = 0u;
    s_ring[s_head + 2u] = (uint8_t)(length >> 8u);
    s_ring[s_head + 3u] = (uint8_t)(length & 0xFFu);
    memcpy(&s_ring[s_head + HEAD_BYTES], data, length);
    s_head += need;
    s_used += need;
    if (s_head == s_size)
    {
        s_head = 0u;
    }
    return true;
}

int file_queue_add(const char *name, const char *old, uint32_t most, const void *data,
                   size_t length)
{
    const uint8_t *bytes = (const uint8_t *)data;
    const int file = (name != NULL) ? file_number(name, old, most) : -1;

    if ((s_ring == NULL) || (file < 0) || ((data == NULL) && (length > 0u)))
    {
        s_dropped += (uint32_t)length;
        return -1;
    }
    while (length > 0u)
    {
        const size_t part = (length > RECORD_MAX) ? RECORD_MAX : length;

        if (!put_record(file, bytes, part))
        {
            s_dropped += (uint32_t)length;
            return -1;
        }
        bytes += part;
        length -= part;
    }
    return 0;
}

/* Skip a filler at the tail: the rest of the ring up to its end. */
static void skip_filler(void)
{
    const size_t left = s_size - s_tail;
    const bool filler = (left < HEAD_BYTES) ||
                        ((((uint32_t)s_ring[s_tail + 2u] << 8u) | s_ring[s_tail + 3u]) == FILLER);

    if (filler && (s_used > 0u))
    {
        s_used -= left;
        s_tail = 0u;
    }
}

/* The next record at the tail: its file and text; false when the queue is empty. */
static bool peek(int *file, const uint8_t **text, size_t *length)
{
    skip_filler();
    if (s_used == 0u)
    {
        return false;
    }
    *file = s_ring[s_tail];
    *length = ((size_t)s_ring[s_tail + 2u] << 8u) | s_ring[s_tail + 3u];
    *text = &s_ring[s_tail + HEAD_BYTES];
    return true;
}

/* Drop the record at the tail, once it is on the stick or card. */
static void drop(size_t length)
{
    s_tail += HEAD_BYTES + length;
    s_used -= HEAD_BYTES + length;
    if (s_tail == s_size)
    {
        s_tail = 0u;
    }
}

/* Only while the line is quiet: a full queue drops log text (file_queue_add), never a byte of
   the line, which is not in this queue at all. */
void file_queue_poll(uint32_t now_ms, bool line_quiet)
{
    static uint8_t s_gather[GATHER];
    size_t written = 0u;
    int rolled = -1;

    (void)now_ms;
    if ((s_used == 0u) || !line_quiet || !usb_storage_is_ready())
    {
        return;
    }
    while (written < WRITE_MAX)
    {
        int file = 0;
        const uint8_t *text = NULL;
        size_t length = 0u;

        if (!peek(&file, &text, &length))
        {
            return;
        }
        /* this record and the next ones of the same file, while they fit in s_gather */
        const int first = file;
        size_t gathered = 0u;
        size_t tail = s_tail;
        size_t used = s_used;

        while ((file == first) && ((gathered + length) <= GATHER))
        {
            memcpy(&s_gather[gathered], text, length);
            gathered += length;
            drop(length);
            if (!peek(&file, &text, &length))
            {
                break;
            }
        }
        const QueueFile *const f = &s_files[first];

        if ((f->old != NULL) && (rolled != first))
        {
            (void)usb_storage_roll(f->name, f->old, f->most); /* it logs a failure */
            rolled = first;
        }
        if (usb_storage_append(f->name, s_gather, gathered) != 0)
        {
            s_tail = tail; /* not written: the records stay for the next poll */
            s_used = used;
            return;
        }
        written += gathered;
    }
}

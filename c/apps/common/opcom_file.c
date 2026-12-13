/*
 * opcom_file.c - BPUN and a.out16 files (opcom_file.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * "bp:N" is line N of RetroTerm.Core/Opcom/BpunFileParser.cs, "ao:N" of Aout16FileParser.cs,
 * in the C# RetroTerm.
 */
#include "opcom_file.h"

#include <stdio.h>
#include <string.h>

#define PREAMBLE_SCAN 512u /* bytes looked at for the '!' of a BPUN (bp: IsBpunFile) */
#define DIGITS_MAX    50   /* digits kept of a number of the preamble (bp: tmpString) */

/* Word i of the result, written over the bytes. memcpy: the buffer is bytes to this file. */
static void put_result(uint8_t *buffer, int index, uint16_t word)
{
    memcpy(&buffer[(size_t)index * 2u], &word, sizeof word);
}

static int octal_of(const char *digits, int length)
{
    int value = 0;

    for (int i = 0; i < length; i++)
    {
        if ((digits[i] < '0') || (digits[i] > '7'))
        {
            return -1; /* an 8 or 9: not octal (bp: ParseOctalString) */
        }
        value = ((value << 3u) | (digits[i] - '0')) & 0xFFFF;
    }
    return value;
}

static bool is_bpun(const uint8_t *data, size_t length)
{
    if (length < 10u)
    {
        return false; /* bp: IsBpunFile wants 10 bytes */
    }
    for (size_t i = 0u; (i < length) && (i < PREAMBLE_SCAN); i++)
    {
        if ((data[i] & 0x7Fu) == (uint8_t)'!')
        {
            return true;
        }
    }
    return false;
}

/* The text in front of the '!': "start/" sets the start (and the load address when none
   came), a number ended by CR is the last value, and the boot address is that last value
   when the load address is the start (bp: case Preamble). Returns the offset after '!'. */
static size_t preamble(const uint8_t *data, size_t length, uint16_t *entry)
{
    char digits[DIGITS_MAX];
    int count = 0;
    int start = 0;
    int load = 0;
    int last = 0;

    for (size_t at = 0u; at < length; at++)
    {
        const char c = (char)(data[at] & 0x7Fu);
        const int value = (count > 0) ? octal_of(digits, count) : -1;

        if (c == '!')
        {
            load = (value >= 0) ? value : load;
            *entry = (uint16_t)((load == start) ? last : load);
            return at + 1u;
        }
        if (c == '/')
        {
            if (value >= 0)
            {
                start = value;
                last = value;
                load = (load == 0) ? value : load;
            }
            count = 0;
        }
        else if ((c >= '0') && (c <= '9'))
        {
            if (count < DIGITS_MAX)
            {
                digits[count] = c;
                count++;
            }
        }
        else if ((c == '\r') && (count > 0))
        {
            last = (value >= 0) ? value : last;
            count = 0;
        }
        else
        {
            /* LF and the rest of the text are skipped */
        }
    }
    return 0u;
}

static bool big_endian(const uint8_t *data, size_t length, size_t *at, uint16_t *word)
{
    if ((*at + 2u) > length)
    {
        return false;
    }
    *word = (uint16_t)((data[*at] << 8u) | data[*at + 1u]);
    *at += 2u;
    return true;
}

/* The FloMon form: address, count and checksum all zero, then a byte count and each word as
   0 hi 0 lo 0 (bp: case FloMonCount, FloMonLoad). */
static int flomon(uint8_t *buffer, size_t length, size_t at, OpcomFile *file)
{
    if (at >= length)
    {
        return -1;
    }
    file->count = buffer[at];
    at++;
    for (int i = 0; i < (int)file->count; i++)
    {
        if (((at + 5u) > length) || (buffer[at] != 0u) || (buffer[at + 2u] != 0u) ||
            (buffer[at + 4u] != 0u))
        {
            return -1;
        }
        put_result(buffer, i, (uint16_t)((buffer[at + 1u] << 8u) | buffer[at + 3u]));
        at += 5u;
    }
    file->has_checksum = false;
    return 0;
}

static int parse_bpun(uint8_t *buffer, size_t length, OpcomFile *file)
{
    size_t at = preamble(buffer, length, &file->entry);
    uint16_t count = 0u;

    if ((at == 0u) || !big_endian(buffer, length, &at, &file->load) ||
        !big_endian(buffer, length, &at, &count))
    {
        return -1;
    }
    file->count = count;
    file->sum = 0u;
    for (int i = 0; i < (int)count; i++)
    {
        uint16_t word = 0u;

        if (!big_endian(buffer, length, &at, &word))
        {
            return -1; /* the file ends inside the words (bp: return null) */
        }
        file->sum = (uint16_t)(file->sum + word); /* a sum, as bp:Data; unverified (spec) */
        put_result(buffer, i, word);
    }
    if (!big_endian(buffer, length, &at, &file->checksum))
    {
        return -1;
    }
    file->has_checksum = true;
    if ((file->load == 0u) && (count == 0u) && (file->checksum == 0u))
    {
        return flomon(buffer, length, at, file);
    }
    return ((at + 2u) <= length) ? 0 : -1; /* the action word must be there (bp: Action) */
}

static uint16_t little_endian(const uint8_t *data, size_t length, size_t at)
{
    /* past the end: 0, as ao: ReadWordLE */
    return ((at + 1u) < length) ? (uint16_t)(data[at] | (data[at + 1u] << 8u)) : 0u;
}

static bool aout_magic(uint16_t magic)
{
    /* 0407 0410 0411 0405 0430 0431 octal (ao: IsValidMagic) */
    return (magic == 0407u) || (magic == 0410u) || (magic == 0411u) || (magic == 0405u) ||
           (magic == 0430u) || (magic == 0431u);
}

/* Header of eight little-endian words: magic, text, data, bss, symbols, entry, zero page,
   flags (ao: Parse). The sizes are taken as words, as RetroTerm does: unverified (spec). */
static int parse_aout(uint8_t *buffer, size_t length, OpcomFile *file)
{
    const uint16_t text = little_endian(buffer, length, 2u);
    const uint16_t data = little_endian(buffer, length, 4u);
    const uint16_t zero_page = little_endian(buffer, length, 12u);
    size_t at = 16u + ((size_t)zero_page * 2u);
    const int total = (int)text + (int)data;

    if ((length < 16u) || !aout_magic(little_endian(buffer, length, 0u)) || (at > length) ||
        (total > 0xFFFF))
    {
        return -1;
    }
    file->entry = little_endian(buffer, length, 10u);
    file->load = file->entry; /* the entry, or 0 when there is none (ao: LoadAddress) */
    file->count = (uint16_t)total;
    file->has_checksum = false;
    for (int i = 0; i < total; i++)
    {
        put_result(buffer, i, little_endian(buffer, length, at));
        at += 2u;
    }
    return 0;
}

int opcom_file_parse(uint8_t *buffer, size_t length, OpcomFile *file)
{
    int result = -1;

    if ((buffer == NULL) || (file == NULL))
    {
        return -1;
    }
    memset(file, 0, sizeof *file);
    if (is_bpun(buffer, length))
    {
        file->format = OPCOM_FILE_BPUN;
        result = parse_bpun(buffer, length, file);
    }
    else if ((length >= 16u) && aout_magic(little_endian(buffer, length, 0u)))
    {
        file->format = OPCOM_FILE_AOUT16;
        result = parse_aout(buffer, length, file);
    }
    else
    {
        /* neither */
    }
    if (result != 0)
    {
        file->format = OPCOM_FILE_NONE;
        file->count = 0u;
        return -1;
    }
    /* the caller's buffer is aligned for words (opcom_file.h); the words are read through it */
    file->words = (const uint16_t *)(const void *)buffer;
    return 0;
}

size_t opcom_file_put_word(uint8_t *out, size_t cap, size_t at, uint16_t word)
{
    if ((out == NULL) || ((at + 2u) > cap))
    {
        return at;
    }
    out[at] = (uint8_t)(word >> 8u);
    out[at + 1u] = (uint8_t)(word & 0xFFu);
    return at + 2u;
}

size_t opcom_file_bpun_head(uint8_t *out, size_t cap, uint16_t load, uint16_t count, uint16_t entry)
{
    char text[32];
    /* "load/" CR LF, as the NDBoot image starts (NdBootImage.cs: "170000/" CR LF "!"), and the
       entry as a last value ended by CR, which the parser takes as the boot address */
    const int length = snprintf(text, sizeof text, "%o/\r\n%o\r!", (unsigned)load, (unsigned)entry);
    size_t at = 0u;

    if ((out == NULL) || (length < 0) || (((size_t)length + 4u) > cap))
    {
        return 0u;
    }
    memcpy(out, text, (size_t)length);
    at = opcom_file_put_word(out, cap, (size_t)length, load);
    return opcom_file_put_word(out, cap, at, count);
}

size_t opcom_file_bpun_tail(uint8_t *out, size_t cap, size_t at, uint16_t checksum)
{
    if ((out == NULL) || ((at + 4u) > cap))
    {
        return at;
    }
    at = opcom_file_put_word(out, cap, at, checksum);
    return opcom_file_put_word(out, cap, at, 0u); /* action 0 (bp: Action) */
}

const char *opcom_file_format_name(OpcomFileFormat format)
{
    switch (format)
    {
    case OPCOM_FILE_BPUN:
        return "BPUN";
    case OPCOM_FILE_AOUT16:
        return "a.out16";
    case OPCOM_FILE_NONE:
    default:
        return "-";
    }
}

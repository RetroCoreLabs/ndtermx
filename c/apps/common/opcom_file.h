/*
 * opcom_file.h - the program files the OPCOM tool loads and saves: BPUN and a.out16, parsed
 * in place in one buffer, and BPUN written. Ported from RetroTerm's BpunFileParser.cs and
 * Aout16FileParser.cs (RetroTerm.Core/Opcom); the comments in opcom_file.c name the lines.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No operating system, no allocation: the words are written over the bytes of the same buffer.
 * That is safe because word i of a file is never before byte 2i of it (both formats have a
 * header in front of the words).
 */
#ifndef OPCOM_FILE_H
#define OPCOM_FILE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** The formats. */
typedef enum
{
    OPCOM_FILE_NONE,  /**< not a program file this tool knows */
    OPCOM_FILE_BPUN,  /**< ND binary punch format */
    OPCOM_FILE_AOUT16 /**< 16-bit a.out of the ND C tools */
} OpcomFileFormat;

/** A parsed file; words points into the buffer given to opcom_file_parse. */
typedef struct
{
    OpcomFileFormat format;
    uint16_t load;     /**< first address the words go to */
    uint16_t entry;    /**< where the program starts */
    uint16_t count;    /**< words */
    uint16_t checksum; /**< BPUN: the checksum in the file */
    uint16_t sum;      /**< BPUN: the checksum of the words (their sum, as RetroTerm) */
    bool has_checksum; /**< BPUN */
    const uint16_t *words;
} OpcomFile;

/**
 * @brief Parse a BPUN (a '!' in the first 512 bytes, BpunFileParser.cs IsBpunFile) or an
 *        a.out16 (a known magic, Aout16FileParser.cs IsValidMagic) in place.
 * @param buffer The file's bytes; the words are written over them. Aligned for uint16_t.
 * @param length Bytes of the file.
 * @param file   Gets the result.
 * @return 0, or -1 for a NULL pointer, an unknown format or a file that ends too soon.
 */
int opcom_file_parse(uint8_t *buffer, size_t length, OpcomFile *file);

/**
 * @brief The start of a BPUN file: the text "load/" CR LF "entry" CR "!", then the load address
 *        and the word count, big-endian; the words follow (opcom_file_put_word), then
 *        opcom_file_bpun_tail. Read back by opcom_file_parse as load and entry.
 * @param out   Gets the bytes.
 * @param cap   Room in out.
 * @param load  Load address.
 * @param count Words that will follow.
 * @param entry Start address.
 * @return Bytes written, or 0 when they do not fit.
 */
size_t opcom_file_bpun_head(uint8_t *out, size_t cap, uint16_t load, uint16_t count,
                            uint16_t entry);

/**
 * @brief One word, big-endian, at out[at] (a BPUN data word).
 * @param out  The buffer.
 * @param cap  Its size.
 * @param at   Where.
 * @param word The word.
 * @return at + 2, or at when it does not fit.
 */
size_t opcom_file_put_word(uint8_t *out, size_t cap, size_t at, uint16_t word);

/**
 * @brief The end of a BPUN file: the checksum and an action word 0.
 * @param out      The buffer.
 * @param cap      Its size.
 * @param at       Where.
 * @param checksum The sum of the words (unverified: the ND-110 microcode notes say XOR).
 * @return at + 4, or at when it does not fit.
 */
size_t opcom_file_bpun_tail(uint8_t *out, size_t cap, size_t at, uint16_t checksum);

/**
 * @brief The name of a format: "BPUN", "a.out16" or "-".
 * @param format The format.
 * @return The name.
 */
const char *opcom_file_format_name(OpcomFileFormat format);

#endif

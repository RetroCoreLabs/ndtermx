/*
 * file_view.h - one file shown as lines: as text, or as a hex dump with hex and ASCII columns
 * when it holds other bytes (Ronny, 11 December 2026, for the board's file browser).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The file is not kept in memory: each line is read when it is shown, through a read call the
 * program gives (a file on a USB stick, a card, or a disk).
 */
#ifndef FILE_VIEW_H
#define FILE_VIEW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FILE_VIEW_HEX_BYTES 16 /* bytes a hex line */

/** Reads part of the file: bytes read (0 at the end), or -1. */
typedef long (*FileViewRead)(void *context, uint32_t offset, uint8_t *out, size_t cap);

/** A file being shown. */
typedef struct
{
    FileViewRead read;
    void *context;
    uint32_t size;
    bool binary;      /**< shown as a hex dump */
    int lines;        /**< lines it has (text: up to starts_cap) */
    uint32_t *starts; /**< text: where each line starts; given by the program */
    int starts_cap;
    bool cut;         /**< text: more lines than starts_cap; the rest is not shown */
} FileView;

/**
 * @brief Open a file: decide text or binary, and for text find where the lines start.
 * @param view       Filled.
 * @param read       Reads the file.
 * @param context    Given to read.
 * @param size       Bytes in the file.
 * @param starts     Room for the line starts of a text file.
 * @param starts_cap How many fit.
 * @return 0, or -1 (bad arguments, or the file could not be read).
 */
int file_view_open(FileView *view, FileViewRead read, void *context, uint32_t size,
                   uint32_t *starts, int starts_cap);

/**
 * @brief One line as it is shown: text with tabs as blanks and other bytes as '.', or
 *        "OOOOOO hh hh ... hh  ascii" (offset in hex, 16 bytes) for a binary file.
 * @param view The file.
 * @param line From 0.
 * @param out  Filled, always ended.
 * @param cap  Room; 72 holds a whole hex line.
 * @return true when the line exists.
 */
bool file_view_line(const FileView *view, int line, char *out, size_t cap);

#endif

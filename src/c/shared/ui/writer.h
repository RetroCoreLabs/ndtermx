/*
 * writer.h - text and ANSI codes into a buffer of fixed size, for the screen writer and the
 * menu box of ndterm.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * A write that does not fit is not made, and the writer is then full: every later write is left
 * out too, so that a frame is never cut in the middle of a code.
 */
#ifndef WRITER_H
#define WRITER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** A buffer being filled. Set buf and cap, the rest to zero. */
typedef struct
{
    char *buf;
    size_t cap;
    size_t used;
    bool full; /**< a write did not fit */
} Writer;

/** @brief Bytes. @param w The writer. @param bytes The bytes. @param length How many. */
void writer_bytes(Writer *w, const char *bytes, size_t length);

/** @brief A text ended with NUL. @param w The writer. @param text The text. */
void writer_text(Writer *w, const char *text);

/** @brief A number in decimal. @param w The writer. @param value The number. */
void writer_number(Writer *w, int value);

/** @brief A Unicode character as UTF-8. @param w The writer. @param c The character. */
void writer_utf8(Writer *w, uint32_t c);

/** @brief CUP: move the cursor. @param w The writer. @param row From 0. @param col From 0. */
void writer_cursor(Writer *w, int row, int col);

#endif

/*
 * pty.h - a command on a pseudo terminal, for the examples.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef PTY_H
#define PTY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

typedef struct
{
    int fd;
    pid_t child;
} Pty;

/**
 * @brief Start a command with /bin/sh on a pseudo terminal.
 * @param pty     Filled in.
 * @param command Command, or NULL for the shell of the user.
 * @param term    TERM of the command.
 * @param rows    Rows of the terminal.
 * @param cols    Columns of the terminal.
 * @return 0, or -1 with errno set.
 */
int pty_open(Pty *pty, const char *command, const char *term, int rows, int cols);

/**
 * @brief Read what the command wrote.
 * @param pty    Pseudo terminal.
 * @param data   Buffer.
 * @param length Its size.
 * @return Bytes; 0 when there is nothing now; -1 when the command has ended.
 */
int pty_read(const Pty *pty, uint8_t *data, size_t length);

/**
 * @brief Write to the command, waiting while it does not read.
 * @param pty    Pseudo terminal.
 * @param data   Bytes.
 * @param length Number of bytes.
 * @return 0, or -1 when the command has ended.
 */
int pty_write(const Pty *pty, const uint8_t *data, size_t length);

/**
 * @brief Hang up and wait for the command.
 * @param pty Pseudo terminal.
 */
void pty_close(Pty *pty);

#endif

/*
 * line_posix.h - what a TCP socket and a serial port share on a POSIX system: a file
 * descriptor that is read and written without waiting.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef LINE_POSIX_H
#define LINE_POSIX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Longest wait, in milliseconds, for a line that does not take the bytes written to it. */
#define RT_FD_WRITE_WAIT_MS 5000

/**
 * @brief Read what has come on a descriptor that does not wait.
 * @param fd   The descriptor.
 * @param data Gets the bytes.
 * @param cap  Room in data.
 * @return Number of bytes, 0 for none now, RT_CONN_E_CLOSED at the end of the line, or
 *         RT_CONN_E_IO.
 */
int rt_fd_read(int fd, uint8_t *data, size_t cap);

/**
 * @brief Write all bytes to a descriptor that does not wait, waiting where it is full.
 * @param fd        The descriptor.
 * @param data      Bytes.
 * @param length    How many.
 * @param is_socket True for a socket: a host that has gone then gives an error and not the
 *                  signal SIGPIPE, which would end the program.
 * @return 0 or RT_CONN_E_IO.
 */
int rt_fd_write(int fd, const uint8_t *data, size_t length, bool is_socket);

/**
 * @brief Put the text of an operating system error after a text of the caller.
 * @param error Gets "what: reason".
 * @param cap   Room in error.
 * @param what  What was tried, for example "connect to localhost".
 * @param code  The errno value.
 */
void rt_fd_error(char *error, size_t cap, const char *what, int code);

#endif

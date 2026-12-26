/*
 * line_win.h - what the TCP and serial lines of Windows share.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef LINE_WIN_H
#define LINE_WIN_H

#include <stddef.h>

/** Longest wait, in milliseconds, for a line that does not take the bytes written to it; the
 *  same as RT_FD_WRITE_WAIT_MS of line_posix.h. */
#define RT_WIN_WRITE_WAIT_MS 5000

/**
 * @brief Put the text of a Windows error after a text of the caller.
 * @param error Gets "what: reason".
 * @param cap   Room in error.
 * @param what  What was tried, for example "open COM3".
 * @param code  The value of GetLastError or WSAGetLastError.
 */
void rt_win_error(char *error, size_t cap, const char *what, unsigned long code);

#endif

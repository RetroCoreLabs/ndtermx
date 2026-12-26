/*
 * line_win.c - what the TCP and serial lines of Windows share.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "line_win.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdio.h>
#include <string.h>

#include "conn_internal.h"

void rt_win_error(char *error, size_t cap, const char *what, unsigned long code)
{
    char reason[160] = "";
    const DWORD length = FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                                        NULL, (DWORD)code, 0, reason, (DWORD)sizeof reason, NULL);

    /* The text of Windows ends in CR LF, which a status line does not want. */
    reason[(length < sizeof reason) ? length : (sizeof reason - 1u)] = '\0';
    reason[strcspn(reason, "\r\n")] = '\0';
    (void)snprintf(error, cap, "%s: %s (%lu)", what, (reason[0] != '\0') ? reason : "error", code);
}

void rt_line_wait(const RtLine *line, int ms)
{
    (void)line; /* a SOCKET or a HANDLE is no descriptor to wait on: a short sleep instead */
    Sleep((DWORD)((ms > 0) ? ms : 0));
}

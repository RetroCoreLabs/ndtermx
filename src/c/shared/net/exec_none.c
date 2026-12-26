/*
 * exec_none.c - rt_exec_open of a build without local programs (Windows for now, and the
 * RP2350pc board, which has no programs to start). An --exec connection then fails with
 * RT_CONN_E_UNSUPPORTED, as SSH does in a build without it (ssh_none.c).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <stdio.h>

#include "conn_internal.h"

int rt_exec_open(const char *command, const RtConnOptions *options, RtLine *line, char *error,
                 size_t cap)
{
    (void)command;
    (void)options;
    (void)line;
    (void)snprintf(error, cap, "local programs (--exec) are not built into this program");
    return RT_CONN_E_UNSUPPORTED;
}

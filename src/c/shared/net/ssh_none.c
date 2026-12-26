/*
 * ssh_none.c - rt_ssh_open of a build without SSH (CMake option RT_SSH off, or no OpenSSL found).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <stdio.h>

#include "conn_internal.h"

int rt_ssh_open(const RtConnAddress *address, const RtConnOptions *options, RtLine *line,
                char *error, size_t cap)
{
    (void)address;
    (void)options;
    (void)line;
    (void)snprintf(error, cap, "SSH is not built into this program");
    return RT_CONN_E_UNSUPPORTED;
}

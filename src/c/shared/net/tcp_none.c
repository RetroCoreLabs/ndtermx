/*
 * tcp_none.c - rt_tcp_open of a build without network (the RP2350pc board, which has serial
 * lines only). Telnet and SSH connections then fail with RT_CONN_E_UNSUPPORTED, as SSH does in
 * a build without it (ssh_none.c).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <stdio.h>

#include "conn_internal.h"

int rt_tcp_open(const char *host, int port, int timeout_ms, RtLine *line, char *error, size_t cap)
{
    (void)host;
    (void)port;
    (void)timeout_ms;
    (void)line;
    (void)snprintf(error, cap, "network connections are not built into this program");
    return RT_CONN_E_UNSUPPORTED;
}

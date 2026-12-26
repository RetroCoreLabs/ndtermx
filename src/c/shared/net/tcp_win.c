/*
 * tcp_win.c - a TCP connection as a byte line, Windows sockets (Winsock 2).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The same steps as tcp_posix.c. The Winsock calls are those of serial_net.c of the TIKI-100
 * emulator (WSAStartup, ioctlsocket FIONBIO, WSAPoll, WSAEWOULDBLOCK, closesocket); getaddrinfo
 * and SO_ERROR as in tcp_posix.c. Not compiled on Linux; the GitHub build on Windows does.
 */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "conn_internal.h"
#include "line_win.h"

typedef struct
{
    SOCKET socket;
} TcpLine;

static int tcp_read(void *line, uint8_t *data, size_t cap)
{
    const int room = (cap > (size_t)INT_MAX) ? INT_MAX : (int)cap;
    const int got = recv(((TcpLine *)line)->socket, (char *)data, room, 0);

    if (got > 0)
    {
        return got;
    }
    if (got == 0)
    {
        return RT_CONN_E_CLOSED;
    }
    return (WSAGetLastError() == WSAEWOULDBLOCK) ? 0 : RT_CONN_E_IO;
}

static int tcp_write(void *line, const uint8_t *data, size_t length)
{
    const SOCKET s = ((TcpLine *)line)->socket;
    size_t done = 0u;

    while (done < length)
    {
        const size_t left = length - done;
        const int part = (left > (size_t)INT_MAX) ? INT_MAX : (int)left;
        const int put = send(s, (const char *)&data[done], part, 0);

        if (put > 0)
        {
            done += (size_t)put;
            continue;
        }
        if (WSAGetLastError() != WSAEWOULDBLOCK)
        {
            return RT_CONN_E_IO;
        }
        WSAPOLLFD wait = {.fd = s, .events = POLLWRNORM};

        /* Full: wait until the line takes more, as line_posix.c does. */
        if (WSAPoll(&wait, 1u, RT_WIN_WRITE_WAIT_MS) <= 0)
        {
            return RT_CONN_E_IO;
        }
    }
    return 0;
}

/* TCP has no break condition; telnet sends its own command instead. */
static int tcp_break(void *line)
{
    (void)line;
    return RT_CONN_E_UNSUPPORTED;
}

/* A SOCKET is no file descriptor for poll: the program waits with a time limit instead. */
static int tcp_handle(const void *line)
{
    (void)line;
    return -1;
}

static void tcp_close(void *line)
{
    TcpLine *tcp = line;

    (void)closesocket(tcp->socket); /* nothing can be done about a failed close */
    free(tcp);
}

static const RtLineOps k_tcp_ops = {tcp_read, tcp_write, tcp_break, tcp_handle, tcp_close, NULL};

/* Winsock is started once, the first time a connection is opened, and left running until the
 * program ends. A connection is used by one thread (rt_conn.h). */
static bool start_winsock(void)
{
    static bool started = false;
    WSADATA data;

    if (!started && (WSAStartup(MAKEWORD(2, 2), &data) == 0))
    {
        started = true;
    }
    return started;
}

/* Connect to one address without waiting longer than the time given; INVALID_SOCKET with the
 * Winsock error in code on failure. */
static SOCKET connect_one(const struct addrinfo *at, int timeout_ms, int *code)
{
    SOCKET s = socket(at->ai_family, at->ai_socktype, at->ai_protocol);
    u_long nonblocking = 1;
    int error = 0;
    int size = (int)sizeof error;

    if (s == INVALID_SOCKET)
    {
        *code = WSAGetLastError();
        return INVALID_SOCKET;
    }
    if (ioctlsocket(s, FIONBIO, &nonblocking) != 0)
    {
        error = WSAGetLastError();
    }
    else if ((connect(s, at->ai_addr, (int)at->ai_addrlen) != 0) &&
             (WSAGetLastError() != WSAEWOULDBLOCK))
    {
        error = WSAGetLastError();
    }
    else
    {
        WSAPOLLFD wait = {.fd = s, .events = POLLWRNORM};
        const int ready = WSAPoll(&wait, 1u, timeout_ms);

        if (ready == 0)
        {
            error = WSAETIMEDOUT;
        }
        else if ((ready < 0) || (getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&error, &size) != 0))
        {
            error = WSAGetLastError();
        }
    }
    if (error != 0)
    {
        (void)closesocket(s);
        *code = error;
        return INVALID_SOCKET;
    }
    return s;
}

int rt_tcp_open(const char *host, int port, int timeout_ms, RtLine *line, char *error, size_t cap)
{
    const struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM};
    struct addrinfo *found = NULL;
    char service[8];
    char what[RT_CONN_TEXT_MAX + 1u];
    SOCKET s = INVALID_SOCKET;
    int code = 0;

    (void)snprintf(service, sizeof service, "%d", port);
    (void)snprintf(what, sizeof what, "connect to %.100s port %d", host, port);
    if (!start_winsock())
    {
        rt_win_error(error, cap, what, (unsigned long)WSAGetLastError());
        return RT_CONN_E_IO;
    }
    const int lookup = getaddrinfo(host, service, &hints, &found);

    if (lookup != 0)
    {
        rt_win_error(error, cap, what, (unsigned long)lookup);
        return RT_CONN_E_IO;
    }
    /* A name can have several addresses (IPv6 and IPv4): the first that answers is taken. */
    for (const struct addrinfo *at = found; (at != NULL) && (s == INVALID_SOCKET); at = at->ai_next)
    {
        s = connect_one(at, timeout_ms, &code);
    }
    freeaddrinfo(found);
    TcpLine *tcp = (s != INVALID_SOCKET) ? malloc(sizeof *tcp) : NULL;

    if (tcp == NULL)
    {
        rt_win_error(error, cap, what,
                     (s != INVALID_SOCKET) ? (unsigned long)ERROR_OUTOFMEMORY
                                           : (unsigned long)code);
        if (s != INVALID_SOCKET)
        {
            (void)closesocket(s);
        }
        return RT_CONN_E_IO;
    }
    /* Typed characters go out at once (Nagle off), as in tcp_posix.c. */
    const BOOL on = TRUE;

    (void)setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&on, (int)sizeof on);
    tcp->socket = s;
    line->ops = &k_tcp_ops;
    line->line = tcp;
    return 0;
}

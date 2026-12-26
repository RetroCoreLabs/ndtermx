/*
 * listen_win.c - the TCP listener of rt_listen.h, Windows sockets.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The same steps as listen_posix.c with the Winsock calls of tcp_win.c. Not compiled on Linux;
 * the GitHub build on Windows does.
 */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "rtnet/rt_listen.h"

#include <limits.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "line_win.h"
#include "rtnet/rt_conn.h"

struct RtListener
{
    SOCKET socket;
};

struct RtPeer
{
    SOCKET socket;
};

RtListener *rt_listen_open(int port, char *error, size_t cap)
{
    struct sockaddr_in at;
    WSADATA data;
    u_long nonblocking = 1;

    if ((port < 1) || (port > 65535))
    {
        rt_win_error(error, cap, "listen: port out of range", (unsigned long)WSAEINVAL);
        return NULL;
    }
    /* Each WSAStartup is matched by nothing: Winsock stays up until the program ends, as in
       tcp_win.c. Calling it again only counts up. */
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
    {
        rt_win_error(error, cap, "listen", (unsigned long)WSAGetLastError());
        return NULL;
    }
    const SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

    if (s == INVALID_SOCKET)
    {
        rt_win_error(error, cap, "listen", (unsigned long)WSAGetLastError());
        return NULL;
    }
    memset(&at, 0, sizeof at);
    at.sin_family = AF_INET;
    at.sin_port = htons((u_short)port);
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK); /* 127.0.0.1 only: no other machine */
    RtListener *listener = malloc(sizeof *listener);

    if ((listener == NULL) || (bind(s, (const struct sockaddr *)&at, (int)sizeof at) != 0) ||
        (listen(s, 8) != 0) || (ioctlsocket(s, FIONBIO, &nonblocking) != 0))
    {
        rt_win_error(error, cap, "listen on 127.0.0.1",
                     (listener == NULL) ? (unsigned long)ERROR_OUTOFMEMORY
                                        : (unsigned long)WSAGetLastError());
        free(listener);
        (void)closesocket(s);
        return NULL;
    }
    listener->socket = s;
    return listener;
}

RtPeer *rt_listen_accept(RtListener *listener)
{
    u_long nonblocking = 1;

    if (listener == NULL)
    {
        return NULL;
    }
    const SOCKET s = accept(listener->socket, NULL, NULL);

    if (s == INVALID_SOCKET)
    {
        return NULL;
    }
    RtPeer *peer = malloc(sizeof *peer);

    if ((peer == NULL) || (ioctlsocket(s, FIONBIO, &nonblocking) != 0))
    {
        free(peer);
        (void)closesocket(s);
        return NULL;
    }
    /* Nagle off, as listen_posix.c says why. */
    const BOOL on = TRUE;

    (void)setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&on, (int)sizeof on);
    peer->socket = s;
    return peer;
}

int rt_peer_read(RtPeer *peer, uint8_t *data, size_t cap)
{
    if (peer == NULL)
    {
        return RT_CONN_E_ARGUMENT;
    }
    const int room = (cap > (size_t)INT_MAX) ? INT_MAX : (int)cap;
    const int got = recv(peer->socket, (char *)data, room, 0);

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

int rt_peer_write(RtPeer *peer, const uint8_t *data, size_t length)
{
    size_t done = 0u;

    if (peer == NULL)
    {
        return RT_CONN_E_ARGUMENT;
    }
    while (done < length)
    {
        const size_t left = length - done;
        const int part = (left > (size_t)INT_MAX) ? INT_MAX : (int)left;
        const int put = send(peer->socket, (const char *)&data[done], part, 0);

        if (put > 0)
        {
            done += (size_t)put;
            continue;
        }
        if (WSAGetLastError() != WSAEWOULDBLOCK)
        {
            return RT_CONN_E_IO;
        }
        WSAPOLLFD wait = {.fd = peer->socket, .events = POLLWRNORM};

        if (WSAPoll(&wait, 1u, RT_WIN_WRITE_WAIT_MS) <= 0)
        {
            return RT_CONN_E_IO;
        }
    }
    return 0;
}

void rt_peer_close(RtPeer *peer)
{
    if (peer != NULL)
    {
        (void)closesocket(peer->socket);
        free(peer);
    }
}

void rt_listen_close(RtListener *listener)
{
    if (listener != NULL)
    {
        (void)closesocket(listener->socket);
        free(listener);
    }
}

/*
 * listen_posix.c - the TCP listener of rt_listen.h, POSIX sockets.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "rtnet/rt_listen.h"

#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "line_posix.h"
#include "rtnet/rt_conn.h"

struct RtListener
{
    int fd;
};

struct RtPeer
{
    int fd;
};

static bool set_nonblocking(int fd)
{
    const int flags = fcntl(fd, F_GETFL, 0);

    return (flags >= 0) && (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0);
}

RtListener *rt_listen_open(int port, char *error, size_t cap)
{
    struct sockaddr_in at;
    const int on = 1;

    if ((port < 1) || (port > 65535))
    {
        rt_fd_error(error, cap, "listen: port out of range", EINVAL);
        return NULL;
    }
    const int fd = socket(AF_INET, SOCK_STREAM, 0);

    if (fd < 0)
    {
        rt_fd_error(error, cap, "listen", errno);
        return NULL;
    }
    memset(&at, 0, sizeof at);
    at.sin_family = AF_INET;
    at.sin_port = htons((uint16_t)port);
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK); /* 127.0.0.1 only: no other machine */
    /* A restart can take the port again while the old connections still wait in TIME_WAIT. */
    (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    RtListener *listener = malloc(sizeof *listener);

    if ((listener == NULL) || (bind(fd, (const struct sockaddr *)&at, sizeof at) != 0) ||
        (listen(fd, 8) != 0) || !set_nonblocking(fd))
    {
        rt_fd_error(error, cap, "listen on 127.0.0.1", (listener == NULL) ? ENOMEM : errno);
        free(listener);
        (void)close(fd);
        return NULL;
    }
    listener->fd = fd;
    return listener;
}

RtPeer *rt_listen_accept(RtListener *listener)
{
    if (listener == NULL)
    {
        return NULL;
    }
    const int fd = accept(listener->fd, NULL, NULL);

    if (fd < 0)
    {
        return NULL; /* none waiting, or it went away before it was taken */
    }
    RtPeer *peer = malloc(sizeof *peer);

    if ((peer == NULL) || !set_nonblocking(fd))
    {
        free(peer);
        (void)close(fd);
        return NULL;
    }
    const int on = 1;

#ifdef SO_NOSIGPIPE
    (void)setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on); /* see line_posix.c */
#endif
    /* An answer goes out as a head and a body, two writes: with Nagle on, the body waits for
       the ACK of the head, which the client delays (40 ms measured on Linux, 4 December 2026,
       in test_mcp). */
    (void)setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
    peer->fd = fd;
    return peer;
}

int rt_peer_read(RtPeer *peer, uint8_t *data, size_t cap)
{
    return (peer != NULL) ? rt_fd_read(peer->fd, data, cap) : RT_CONN_E_ARGUMENT;
}

int rt_peer_write(RtPeer *peer, const uint8_t *data, size_t length)
{
    return (peer != NULL) ? rt_fd_write(peer->fd, data, length, true) : RT_CONN_E_ARGUMENT;
}

void rt_peer_close(RtPeer *peer)
{
    if (peer != NULL)
    {
        (void)close(peer->fd); /* nothing can be done about a failed close */
        free(peer);
    }
}

void rt_listen_close(RtListener *listener)
{
    if (listener != NULL)
    {
        (void)close(listener->fd);
        free(listener);
    }
}

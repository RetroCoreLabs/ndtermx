/*
 * tcp_posix.c - a TCP connection as a byte line, POSIX sockets.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

#include "conn_internal.h"
#include "line_posix.h"

typedef struct
{
    int fd;
} TcpLine;

static int tcp_read(void *line, uint8_t *data, size_t cap)
{
    return rt_fd_read(((TcpLine *)line)->fd, data, cap);
}

static int tcp_write(void *line, const uint8_t *data, size_t length)
{
    return rt_fd_write(((TcpLine *)line)->fd, data, length, true);
}

/* TCP has no break condition; telnet sends its own command instead. */
static int tcp_break(void *line)
{
    (void)line;
    return RT_CONN_E_UNSUPPORTED;
}

static int tcp_handle(const void *line)
{
    return ((const TcpLine *)line)->fd;
}

static void tcp_close(void *line)
{
    TcpLine *tcp = line;

    (void)close(tcp->fd); /* nothing can be done about a failed close */
    free(tcp);
}

static const RtLineOps k_tcp_ops = {tcp_read, tcp_write, tcp_break, tcp_handle, tcp_close, NULL};

/* Typed characters must go out at once, not wait to be sent together (Nagle). A failure only
 * makes the line slower, so it is not an error. */
static void set_options(int fd)
{
    const int on = 1;

    (void)setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
#ifdef SO_NOSIGPIPE
    (void)setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on); /* see line_posix.c */
#endif
}

/*
 * Connect to one address without waiting longer than the time given. Returns the socket, or -1
 * with errno set.
 */
static int connect_one(const struct addrinfo *at, int timeout_ms)
{
    const int fd = socket(at->ai_family, at->ai_socktype, at->ai_protocol);
    int code = 0;
    socklen_t size = sizeof code;

    if (fd < 0)
    {
        return -1;
    }
    if (fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK) != 0)
    {
        code = errno;
    }
    else if ((connect(fd, at->ai_addr, at->ai_addrlen) != 0) && (errno != EINPROGRESS))
    {
        code = errno;
    }
    else
    {
        struct pollfd wait = {.fd = fd, .events = POLLOUT};
        const int ready = poll(&wait, 1, timeout_ms);

        if (ready == 0)
        {
            code = ETIMEDOUT;
        }
        else if ((ready < 0) || (getsockopt(fd, SOL_SOCKET, SO_ERROR, &code, &size) != 0))
        {
            code = errno;
        }
    }
    if (code != 0)
    {
        (void)close(fd);
        errno = code;
        return -1;
    }
    return fd;
}

int rt_tcp_open(const char *host, int port, int timeout_ms, RtLine *line, char *error, size_t cap)
{
    const struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM};
    struct addrinfo *found = NULL;
    char service[8];
    char what[RT_CONN_TEXT_MAX + 1u];
    int fd = -1;
    int code = 0;

    (void)snprintf(service, sizeof service, "%d", port);
    (void)snprintf(what, sizeof what, "connect to %.100s port %d", host, port);
    const int lookup = getaddrinfo(host, service, &hints, &found);

    if (lookup != 0)
    {
        (void)snprintf(error, cap, "%s: %s", what, gai_strerror(lookup));
        return RT_CONN_E_IO;
    }
    /* A name can have several addresses (IPv6 and IPv4): the first that answers is taken. */
    for (const struct addrinfo *at = found; (at != NULL) && (fd < 0); at = at->ai_next)
    {
        fd = connect_one(at, timeout_ms);
        code = errno;
    }
    freeaddrinfo(found);
    TcpLine *tcp = (fd >= 0) ? malloc(sizeof *tcp) : NULL;

    if (tcp == NULL)
    {
        rt_fd_error(error, cap, what, (fd >= 0) ? ENOMEM : code);
        if (fd >= 0)
        {
            (void)close(fd);
        }
        return RT_CONN_E_IO;
    }
    set_options(fd);
    tcp->fd = fd;
    line->ops = &k_tcp_ops;
    line->line = tcp;
    return 0;
}

/*
 * line_posix.c - reading and writing a file descriptor that does not wait, POSIX.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "line_posix.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "conn_internal.h"
#include "rtnet/rt_conn.h"

/* Linux has the flag for one send; a system without it (macOS) sets SO_NOSIGPIPE on the
 * socket when it is opened, in tcp_posix.c. */
#ifdef MSG_NOSIGNAL
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif

static bool is_try_again(int code)
{
    return (code == EAGAIN) || (code == EWOULDBLOCK) || (code == EINTR);
}

int rt_fd_read(int fd, uint8_t *data, size_t cap)
{
    const ssize_t got = read(fd, data, cap);

    if (got > 0)
    {
        return (int)got;
    }
    if (got == 0)
    {
        return RT_CONN_E_CLOSED;
    }
    return is_try_again(errno) ? 0 : RT_CONN_E_IO;
}

int rt_fd_write(int fd, const uint8_t *data, size_t length, bool is_socket)
{
    size_t done = 0u;

    while (done < length)
    {
        const ssize_t put = is_socket ? send(fd, &data[done], length - done, SEND_FLAGS)
                                      : write(fd, &data[done], length - done);

        if (put > 0)
        {
            done += (size_t)put;
            continue;
        }
        if ((put < 0) && !is_try_again(errno))
        {
            return RT_CONN_E_IO;
        }
        struct pollfd wait = {.fd = fd, .events = POLLOUT};

        /* Full: wait until the line takes more. A line that takes nothing for this long is
           given up, so that the program does not hang for ever. */
        if (poll(&wait, 1, RT_FD_WRITE_WAIT_MS) <= 0)
        {
            return RT_CONN_E_IO;
        }
    }
    return 0;
}

void rt_fd_error(char *error, size_t cap, const char *what, int code)
{
    (void)snprintf(error, cap, "%s: %s", what, strerror(code));
}

void rt_line_wait(const RtLine *line, int ms)
{
    const int fd = ((line != NULL) && (line->ops != NULL)) ? line->ops->handle(line->line) : -1;
    struct pollfd wait = {.fd = fd, .events = POLLIN};

    /* poll with no descriptor (fd -1 is skipped, POSIX poll) still sleeps for ms */
    (void)poll(&wait, 1, ms);
}

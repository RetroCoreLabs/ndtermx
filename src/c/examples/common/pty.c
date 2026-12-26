/*
 * pty.c - a command on a pseudo terminal, for the examples.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#define _GNU_SOURCE

#include "pty.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
/* forkpty: as in src/c/shared/net/exec_posix.c, which says where each system declares it */
#if defined(__APPLE__) || defined(__OpenBSD__) || defined(__NetBSD__)
#include <util.h>
#elif defined(__FreeBSD__) || defined(__DragonFly__)
#include <libutil.h>
#else
#include <pty.h>
#endif
#include <unistd.h>

int pty_open(Pty *pty, const char *command, const char *term, int rows, int cols)
{
    struct winsize size = {.ws_row = (unsigned short)rows, .ws_col = (unsigned short)cols};
    const char *shell = getenv("SHELL");

    pty->child = forkpty(&pty->fd, NULL, NULL, &size);
    if (pty->child < 0)
    {
        return -1;
    }
    if (pty->child == 0)
    {
        (void)setenv("TERM", term, 1); /* without it the command has the TERM of the caller */
        if (command != NULL)
        {
            (void)execl("/bin/sh", "sh", "-c", command, (char *)NULL); /* returns on failure only */
        }
        else
        {
            (void)execlp((shell != NULL) ? shell : "/bin/sh", "sh", (char *)NULL);
        }
        _exit(127);
    }
    if (fcntl(pty->fd, F_SETFL, O_NONBLOCK) != 0)
    {
        pty_close(pty);
        return -1;
    }
    return 0;
}

int pty_read(const Pty *pty, uint8_t *data, size_t length)
{
    const ssize_t got = read(pty->fd, data, length);

    if (got > 0)
    {
        return (int)got;
    }
    return ((got < 0) && ((errno == EAGAIN) || (errno == EINTR))) ? 0 : -1;
}

int pty_write(const Pty *pty, const uint8_t *data, size_t length)
{
    while (length > 0)
    {
        struct pollfd wait = {.fd = pty->fd, .events = POLLOUT};
        const ssize_t put = write(pty->fd, data, length);

        if (put > 0)
        {
            data += put;
            length -= (size_t)put;
        }
        else if ((put < 0) && (errno == EAGAIN))
        {
            (void)poll(&wait, 1, 100); /* write is tried again in any case */
        }
        else if ((put < 0) && (errno != EINTR))
        {
            return -1;
        }
    }
    return 0;
}

void pty_close(Pty *pty)
{
    (void)close(pty->fd); /* the command gets a hangup; nothing to do about a failure */
    (void)kill(pty->child, SIGHUP);
    while ((waitpid(pty->child, NULL, 0) < 0) && (errno == EINTR))
    {
        /* again */
    }
}

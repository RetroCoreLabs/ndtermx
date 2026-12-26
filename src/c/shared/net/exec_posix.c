/*
 * exec_posix.c - a program of this machine on a pseudo terminal, as a line (rt_exec_open).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * For testing the terminal against local programs without a server (Ronny, 10 December 2026:
 * vttest and gnuplot in WSL). Built on the pty code of src/c/examples/common/pty.c: forkpty gives
 * the program a terminal of its own; TERM is the terminal type the connection tells a host.
 * When the program ends, Linux reads EIO from the master side: that is the end of the line.
 */
#define _GNU_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h> /* tcsendbreak; glibc brings it in through pty.h, the BSDs do not */
#include <unistd.h>
/* forkpty is declared in util.h on macOS, OpenBSD and NetBSD, in libutil.h on FreeBSD, in pty.h
   on Linux (the man pages of each; the BSD and macOS runners failed on pty.h, run 48963800249) */
#if defined(__APPLE__) || defined(__OpenBSD__) || defined(__NetBSD__)
#include <util.h>
#elif defined(__FreeBSD__) || defined(__DragonFly__)
#include <libutil.h>
#else
#include <pty.h>
#endif

#include "conn_internal.h"

typedef struct
{
    int fd;
    pid_t child;
} ExecLine;

static int exec_read(void *line, uint8_t *data, size_t cap)
{
    const ExecLine *const e = line;
    const ssize_t got = read(e->fd, data, cap);

    if (got > 0)
    {
        return (int)got;
    }
    if ((got < 0) && ((errno == EAGAIN) || (errno == EINTR)))
    {
        return 0;
    }
    return RT_CONN_E_CLOSED; /* 0 or EIO: the program has ended */
}

static int exec_write(void *line, const uint8_t *data, size_t length)
{
    const ExecLine *const e = line;

    while (length > 0u)
    {
        struct pollfd wait = {.fd = e->fd, .events = POLLOUT};
        const ssize_t put = write(e->fd, data, length);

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
            return RT_CONN_E_IO;
        }
    }
    return 0;
}

static int exec_break(void *line)
{
    const ExecLine *const e = line;

    return (tcsendbreak(e->fd, 0) == 0) ? 0 : RT_CONN_E_UNSUPPORTED;
}

static int exec_handle(const void *line)
{
    return ((const ExecLine *)line)->fd;
}

static void exec_close(void *line)
{
    ExecLine *const e = line;

    (void)close(e->fd);           /* the program gets a hangup; nothing to do about a failure */
    (void)kill(e->child, SIGHUP); /* a program that ignores the hangup of the pty */
    while ((waitpid(e->child, NULL, 0) < 0) && (errno == EINTR))
    {
        /* again */
    }
    free(e);
}

static int exec_resize(void *line, int cols, int rows)
{
    const ExecLine *const e = line;
    const struct winsize size = {.ws_row = (unsigned short)rows, .ws_col = (unsigned short)cols};

    return (ioctl(e->fd, TIOCSWINSZ, &size) == 0) ? 0 : RT_CONN_E_IO;
}

static const RtLineOps k_exec_ops = {exec_read,   exec_write, exec_break,
                                     exec_handle, exec_close, exec_resize};

/* In the child: the terminal type, then the program; returns only when exec failed. */
static void run_program(const char *command, const char *term)
{
    const char *const shell = getenv("SHELL");

    if ((term != NULL) && (term[0] != '\0'))
    {
        (void)setenv("TERM", term, 1); /* else the program has the TERM of the caller */
    }
    if ((command != NULL) && (command[0] != '\0'))
    {
        (void)execl("/bin/sh", "sh", "-c", command, (char *)NULL);
        return;
    }
    const char *const path = ((shell != NULL) && (shell[0] != '\0')) ? shell : "/bin/sh";

    (void)execl(path, path, (char *)NULL);
}

int rt_exec_open(const char *command, const RtConnOptions *options, RtLine *line, char *error,
                 size_t cap)
{
    if ((options == NULL) || (line == NULL))
    {
        (void)snprintf(error, cap, "no options or no line given");
        return RT_CONN_E_ARGUMENT;
    }
    ExecLine *const e = calloc(1u, sizeof *e);

    if (e == NULL)
    {
        (void)snprintf(error, cap, "out of memory");
        return RT_CONN_E_IO;
    }
    struct winsize size = {.ws_row = (unsigned short)((options->rows > 0) ? options->rows : 24),
                           .ws_col = (unsigned short)((options->cols > 0) ? options->cols : 80)};

    e->child = forkpty(&e->fd, NULL, NULL, &size);
    if (e->child < 0)
    {
        (void)snprintf(error, cap, "no pseudo terminal: %s", strerror(errno));
        free(e);
        return RT_CONN_E_IO;
    }
    if (e->child == 0)
    {
        run_program(command, options->terminal_type);
        _exit(127); /* exec failed; the parent sees the line end */
    }
    if (fcntl(e->fd, F_SETFL, O_NONBLOCK) != 0)
    {
        (void)snprintf(error, cap, "the pseudo terminal can not be set up: %s", strerror(errno));
        exec_close(e);
        return RT_CONN_E_IO;
    }
    line->ops = &k_exec_ops;
    line->line = e;
    return 0;
}
